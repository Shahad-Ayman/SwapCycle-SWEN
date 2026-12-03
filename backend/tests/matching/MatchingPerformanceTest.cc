#include <gtest/gtest.h>

#include <sodium.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>

#include "MatchingTestData.h"
#include "modules/matching/CycleFinder.h"
#include "modules/matching/ExchangeGraph.h"
#include "modules/matching/MatchExplainer.h"
#include "modules/matching/MatchRanker.h"

// Non-functional target: "Matching responds within 5 seconds."
//
// Builds a busy campus in memory (3,000 readers, 15,000 books, 24,000 wish
// list entries, half of them broad genre interests, which create the most
// edges) and times what GET /api/matches does for one reader: build the
// graph, find that reader's cycles, rank them and explain the first page.
// The database load is measured separately by scripts/perf/run-perf.sh.

namespace swapcycle::matching {
namespace {

using namespace testdata;
using Clock = std::chrono::steady_clock;

constexpr int kReaders = 3000;
constexpr int kBooksPerReader = 5;
constexpr int kWishesPerReader = 8;
constexpr int kTitles = 2000;
constexpr double kTargetSeconds = 5.0;

const char* const kGenres[] = {"FICTION", "MYSTERY", "SCIENCE_FICTION", "FANTASY", "ROMANCE", "THRILLER",
                               "BIOGRAPHY", "HISTORY", "TRAVEL", "SCIENCE", "TECHNOLOGY", "ART_DESIGN",
                               "SELF_HELP", "BUSINESS", "POETRY", "OTHER"};
const char* const kConditions[] = {"NEW", "LIKE_NEW", "GOOD", "FAIR", "POOR"};
const char* const kPriorities[] = {"HIGH", "MEDIUM", "LOW"};

double secondsSince(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

std::string readerId(int i) {
    char text[37];
    std::snprintf(text, sizeof(text), "00000000-0000-4000-8000-%012d", i);
    return text;
}

class MatchingPerformanceTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_GE(sodium_init(), 0);
        std::mt19937 random(360);  // fixed seed: the same data on every run
        std::uniform_int_distribution<int> title(0, kTitles - 1), genre(0, 15), condition(0, 4), area(1, 6),
            priority(0, 2), coin(0, 1);
        for (int r = 0; r < kReaders; ++r) {
            const auto id = readerId(r);
            for (int b = 0; b < kBooksPerReader; ++b) {
                const int t = title(random);
                copies.push_back(copy("copy-" + std::to_string(r) + "-" + std::to_string(b), id,
                                      "Title " + std::to_string(t), kGenres[t % 16], kConditions[condition(random)],
                                      "en", area(random)));
            }
            for (int w = 0; w < kWishesPerReader; ++w) {
                const auto wishId = "wish-" + std::to_string(r) + "-" + std::to_string(w);
                if (coin(random)) {
                    wishes.push_back(titleWish(wishId, id, "Title " + std::to_string(title(random)),
                                               kPriorities[priority(random)]));
                } else {
                    wishes.push_back(interestWish(wishId, id, kGenres[genre(random)], kPriorities[priority(random)],
                                                  "", kConditions[condition(random) % 3 + 2]));
                }
            }
        }
    }

    std::vector<CopyFacts> copies;
    std::vector<WishFacts> wishes;
};

TEST_F(MatchingPerformanceTest, OneReadersMatchesWithinFiveSeconds) {
    const auto buildStart = Clock::now();
    const ExchangeGraph graph(copies, wishes);
    const double buildSeconds = secondsSince(buildStart);

    const long today = daysSinceEpoch("2026-12-03");
    const std::map<std::string, std::string> names;
    const std::map<int, std::string> areas;
    double slowest = 0;
    std::size_t mostCycles = 0;
    for (int r = 0; r < kReaders; r += kReaders / 50) {  // 50 readers spread across the data
        const auto start = Clock::now();
        auto ranked = rankCycles(cyclesThrough(graph, readerId(r)), today);
        for (std::size_t i = 0; i < ranked.size() && i < 20; ++i) explain(ranked[i].cycle, readerId(r), names, areas);
        slowest = std::max(slowest, secondsSince(start));
        mostCycles = std::max(mostCycles, ranked.size());
    }

    std::cout << "[ PERF     ] graph build " << buildSeconds << " s; slowest reader " << slowest << " s ("
              << mostCycles << " swaps); target " << kTargetSeconds << " s\n";
    EXPECT_LT(buildSeconds + slowest, kTargetSeconds);
}

// The background job has no 5-second target, but must finish well inside its
// 5-minute interval. To keep CI quick this runs on the first 1,000 readers;
// the full 3,000-reader campus took 68 s on 3 Dec 2026 (docs/matching.md).
TEST_F(MatchingPerformanceTest, BackgroundRunFinishesWellWithinItsInterval) {
    constexpr int kJobReaders = 1000;
    const auto lastReader = readerId(kJobReaders - 1);
    std::vector<CopyFacts> someCopies;
    std::vector<WishFacts> someWishes;
    for (const auto& c : copies) {
        if (c.ownerId <= lastReader) someCopies.push_back(c);
    }
    for (const auto& w : wishes) {
        if (w.userId <= lastReader) someWishes.push_back(w);
    }

    const auto start = Clock::now();
    const ExchangeGraph graph(std::move(someCopies), std::move(someWishes));
    const auto recorded = topCyclesForEveryReader(graph, 10, daysSinceEpoch("2026-12-03"));
    const double seconds = secondsSince(start);
    std::cout << "[ PERF     ] background run for " << kJobReaders << " readers " << seconds << " s, "
              << recorded.size() << " swaps recorded (top 10 per reader)" << std::endl;
    EXPECT_LT(seconds, 30.0);
    EXPECT_GT(recorded.size(), 0u);
    EXPECT_LE(recorded.size(), static_cast<std::size_t>(kJobReaders) * 10);
}

}  // namespace
}  // namespace swapcycle::matching
