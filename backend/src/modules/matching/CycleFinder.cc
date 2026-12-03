#include "CycleFinder.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <unordered_set>

namespace swapcycle::matching {

namespace {

std::string toHex(const unsigned char* bytes, std::size_t size) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(kHex[bytes[i] >> 4]);
        out.push_back(kHex[bytes[i] & 0x0F]);
    }
    return out;
}

Cycle makeCycle(std::vector<Leg> legs) {
    Cycle cycle;
    cycle.dedupeKey = dedupeKey(legs);
    cycle.legs = std::move(legs);
    return cycle;
}

}  // namespace

std::string dedupeKey(const std::vector<Leg>& legs) {
    if (legs.empty()) return {};
    const auto lowest = std::min_element(legs.begin(), legs.end(),
                                         [](const Leg& a, const Leg& b) { return a.giverId < b.giverId; });
    std::string payload;
    for (std::size_t i = 0; i < legs.size(); ++i) {
        const auto& leg = legs[(static_cast<std::size_t>(lowest - legs.begin()) + i) % legs.size()];
        if (!payload.empty()) payload += '|';
        payload += leg.giverId + ':' + leg.copy.copyId;
    }
    std::array<unsigned char, crypto_hash_sha256_BYTES> digest{};
    crypto_hash_sha256(digest.data(), reinterpret_cast<const unsigned char*>(payload.data()), payload.size());
    return toHex(digest.data(), digest.size());
}

const std::vector<std::string>& NeighbourCache::receiversOf(const std::string& giverId) {
    auto it = receivers_.find(giverId);
    if (it == receivers_.end()) it = receivers_.emplace(giverId, graph_.receiversOf(giverId)).first;
    return it->second;
}

std::vector<Cycle> cyclesThrough(const ExchangeGraph& graph, const std::string& readerId, const CycleLimits& limits,
                                 NeighbourCache* cache) {
    NeighbourCache localCache(graph);
    auto& neighbours = cache ? *cache : localCache;
    std::vector<Cycle> cycles;
    // References stay valid while the cache grows (unordered_map nodes do not move).
    const auto& wantMine = neighbours.receiversOf(readerId);  // readers I could give to
    const auto haveWanted = graph.giversTo(readerId);   // readers who could give to me
    const std::unordered_set<std::string> givers(haveWanted.begin(), haveWanted.end());

    // Two-way: me -> other -> me.
    for (const auto& other : wantMine) {
        if (!givers.count(other)) continue;
        auto out = graph.bestLeg(readerId, other);
        auto back = graph.bestLeg(other, readerId);
        if (out && back) cycles.push_back(makeCycle({std::move(*out), std::move(*back)}));
    }

    // Three-way: me -> second -> third -> me, three different readers.
    std::size_t threeWay = 0;
    std::unordered_map<std::string, std::optional<Leg>> backToMe;  // third -> best leg third -> me
    for (const auto& second : wantMine) {
        const auto first = graph.bestLeg(readerId, second);
        if (!first) continue;
        const auto& thirds = neighbours.receiversOf(second);
        for (const auto& third : thirds) {
            if (threeWay >= limits.maxThreeWayPerReader) return cycles;
            if (third == readerId || third == second || !givers.count(third)) continue;
            auto back = backToMe.find(third);
            if (back == backToMe.end()) back = backToMe.emplace(third, graph.bestLeg(third, readerId)).first;
            if (!back->second) continue;
            auto middle = graph.bestLeg(second, third);
            if (!middle) continue;
            cycles.push_back(makeCycle({*first, std::move(*middle), *back->second}));
            ++threeWay;
        }
    }
    return cycles;
}

std::vector<Cycle> allCycles(const ExchangeGraph& graph, const CycleLimits& limits) {
    std::vector<Cycle> all;
    std::set<std::string> seen;
    NeighbourCache cache(graph);
    for (const auto& reader : graph.readers()) {
        for (auto& cycle : cyclesThrough(graph, reader, limits, &cache)) {
            // Keep each cycle once: from the search that starts at its lowest reader id.
            const bool startsAtLowest = std::all_of(cycle.legs.begin(), cycle.legs.end(),
                                                    [&](const Leg& leg) { return reader <= leg.giverId; });
            if (!startsAtLowest || !seen.insert(cycle.dedupeKey).second) continue;
            all.push_back(std::move(cycle));
        }
    }
    return all;
}

}  // namespace swapcycle::matching
