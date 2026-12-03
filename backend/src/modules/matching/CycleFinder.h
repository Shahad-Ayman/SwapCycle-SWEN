#pragma once

// Finds two-way and three-way cycles and builds dedupe keys.
//
// Only cycles of length 2 and 3 are searched (longer chains are too hard to
// coordinate in person). In a cycle every reader gives exactly one copy and
// receives exactly one, so no copy can appear twice.

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "ExchangeGraph.h"
#include "MatchingTypes.h"

namespace swapcycle::matching {

struct CycleLimits {
    // Stops collecting three-way cycles for one reader after this many, so a
    // very popular reader cannot slow every request down. Two-way cycles are
    // always collected in full.
    std::size_t maxThreeWayPerReader = 500;
};

// The dedupe key: rotate the cycle so the lowest reader id gives first, then
// SHA-256 (hex) of the ordered "giver:copy" pairs. The same readers swapping
// the same copies always get the same key, wherever the search started.
std::string dedupeKey(const std::vector<Leg>& legs);

// Remembers ExchangeGraph::receiversOf results during one matching run, where
// the same readers come up again and again. Not thread-safe: one per run.
class NeighbourCache {
public:
    explicit NeighbourCache(const ExchangeGraph& graph) : graph_(graph) {}
    const std::vector<std::string>& receiversOf(const std::string& giverId);

private:
    const ExchangeGraph& graph_;
    std::unordered_map<std::string, std::vector<std::string>> receivers_;
};

// Every 2- and 3-way cycle that includes `readerId`. Each cycle's legs start
// with `readerId`'s own hand-over and dedupeKey is filled in. Pass a cache when
// searching for many readers in a row.
std::vector<Cycle> cyclesThrough(const ExchangeGraph& graph, const std::string& readerId,
                                 const CycleLimits& limits = {}, NeighbourCache* cache = nullptr);

// Every cycle in the graph, each exactly once (legs start with the lowest reader id).
std::vector<Cycle> allCycles(const ExchangeGraph& graph, const CycleLimits& limits = {});

}  // namespace swapcycle::matching
