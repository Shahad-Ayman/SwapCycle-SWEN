#pragma once

// Ranks matches: 2-way first, nearby areas, condition, wish list age.
//
// Fairness rules (see docs/matching.md):
//  - Only facts about the swap itself are scored: how well each book fits the
//    wish, the wish's priority, condition, shared exchange areas, and how long
//    the wishes have waited.
//  - Nothing about the reader's account is used: not account age, number of
//    past exchanges, reviews or display name. A new reader with no history
//    ranks exactly like anyone else with the same books and wishes.
//  - Ties are broken by the dedupe key (a hash), never by who is involved.

#include <string>
#include <vector>

#include "CycleFinder.h"
#include "ExchangeGraph.h"
#include "MatchingTypes.h"

namespace swapcycle::matching {

struct ScoredCycle {
    Cycle cycle;
    int score = 0;
};

// Days from 1970-01-01 for an ISO-8601 date-time ("2026-11-05T10:00:00Z"),
// or -1 if it does not start with a valid YYYY-MM-DD date.
long daysSinceEpoch(const std::string& isoDateTime);

// Higher is better. `todayDays` is daysSinceEpoch of the current date, passed
// in so ranking is deterministic and testable.
int scoreCycle(const Cycle& cycle, long todayDays);

// Scores every cycle and sorts best first (ties: dedupe key ascending).
std::vector<ScoredCycle> rankCycles(std::vector<Cycle> cycles, long todayDays);

// What the matching job records: each reader's `perReader` best swaps (the
// ones they would see first), each swap once. Recording every possible
// combination would mean millions of rows on a busy campus.
std::vector<Cycle> topCyclesForEveryReader(const ExchangeGraph& graph, std::size_t perReader, long todayDays,
                                           const CycleLimits& limits = {});

}  // namespace swapcycle::matching
