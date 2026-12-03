#include <gtest/gtest.h>

#include <sodium.h>

#include <algorithm>
#include <set>

#include "MatchingTestData.h"
#include "modules/matching/CycleFinder.h"
#include "modules/matching/ExchangeGraph.h"

namespace swapcycle::matching {
namespace {

using namespace testdata;

class CycleFinderTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_GE(sodium_init(), 0); }
};

// ---- satisfies: the rules that decide whether a book fits a wish -----------

TEST(SatisfiesTest, TitleWishNeedsSameTitleIgnoringCaseAndSpaces) {
    const auto book = copy("c1", "ali", "The  Hound of the Baskervilles", "MYSTERY");
    EXPECT_TRUE(satisfies(titleWish("w", "sara", "the hound of the baskervilles "), book));
    EXPECT_FALSE(satisfies(titleWish("w", "sara", "The Hound"), book));
}

TEST(SatisfiesTest, TitleWishChecksAuthorOnlyWhenGiven) {
    const auto book = copy("c1", "ali", "Emma", "ROMANCE", "GOOD", "en", 1, "Jane Austen");
    EXPECT_TRUE(satisfies(titleWish("w", "sara", "Emma"), book));
    EXPECT_TRUE(satisfies(titleWish("w", "sara", "Emma", "MEDIUM", "", "", "jane austen"), book));
    EXPECT_FALSE(satisfies(titleWish("w", "sara", "Emma", "MEDIUM", "", "", "Someone Else"), book));
}

TEST(SatisfiesTest, InterestWishNeedsSameGenre) {
    EXPECT_TRUE(satisfies(interestWish("w", "sara", "TRAVEL"), copy("c1", "ali", "Atlas", "TRAVEL")));
    EXPECT_FALSE(satisfies(interestWish("w", "sara", "TRAVEL"), copy("c1", "ali", "Atlas", "HISTORY")));
}

TEST(SatisfiesTest, LanguageAndMinimumConditionAreThresholds) {
    const auto fairArabic = copy("c1", "ali", "Atlas", "TRAVEL", "FAIR", "ar");
    EXPECT_FALSE(satisfies(interestWish("w", "sara", "TRAVEL", "MEDIUM", "en"), fairArabic));
    EXPECT_TRUE(satisfies(interestWish("w", "sara", "TRAVEL", "MEDIUM", "ar"), fairArabic));
    EXPECT_FALSE(satisfies(interestWish("w", "sara", "TRAVEL", "MEDIUM", "", "GOOD"), fairArabic));
    EXPECT_TRUE(satisfies(interestWish("w", "sara", "TRAVEL", "MEDIUM", "", "FAIR"), fairArabic));
}

TEST(SatisfiesTest, NeverYourOwnBook) {
    EXPECT_FALSE(satisfies(interestWish("w", "ali", "TRAVEL"), copy("c1", "ali", "Atlas", "TRAVEL")));
}

TEST(BestLegTest, PrefersExactTitleThenPriorityThenCondition) {
    ExchangeGraph graph({copy("fair", "ali", "Dune", "SCIENCE_FICTION", "FAIR"),
                         copy("new", "ali", "Dune", "SCIENCE_FICTION", "NEW"),
                         copy("other", "ali", "Solaris", "SCIENCE_FICTION", "NEW")},
                        {interestWish("w1", "sara", "SCIENCE_FICTION", "HIGH"), titleWish("w2", "sara", "Dune", "LOW")});
    const auto leg = graph.bestLeg("ali", "sara");
    ASSERT_TRUE(leg);
    EXPECT_EQ(leg->wish.wishId, "w2");     // a title match beats a genre match, even at lower priority
    EXPECT_EQ(leg->copy.copyId, "new");    // the better copy of that title
}

// ---- cycles ------------------------------------------------------------------

