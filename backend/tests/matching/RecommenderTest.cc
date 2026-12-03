#include <gtest/gtest.h>

#include "MatchingTestData.h"
#include "modules/matching/Recommender.h"

namespace swapcycle::matching {
namespace {

using namespace testdata;

RecommendationInput reader() {
    RecommendationInput input;
    input.readerId = "sara";
    return input;
}

std::vector<std::string> ids(const std::vector<Recommendation>& recs) {
    std::vector<std::string> out;
    for (const auto& rec : recs) out.push_back(rec.copyId);
    return out;
}

TEST(RecommenderTest, WishedTitleComesFirstThenWishedGenreThenProfileInterest) {
    auto input = reader();
    input.wishes = {titleWish("w1", "sara", "Dune"), interestWish("w2", "sara", "TRAVEL")};
    input.interests = {"NON_FICTION"};
    const auto recs = recommend(input, {copy("history", "ali", "SPQR", "HISTORY"),
                                        copy("travel", "ali", "Atlas", "TRAVEL"),
                                        copy("dune", "noor", "Dune", "SCIENCE_FICTION")});
    EXPECT_EQ(ids(recs), (std::vector<std::string>{"dune", "travel", "history"}));
    EXPECT_EQ(recs[0].reasons.front(), "It is on your wish list.");
    EXPECT_EQ(recs[2].reasons.front(), "Matches your interest in Non-fiction.");
}

TEST(RecommenderTest, NeverRecommendsYourOwnBooksOrIrrelevantOnes) {
    auto input = reader();
    input.interests = {"FICTION"};
    input.meetingAreaId = 1;
    const auto recs = recommend(input, {copy("mine", "sara", "My Mystery", "MYSTERY"),
                                        copy("business", "ali", "Ledger", "BUSINESS", "GOOD", "en", 1)});
    EXPECT_TRUE(recs.empty());  // same area alone is not a reason to recommend
}

TEST(RecommenderTest, UsesPastExchangesWhenThereAreSome) {
    auto input = reader();
    input.received = {HistoryBook{"Agatha Christie", "MYSTERY", "en"}};
    const auto recs = recommend(input, {copy("christie", "ali", "Poirot", "THRILLER", "GOOD", "en", 1, "Agatha Christie"),
                                        copy("mystery", "ali", "Other", "MYSTERY")});
    ASSERT_EQ(recs.size(), 2u);
    EXPECT_EQ(recs[0].copyId, "christie");
    EXPECT_EQ(recs[0].reasons.front(), "You swapped for a book by Agatha Christie before.");
    EXPECT_EQ(recs[1].reasons.front(), "Like Mystery books you swapped for before.");
}

TEST(RecommenderTest, NewReadersWithoutHistoryStillGetRecommendations) {
    auto input = reader();
    input.interests = {"SCIENCE"};
    const auto recs = recommend(input, {copy("cosmos", "ali", "Cosmos", "SCIENCE")});
    ASSERT_EQ(recs.size(), 1u);
}

TEST(RecommenderTest, MentionsNearbyBooks) {
    auto input = reader();
    input.interests = {"SCIENCE"};
    input.meetingAreaId = 3;
    input.meetingAreaName = "Science Quarter";
    const auto recs = recommend(input, {copy("far", "ali", "A", "SCIENCE", "GOOD", "en", 1),
                                        copy("near", "noor", "B", "SCIENCE", "GOOD", "en", 3)});
    ASSERT_EQ(recs.size(), 2u);
    EXPECT_EQ(recs[0].copyId, "near");
    EXPECT_EQ(recs[0].reasons.back(), "Available in your area (Science Quarter).");
}

}  // namespace
}  // namespace swapcycle::matching
