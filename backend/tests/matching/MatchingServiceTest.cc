#include <gtest/gtest.h>

#include <map>
#include <set>

#include "jobs/MatchingJob.h"
#include "modules/accounts/AccountSecurity.h"
#include "modules/matching/MatchingService.h"
#include "support/FakeRepositories.h"

namespace swapcycle::matching {
namespace {

using common::ErrorCode;
using swapcycle::testing::expectApiError;

class FakeMatchingRepository : public MatchingRepository {
public:
    std::map<std::string, std::vector<std::string>> open;  // dedupe key -> participants
    std::map<std::string, bool> notified;                   // "user|key"
    int runs = 0;

    drogon::Task<std::string> currentTime() override {
        ++runs;
        co_return "2026-12-03T10:00:0" + std::to_string(runs) + "Z";
    }
    drogon::Task<void> recordCycle(Cycle cycle) override {
        std::vector<std::string> users;
        for (const auto& leg : cycle.legs) users.push_back(leg.giverId);
        open[cycle.dedupeKey] = users;
        seenThisRun.insert(cycle.dedupeKey);
        co_return;
    }
    drogon::Task<int> closeNotSeenSince(std::string) override {
        int closed = 0;
        for (auto it = open.begin(); it != open.end();) {
            if (seenThisRun.count(it->first)) {
                ++it;
            } else {
                it = open.erase(it);
                ++closed;
            }
        }
        seenThisRun.clear();
        co_return closed;
    }
    drogon::Task<std::vector<MatchNotice>> claimUnnotified() override {
        std::vector<MatchNotice> notices;
        for (const auto& entry : open) {
            for (const auto& user : entry.second) {
                auto& done = notified[user + "|" + entry.first];
                if (done) continue;
                done = true;
                notices.push_back({user, entry.first, static_cast<int>(entry.second.size())});
            }
        }
        co_return notices;
    }

private:
    std::set<std::string> seenThisRun;
};

class CountingNotifier : public jobs::MatchNotifier {
public:
    std::vector<MatchNotice> notices;
    void newMatch(const MatchNotice& notice) override { notices.push_back(notice); }
};

catalog::BookInput book(const std::string& title, const std::string& genre) {
    catalog::BookInput input;
    input.title = title;
    input.author = "An Author";
    input.language = "en";
    input.genre = genre;
    input.condition = "GOOD";
    input.exchangeAreaId = 1;
    return input;
}

wishlist_search::WishItemInput wantsGenre(const std::string& genre) {
    wishlist_search::WishItemInput input;
    input.kind = "INTEREST";
    input.genre = genre;
    return input;
}

class MatchingServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(accounts::security::initialise());
        accounts = std::make_shared<accounts::AccountService>(
            std::make_shared<swapcycle::testing::FakeAccountRepository>(),
            accounts::AccountSettings{"test-secret-that-is-definitely-32-bytes-long"});
        catalogRepository = std::make_shared<swapcycle::testing::FakeCatalogRepository>();
        catalog = std::make_shared<catalog::CatalogService>(
            catalogRepository, std::make_shared<swapcycle::testing::FakePhotoStore>(), accounts);
        wishlistRepository = std::make_shared<swapcycle::testing::FakeWishlistRepository>();
        wishlist = std::make_shared<wishlist_search::WishlistSearchService>(wishlistRepository, catalog);
        MatchingSettings settings;
        settings.snapshotTtl = std::chrono::milliseconds(0);  // always read fresh data in tests
        service = std::make_shared<MatchingService>(catalog, wishlist, accounts,
                                                    std::make_shared<NoExchangeHistory>(), settings);

        sara = reader("sara@example.com", "Sara");
        ali = reader("ali@example.com", "Ali");
        noor = reader("noor@example.com", "Noor");
        outsider = reader("eve@example.com", "Eve");

        // The brief's example: a three-way cycle and no direct swap.
        saraBook = list(sara, book("The Hound of the Baskervilles", "MYSTERY"));
        aliBook = list(ali, book("In Patagonia", "TRAVEL"));
        noorBook = list(noor, book("Long Walk to Freedom", "BIOGRAPHY"));
        want(ali, wantsGenre("MYSTERY"));
        want(noor, wantsGenre("TRAVEL"));
        want(sara, wantsGenre("BIOGRAPHY"));
    }

    std::string reader(const std::string& email, const std::string& name) {
        return drogon::sync_wait(accounts->registerUser(email, "password123", name)).user.id;
    }
    std::string list(const std::string& owner, catalog::BookInput input) {
        return drogon::sync_wait(catalog->createListing(owner, std::move(input))).copy.id;
    }
    void want(const std::string& user, wishlist_search::WishItemInput input) {
        drogon::sync_wait(wishlist->addWishItem(user, std::move(input)));
    }