// The brief's example: Sara offers a mystery novel, Ali a travel book, Noor a
// biography. No direct swap works, but a three-way cycle satisfies all three.
ExchangeGraph saraAliNoor() {
    return ExchangeGraph({copy("mystery", "sara", "The Hound of the Baskervilles", "MYSTERY"),
                          copy("travel", "ali", "In Patagonia", "TRAVEL"),
                          copy("biography", "noor", "Long Walk to Freedom", "BIOGRAPHY")},
                         {interestWish("w-ali", "ali", "MYSTERY"), interestWish("w-noor", "noor", "TRAVEL"),
                          interestWish("w-sara", "sara", "BIOGRAPHY")});
}

TEST_F(CycleFinderTest, FindsTheThreeWayCycleWhenNoDirectSwapWorks) {
    const auto graph = saraAliNoor();
    const auto cycles = cyclesThrough(graph, "sara");
    ASSERT_EQ(cycles.size(), 1u);
    const auto& legs = cycles[0].legs;
    ASSERT_EQ(legs.size(), 3u);
    EXPECT_EQ(legs[0].giverId, "sara");
    EXPECT_EQ(legs[0].receiverId, "ali");
    EXPECT_EQ(legs[0].copy.copyId, "mystery");
    EXPECT_EQ(legs[1].giverId, "ali");
    EXPECT_EQ(legs[1].receiverId, "noor");
    EXPECT_EQ(legs[2].giverId, "noor");
    EXPECT_EQ(legs[2].receiverId, "sara");
}

TEST_F(CycleFinderTest, FindsTwoWaySwaps) {
    ExchangeGraph graph({copy("a", "sara", "Emma", "ROMANCE"), copy("b", "ali", "Dune", "SCIENCE_FICTION")},
                        {titleWish("w1", "sara", "Dune"), titleWish("w2", "ali", "Emma")});
    const auto cycles = cyclesThrough(graph, "ali");
    ASSERT_EQ(cycles.size(), 1u);
    EXPECT_EQ(cycles[0].legs.size(), 2u);
    EXPECT_EQ(cycles[0].legs[0].giverId, "ali");
}

TEST_F(CycleFinderTest, NoCycleWhenOneReaderWantsNothing) {
    ExchangeGraph graph({copy("a", "sara", "Emma", "ROMANCE"), copy("b", "ali", "Dune", "SCIENCE_FICTION")},
                        {titleWish("w1", "sara", "Dune")});
    EXPECT_TRUE(cyclesThrough(graph, "sara").empty());
    EXPECT_TRUE(allCycles(graph).empty());
}

TEST_F(CycleFinderTest, NeverSearchesLongerThanThree) {
    // A 4-way chain: a -> b -> c -> d -> a. Only cycles of 2 and 3 are allowed.
    ExchangeGraph graph({copy("ca", "a", "A", "MYSTERY"), copy("cb", "b", "B", "TRAVEL"),
                         copy("cc", "c", "C", "HISTORY"), copy("cd", "d", "D", "POETRY")},
                        {interestWish("wb", "b", "MYSTERY"), interestWish("wc", "c", "TRAVEL"),
                         interestWish("wd", "d", "HISTORY"), interestWish("wa", "a", "POETRY")});
    EXPECT_TRUE(allCycles(graph).empty());
}

TEST_F(CycleFinderTest, EveryReaderGivesAndReceivesExactlyOneDistinctCopy) {
    const auto graph = saraAliNoor();
    for (const auto& cycle : allCycles(graph)) {
        std::set<std::string> givers, receivers, copies;
        for (const auto& leg : cycle.legs) {
            givers.insert(leg.giverId);
            receivers.insert(leg.receiverId);
            copies.insert(leg.copy.copyId);
        }
        EXPECT_EQ(givers.size(), cycle.legs.size());
        EXPECT_EQ(givers, receivers);
        EXPECT_EQ(copies.size(), cycle.legs.size());
    }
}

