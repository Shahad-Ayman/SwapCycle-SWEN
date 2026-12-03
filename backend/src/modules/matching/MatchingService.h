#pragma once

// Coordinates graph building, cycle search and proposal creation.
//
// Reads books and wish lists through CatalogService and WishlistSearchService,
// builds an ExchangeGraph, finds 2- and 3-way cycles, ranks and explains them.
// The graph is cached for a few seconds so many readers opening their matches
// at once share one load. Suggestions are read-only: proposals, reservations
// and the final availability re-check belong to the exchange module.

#include <drogon/utils/coroutine.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "CycleFinder.h"
#include "ExchangeGraph.h"
#include "MatchRanker.h"
#include "MatchingTypes.h"
#include "modules/accounts/AccountService.h"
#include "modules/catalog/CatalogService.h"
#include "modules/wishlist_search/WishlistSearchService.h"

namespace swapcycle::matching {

// Books a reader received in completed exchanges. The exchange module will
// provide the real source; until it exists, NoExchangeHistory returns nothing.
class ExchangeHistorySource {
public:
    virtual ~ExchangeHistorySource() = default;
    virtual drogon::Task<std::vector<HistoryBook>> booksReceivedBy(std::string userId) = 0;
};

class NoExchangeHistory final : public ExchangeHistorySource {
public:
    drogon::Task<std::vector<HistoryBook>> booksReceivedBy(std::string) override { co_return std::vector<HistoryBook>{}; }
};

struct MatchingSettings {
    std::chrono::milliseconds snapshotTtl = std::chrono::seconds(15);
    std::size_t recordedPerReader = 10;  // how many of each reader's best swaps the job records
    CycleLimits limits;
};

struct RecommendedListing {
    catalog::ListingView listing;
    std::vector<std::string> reasons;
};

template <typename T>
struct ResultPage {
    std::vector<T> items;
    int page = 1;
    int pageSize = 20;
    std::int64_t total = 0;
};

CopyFacts toFacts(const catalog::BookCopy& copy);
WishFacts toFacts(const wishlist_search::OwnedWishItem& owned);

class MatchingService {
public:
    MatchingService(std::shared_ptr<catalog::CatalogService> catalog,
                    std::shared_ptr<wishlist_search::WishlistSearchService> wishlist,
                    std::shared_ptr<accounts::AccountService> accounts,
                    std::shared_ptr<ExchangeHistorySource> history = std::make_shared<NoExchangeHistory>(),
                    MatchingSettings settings = {});

    // The reader's suggested swaps, best first.
    drogon::Task<ResultPage<MatchView>> suggestionsFor(std::string userId, int page, int pageSize);

    // One of the reader's suggested swaps. NOT_FOUND if it no longer exists or
    // the reader is not part of it (others cannot look at someone's swaps).
    drogon::Task<MatchView> matchFor(std::string userId, std::string matchId);

    // Books the reader might like, with reasons, best first.
    drogon::Task<ResultPage<RecommendedListing>> recommendationsFor(std::string userId, int page, int pageSize);

    // Each reader's best swaps, from fresh data, each swap once. Used by MatchingJob.
    drogon::Task<std::vector<Cycle>> findAllCycles();

private:
    drogon::Task<std::shared_ptr<const ExchangeGraph>> graph(bool fresh = false);
    drogon::Task<std::vector<ScoredCycle>> rankedFor(std::string userId);
    drogon::Task<std::vector<MatchView>> toViews(std::vector<Cycle> cycles, std::string viewerId);

    std::shared_ptr<catalog::CatalogService> catalog_;
    std::shared_ptr<wishlist_search::WishlistSearchService> wishlist_;
    std::shared_ptr<accounts::AccountService> accounts_;
    std::shared_ptr<ExchangeHistorySource> history_;
    MatchingSettings settings_;

    std::mutex cacheMutex_;
    std::shared_ptr<const ExchangeGraph> cachedGraph_;
    std::chrono::steady_clock::time_point cachedAt_;
};

}  // namespace swapcycle::matching