    std::shared_ptr<accounts::AccountService> accounts;
    std::shared_ptr<swapcycle::testing::FakeCatalogRepository> catalogRepository;
    std::shared_ptr<catalog::CatalogService> catalog;
    std::shared_ptr<swapcycle::testing::FakeWishlistRepository> wishlistRepository;
    std::shared_ptr<wishlist_search::WishlistSearchService> wishlist;
    std::shared_ptr<MatchingService> service;
    std::string sara, ali, noor, outsider;
    std::string saraBook, aliBook, noorBook;
};

TEST_F(MatchingServiceTest, EachParticipantSeesTheSameSwapFromTheirSide) {
    const auto forSara = drogon::sync_wait(service->suggestionsFor(sara, 1, 20));
    const auto forNoor = drogon::sync_wait(service->suggestionsFor(noor, 1, 20));
    ASSERT_EQ(forSara.total, 1);
    ASSERT_EQ(forNoor.total, 1);
    EXPECT_EQ(forSara.items[0].id, forNoor.items[0].id);
    EXPECT_EQ(forSara.items[0].youGive.copyId, saraBook);
    EXPECT_EQ(forSara.items[0].youReceive.copyId, noorBook);
    EXPECT_EQ(forNoor.items[0].youGive.copyId, noorBook);
    EXPECT_EQ(forSara.items[0].legs[0].receiver.displayName, "Ali");
}

TEST_F(MatchingServiceTest, OnlyParticipantsCanOpenASwap) {
    const auto matchId = drogon::sync_wait(service->suggestionsFor(sara, 1, 20)).items.at(0).id;
    EXPECT_EQ(drogon::sync_wait(service->matchFor(ali, matchId)).id, matchId);
    expectApiError(service->matchFor(outsider, matchId), ErrorCode::NotFound);
    expectApiError(service->matchFor(sara, "not-a-match-id"), ErrorCode::NotFound);
}

TEST_F(MatchingServiceTest, WithdrawnBooksAndFoundWishesDropOut) {
    drogon::sync_wait(catalog->withdraw(ali, aliBook));
    EXPECT_EQ(drogon::sync_wait(service->suggestionsFor(sara, 1, 20)).total, 0);
    drogon::sync_wait(catalog->relist(ali, aliBook));
    EXPECT_EQ(drogon::sync_wait(service->suggestionsFor(sara, 1, 20)).total, 1);

    const auto saraWish = drogon::sync_wait(wishlist->listWishItems(sara)).at(0).id;
    wishlist_search::WishItemUpdate gotIt;
    gotIt.fulfilled = true;
    drogon::sync_wait(wishlist->updateWishItem(sara, saraWish, gotIt));
    EXPECT_EQ(drogon::sync_wait(service->suggestionsFor(sara, 1, 20)).total, 0);
}

TEST_F(MatchingServiceTest, PagesThroughSuggestions) {
    const auto page2 = drogon::sync_wait(service->suggestionsFor(sara, 2, 20));
    EXPECT_EQ(page2.total, 1);
    EXPECT_TRUE(page2.items.empty());
}

TEST_F(MatchingServiceTest, RecommendsFromInterestsAndWishes) {
    accounts::ProfileUpdate update;
    update.interests = std::vector<std::string>{"NON_FICTION"};
    drogon::sync_wait(accounts->updateProfile(outsider, update));
    const auto recs = drogon::sync_wait(service->recommendationsFor(outsider, 1, 20));
    // Eve likes non-fiction: the travel book and the biography, not the mystery.
    ASSERT_EQ(recs.total, 2);
    for (const auto& item : recs.items) EXPECT_NE(item.listing.copy.id, saraBook);
    EXPECT_FALSE(recs.items[0].reasons.empty());
}

TEST_F(MatchingServiceTest, JobRecordsEachSwapOnceAndNotifiesEachReaderOnce) {
    auto repository = std::make_shared<FakeMatchingRepository>();
    auto notifier = std::make_shared<CountingNotifier>();
    auto job = std::make_shared<jobs::MatchingJob>(service, repository, notifier);

    const auto first = drogon::sync_wait(job->runOnce());
    EXPECT_EQ(first.swapsFound, 1u);
    EXPECT_EQ(first.readersNotified, 3u);

    const auto second = drogon::sync_wait(job->runOnce());
    EXPECT_EQ(second.swapsFound, 1u);
    EXPECT_EQ(second.readersNotified, 0u);  // nobody is told twice
    EXPECT_EQ(repository->open.size(), 1u);

    drogon::sync_wait(catalog->withdraw(noor, noorBook));
    const auto third = drogon::sync_wait(job->runOnce());
    EXPECT_EQ(third.swapsFound, 0u);
    EXPECT_EQ(third.swapsClosed, 1);
    EXPECT_EQ(notifier->notices.size(), 3u);
}

}  // namespace
}  // namespace swapcycle::matching