TEST_F(CycleFinderTest, DedupeKeyIsTheSameWhereverTheSearchStarts) {
    const auto graph = saraAliNoor();
    const auto fromSara = cyclesThrough(graph, "sara");
    const auto fromAli = cyclesThrough(graph, "ali");
    const auto fromNoor = cyclesThrough(graph, "noor");
    ASSERT_EQ(fromSara.size(), 1u);
    ASSERT_EQ(fromAli.size(), 1u);
    ASSERT_EQ(fromNoor.size(), 1u);
    EXPECT_EQ(fromSara[0].dedupeKey, fromAli[0].dedupeKey);
    EXPECT_EQ(fromSara[0].dedupeKey, fromNoor[0].dedupeKey);
    EXPECT_EQ(fromSara[0].dedupeKey.size(), 64u);
}

TEST_F(CycleFinderTest, DedupeKeyRotatesSoLowestIdComesFirst) {
    std::vector<Leg> legs(3);
    legs[0].giverId = "noor";
    legs[0].copy.copyId = "biography";
    legs[1].giverId = "sara";
    legs[1].copy.copyId = "mystery";
    legs[2].giverId = "ali";
    legs[2].copy.copyId = "travel";
    std::vector<Leg> rotated{legs[2], legs[0], legs[1]};
    EXPECT_EQ(dedupeKey(legs), dedupeKey(rotated));

    auto otherCopy = legs;
    otherCopy[0].copy.copyId = "another-biography";
    EXPECT_NE(dedupeKey(legs), dedupeKey(otherCopy));
}

TEST_F(CycleFinderTest, AllCyclesListsEachSwapOnce) {
    ExchangeGraph graph({copy("mystery", "sara", "M", "MYSTERY"), copy("travel", "ali", "T", "TRAVEL"),
                         copy("biography", "noor", "B", "BIOGRAPHY"), copy("emma", "sara", "Emma", "ROMANCE")},
                        {interestWish("w-ali", "ali", "MYSTERY"), interestWish("w-noor", "noor", "TRAVEL"),
                         interestWish("w-sara", "sara", "BIOGRAPHY"), interestWish("w-ali2", "ali", "ROMANCE"),
                         interestWish("w-sara2", "sara", "TRAVEL")});
    const auto cycles = allCycles(graph);
    std::set<std::string> keys;
    for (const auto& cycle : cycles) keys.insert(cycle.dedupeKey);
    EXPECT_EQ(keys.size(), cycles.size());
    const auto twoWay = std::count_if(cycles.begin(), cycles.end(), [](const Cycle& c) { return c.legs.size() == 2; });
    const auto threeWay = std::count_if(cycles.begin(), cycles.end(), [](const Cycle& c) { return c.legs.size() == 3; });
    EXPECT_EQ(twoWay, 1);    // sara <-> ali
    EXPECT_EQ(threeWay, 1);  // sara -> ali -> noor -> sara
}

TEST_F(CycleFinderTest, ThreeWaySearchStopsAtTheLimit) {
    std::vector<CopyFacts> copies{copy("mine", "me", "Mine", "MYSTERY")};
    std::vector<WishFacts> wishes{interestWish("w-me", "me", "TRAVEL")};
    for (int i = 0; i < 20; ++i) {
        const auto second = "b" + std::to_string(i);
        const auto third = "c" + std::to_string(i);
        copies.push_back(copy("bc" + std::to_string(i), second, "Hist", "HISTORY"));
        copies.push_back(copy("cc" + std::to_string(i), third, "Trip", "TRAVEL"));
        wishes.push_back(interestWish("wb" + std::to_string(i), second, "MYSTERY"));
        wishes.push_back(interestWish("wc" + std::to_string(i), third, "HISTORY"));
    }
    ExchangeGraph graph(std::move(copies), std::move(wishes));
    CycleLimits limits;
    limits.maxThreeWayPerReader = 7;
    EXPECT_EQ(cyclesThrough(graph, "me", limits).size(), 7u);
}

}  // namespace
}  // namespace swapcycle::matching
