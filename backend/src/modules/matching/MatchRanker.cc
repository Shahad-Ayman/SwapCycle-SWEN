#include "MatchRanker.h"

#include <algorithm>
#include <map>
#include <set>

namespace swapcycle::matching {

namespace {

// Points (multiplied by 10 in the final score so averages stay whole numbers).
constexpr int kTitleMatch = 20;     // the exact book the reader asked for
constexpr int kInterestMatch = 8;   // a book in a genre the reader asked for
constexpr int kTwoWayBonus = 15;    // fewer people to coordinate
constexpr int kSameAreaBonus = 10;  // every copy is in the same exchange area
constexpr int kSharedAreaBonus = 4; // at least two copies share an area
constexpr int kMaxConditionMargin = 4;
constexpr int kMaxWaitBonus = 5;    // one point per 6 days waited, up to 30 days

int priorityPoints(const std::string& priority) {
    if (priority == "HIGH") return 6;
    if (priority == "MEDIUM") return 3;
    return 0;
}

int legPoints(const Leg& leg) {
    const int fit = leg.wish.kind == "TITLE" ? kTitleMatch : kInterestMatch;
    const int margin = std::clamp(leg.copy.conditionRank - leg.wish.minConditionRank, 0, kMaxConditionMargin);
    return fit + priorityPoints(leg.wish.priority) + margin;
}

int areaPoints(const Cycle& cycle) {
    std::map<int, int> perArea;
    bool everyCopyHasArea = true;
    for (const auto& leg : cycle.legs) {
        if (leg.copy.areaId) {
            ++perArea[*leg.copy.areaId];
        } else {
            everyCopyHasArea = false;
        }
    }
    if (everyCopyHasArea && perArea.size() == 1) return kSameAreaBonus;
    for (const auto& entry : perArea) {
        if (entry.second >= 2) return kSharedAreaBonus;
    }
    return 0;
}

int waitPoints(const Cycle& cycle, long todayDays) {
    long longest = 0;
    for (const auto& leg : cycle.legs) {
        const long created = daysSinceEpoch(leg.wish.createdAt);
        if (created >= 0 && todayDays > created) longest = std::max(longest, todayDays - created);
    }
    return static_cast<int>(std::min<long>(longest / 6, kMaxWaitBonus));
}

}  // namespace

long daysSinceEpoch(const std::string& iso) {
    if (iso.size() < 10 || iso[4] != '-' || iso[7] != '-') return -1;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9}) {
        if (iso[i] < '0' || iso[i] > '9') return -1;
    }
    long y = std::stol(iso.substr(0, 4));
    const long m = std::stol(iso.substr(5, 2));
    const long d = std::stol(iso.substr(8, 2));
    if (m < 1 || m > 12 || d < 1 || d > 31) return -1;
    // Howard Hinnant's days_from_civil.
    y -= m <= 2 ? 1 : 0;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const long yoe = y - era * 400;
    const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int scoreCycle(const Cycle& cycle, long todayDays) {
    if (cycle.legs.empty()) return 0;
    int legTotal = 0;
    for (const auto& leg : cycle.legs) legTotal += legPoints(leg);
    // Average, not sum, so a 3-way swap is not favoured just for having more legs.
    const int legAverageTimes10 = legTotal * 10 / static_cast<int>(cycle.legs.size());
    const int bonus = (cycle.legs.size() == 2 ? kTwoWayBonus : 0) + areaPoints(cycle) + waitPoints(cycle, todayDays);
    return legAverageTimes10 + bonus * 10;
}

std::vector<ScoredCycle> rankCycles(std::vector<Cycle> cycles, long todayDays) {
    std::vector<ScoredCycle> ranked;
    ranked.reserve(cycles.size());
    for (auto& cycle : cycles) {
        const int score = scoreCycle(cycle, todayDays);
        ranked.push_back(ScoredCycle{std::move(cycle), score});
    }
    std::sort(ranked.begin(), ranked.end(), [](const ScoredCycle& a, const ScoredCycle& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.cycle.dedupeKey < b.cycle.dedupeKey;
    });
    return ranked;
}

std::vector<Cycle> topCyclesForEveryReader(const ExchangeGraph& graph, std::size_t perReader, long todayDays,
                                           const CycleLimits& limits) {
    std::vector<Cycle> chosen;
    std::set<std::string> seen;
    NeighbourCache cache(graph);
    for (const auto& reader : graph.readers()) {
        auto ranked = rankCycles(cyclesThrough(graph, reader, limits, &cache), todayDays);
        for (std::size_t i = 0; i < ranked.size() && i < perReader; ++i) {
            if (seen.insert(ranked[i].cycle.dedupeKey).second) chosen.push_back(std::move(ranked[i].cycle));
        }
    }
    return chosen;
}

}  // namespace swapcycle::matching
