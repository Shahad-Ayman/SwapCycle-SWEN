#include <gtest/gtest.h>

#include <sodium.h>

#include "MatchingTestData.h"
#include "modules/matching/CycleFinder.h"
#include "modules/matching/MatchRanker.h"

namespace swapcycle::matching {
namespace {

using namespace testdata;

const long kToday = daysSinceEpoch("2026-12-03T00:00:00Z");

Cycle cycleOf(std::vector<Leg> legs) {
    Cycle cycle;
    cycle.dedupeKey = dedupeKey(legs);
    cycle.legs = std::move(legs);
    return cycle;
}

Leg leg(const std::string& giver, const std::string& receiver, CopyFacts book, WishFacts wish) {
    book.ownerId = giver;
    wish.userId = receiver;
    return Leg{giver, receiver, std::move(book), std::move(wish)};
}

class MatchRankerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_GE(sodium_init(), 0); }
};

TEST(DaysSinceEpochTest, ParsesIsoDates) {
    EXPECT_EQ(daysSinceEpoch("1970-01-01T00:00:00Z"), 0);
    EXPECT_EQ(daysSinceEpoch("2000-03-01"), 11017);
    EXPECT_EQ(daysSinceEpoch("2026-12-03T10:00:00Z") - daysSinceEpoch("2026-11-03T10:00:00Z"), 30);
    EXPECT_EQ(daysSinceEpoch("not a date"), -1);
    EXPECT_EQ(daysSinceEpoch("2026-13-01"), -1);
}

TEST_F(MatchRankerTest, TwoWayRanksAboveAnEquivalentThreeWay) {
    const auto twoWay = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY"), interestWish("w1", "b", "MYSTERY")),
                                 leg("b", "a", copy("2", "b", "Y", "MYSTERY"), interestWish("w2", "a", "MYSTERY"))});
    const auto threeWay = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY"), interestWish("w1", "b", "MYSTERY")),
                                   leg("b", "c", copy("2", "b", "Y", "MYSTERY"), interestWish("w2", "c", "MYSTERY")),
                                   leg("c", "a", copy("3", "c", "Z", "MYSTERY"), interestWish("w3", "a", "MYSTERY"))});
    EXPECT_GT(scoreCycle(twoWay, kToday), scoreCycle(threeWay, kToday));
}

TEST_F(MatchRankerTest, ExactTitlesRankAboveBroadInterests) {
    const auto titles = cycleOf({leg("a", "b", copy("1", "a", "Emma", "ROMANCE"), titleWish("w1", "b", "Emma")),
                                 leg("b", "a", copy("2", "b", "Dune", "SCIENCE_FICTION"), titleWish("w2", "a", "Dune"))});
    const auto genres =
        cycleOf({leg("a", "b", copy("1", "a", "Emma", "ROMANCE"), interestWish("w1", "b", "ROMANCE")),
                 leg("b", "a", copy("2", "b", "Dune", "SCIENCE_FICTION"), interestWish("w2", "a", "SCIENCE_FICTION"))});
    EXPECT_GT(scoreCycle(titles, kToday), scoreCycle(genres, kToday));
}

TEST_F(MatchRankerTest, SameExchangeAreaRanksHigher) {
    const auto near = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY", "GOOD", "en", 2), interestWish("w1", "b", "MYSTERY")),
                               leg("b", "a", copy("2", "b", "Y", "MYSTERY", "GOOD", "en", 2), interestWish("w2", "a", "MYSTERY"))});
    const auto apart = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY", "GOOD", "en", 2), interestWish("w1", "b", "MYSTERY")),
                                leg("b", "a", copy("2", "b", "Y", "MYSTERY", "GOOD", "en", 5), interestWish("w2", "a", "MYSTERY"))});
    EXPECT_GT(scoreCycle(near, kToday), scoreCycle(apart, kToday));
}

TEST_F(MatchRankerTest, LongerWaitingWishesRankHigher) {
    auto old = interestWish("w1", "b", "MYSTERY");
    old.createdAt = "2026-10-01T10:00:00Z";
    const auto waited = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY"), old),
                                 leg("b", "a", copy("2", "b", "Y", "MYSTERY"), interestWish("w2", "a", "MYSTERY"))});
    const auto fresh = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY"), interestWish("w1", "b", "MYSTERY")),
                                leg("b", "a", copy("2", "b", "Y", "MYSTERY"), interestWish("w2", "a", "MYSTERY"))});
    EXPECT_GT(scoreCycle(waited, kToday), scoreCycle(fresh, kToday));
}

TEST_F(MatchRankerTest, WhoTheReadersAreDoesNotChangeTheScore) {
    // Same books and wishes; only the reader ids differ (for example a brand-new
    // account versus a long-standing one). Fair ranking gives the same score.
    const auto established = cycleOf({leg("old-reader", "b", copy("1", "", "X", "MYSTERY"), titleWish("w1", "", "X")),
                                      leg("b", "old-reader", copy("2", "", "Y", "TRAVEL"), interestWish("w2", "", "TRAVEL"))});
    const auto newcomer = cycleOf({leg("new-reader", "b", copy("1", "", "X", "MYSTERY"), titleWish("w1", "", "X")),
                                   leg("b", "new-reader", copy("2", "", "Y", "TRAVEL"), interestWish("w2", "", "TRAVEL"))});
    EXPECT_EQ(scoreCycle(established, kToday), scoreCycle(newcomer, kToday));
}

TEST_F(MatchRankerTest, TiesAreBrokenByDedupeKeyNotInputOrder) {
    auto a = cycleOf({leg("a", "b", copy("1", "a", "X", "MYSTERY"), interestWish("w1", "b", "MYSTERY")),
                      leg("b", "a", copy("2", "b", "Y", "MYSTERY"), interestWish("w2", "a", "MYSTERY"))});
    auto b = cycleOf({leg("c", "d", copy("3", "c", "X", "MYSTERY"), interestWish("w3", "d", "MYSTERY")),
                      leg("d", "c", copy("4", "d", "Y", "MYSTERY"), interestWish("w4", "c", "MYSTERY"))});
    ASSERT_EQ(scoreCycle(a, kToday), scoreCycle(b, kToday));
    const auto forward = rankCycles({a, b}, kToday);
    const auto backward = rankCycles({b, a}, kToday);
    EXPECT_EQ(forward[0].cycle.dedupeKey, backward[0].cycle.dedupeKey);
    EXPECT_LT(forward[0].cycle.dedupeKey, forward[1].cycle.dedupeKey);
}

}  // namespace
}  // namespace swapcycle::matching
