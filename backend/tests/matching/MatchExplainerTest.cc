#include <gtest/gtest.h>

#include <sodium.h>

#include "MatchingTestData.h"
#include "modules/matching/CycleFinder.h"
#include "modules/matching/ExchangeGraph.h"
#include "modules/matching/MatchExplainer.h"

namespace swapcycle::matching {
namespace {

using namespace testdata;

const std::map<std::string, std::string> kNames{{"sara", "Sara"}, {"ali", "Ali"}, {"noor", "Noor"}};
const std::map<int, std::string> kAreas{{1, "Main Library"}};

class MatchExplainerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_GE(sodium_init(), 0); }
};

std::string allText(const MatchView& view) {
    std::string text = view.summary;
    for (const auto& leg : view.legs) {
        for (const auto& reason : leg.reasons) text += " " + reason.text;
    }
    return text;
}

TEST_F(MatchExplainerTest, ExplainsEachHandOverInPlainLanguage) {
    Leg leg{"ali", "sara", copy("c1", "ali", "Dune", "SCIENCE_FICTION", "GOOD", "en"),
            titleWish("w1", "sara", "Dune", "HIGH", "en", "FAIR")};
    const auto reasons = explainLeg(leg, "ali", kNames);
    ASSERT_EQ(reasons.size(), 3u);
    EXPECT_EQ(reasons[0].code, "WISHLIST_TITLE");
    EXPECT_EQ(reasons[0].text, "\xE2\x80\x9C" "Dune\xE2\x80\x9D is on Sara's wish list.");
    EXPECT_EQ(reasons[1].code, "LANGUAGE");
    EXPECT_EQ(reasons[1].text, "It is in English, the language Sara asked for.");
    EXPECT_EQ(reasons[2].code, "CONDITION");
    EXPECT_EQ(reasons[2].text, "Its condition (Good) meets Sara's minimum of Fair.");
}

TEST_F(MatchExplainerTest, SpeaksToTheViewerAsYou) {
    Leg leg{"ali", "sara", copy("c1", "ali", "Atlas", "TRAVEL"), interestWish("w1", "sara", "TRAVEL")};
    const auto reasons = explainLeg(leg, "sara", kNames);
    ASSERT_EQ(reasons.size(), 1u);  // no language or condition rule on this wish
    EXPECT_EQ(reasons[0].code, "WISHLIST_INTEREST");
    EXPECT_EQ(reasons[0].text, "You are looking for travel books.");
}

TEST_F(MatchExplainerTest, ThreeWaySummaryExplainsWhyNoDirectSwap) {
    ExchangeGraph graph({copy("mystery", "sara", "M", "MYSTERY"), copy("travel", "ali", "T", "TRAVEL"),
                         copy("biography", "noor", "B", "BIOGRAPHY")},
                        {interestWish("w1", "ali", "MYSTERY"), interestWish("w2", "noor", "TRAVEL"),
                         interestWish("w3", "sara", "BIOGRAPHY")});
    const auto cycles = cyclesThrough(graph, "ali");
    ASSERT_EQ(cycles.size(), 1u);

    const auto view = explain(cycles[0], "noor", kNames, kAreas);
    EXPECT_EQ(view.id, cycles[0].dedupeKey);
    EXPECT_EQ(view.size, 3);
    EXPECT_EQ(view.summary,
              "A three-way swap: no direct swap works between you, Sara and Ali, but if each of you gives one book, "
              "everyone receives a book they asked for.");
    ASSERT_EQ(view.legs.size(), 3u);
    EXPECT_EQ(view.legs[0].giver.displayName, "You");  // the viewer's own hand-over comes first
    EXPECT_EQ(view.youGive.copyId, "biography");
    EXPECT_EQ(view.youReceive.copyId, "travel");
    ASSERT_TRUE(view.youGive.exchangeArea);
    EXPECT_EQ(view.youGive.exchangeArea->name, "Main Library");
}

TEST_F(MatchExplainerTest, TwoWaySummary) {
    ExchangeGraph graph({copy("a", "sara", "Emma", "ROMANCE"), copy("b", "ali", "Dune", "SCIENCE_FICTION")},
                        {titleWish("w1", "sara", "Dune"), titleWish("w2", "ali", "Emma")});
    const auto cycles = cyclesThrough(graph, "sara");
    ASSERT_EQ(cycles.size(), 1u);
    EXPECT_EQ(explain(cycles[0], "sara", kNames, kAreas).summary,
              "A direct swap: you and Ali each have a book the other wants.");
}

TEST_F(MatchExplainerTest, UsesOnlyDisplayNamesAndAFallbackForUnknownReaders) {
    ExchangeGraph graph({copy("a", "sara", "Emma", "ROMANCE"), copy("b", "stranger", "Dune", "SCIENCE_FICTION")},
                        {titleWish("w1", "sara", "Dune"), titleWish("w2", "stranger", "Emma")});
    const auto view = explain(cyclesThrough(graph, "sara")[0], "sara", kNames, kAreas);
    const auto text = allText(view);
    EXPECT_NE(text.find("Another reader"), std::string::npos);
    EXPECT_EQ(text.find("stranger"), std::string::npos);  // internal ids never appear in the text
    EXPECT_EQ(text.find('@'), std::string::npos);
}

}  // namespace
}  // namespace swapcycle::matching
