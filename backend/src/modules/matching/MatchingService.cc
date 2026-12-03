#include "MatchingService.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "MatchExplainer.h"
#include "Recommender.h"
#include "common/ApiError.h"

namespace swapcycle::matching {

namespace {

using common::ApiError;
using common::ErrorCode;

constexpr const char* kNoLongerAvailable =
    "This swap is no longer available. A book may have been withdrawn or reserved, or a wish list entry changed.";

long todayDays() {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
    return static_cast<long>(seconds / 86400);
}

bool isMatchId(const std::string& id) {
    return id.size() == 64 &&
           std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

// [begin, end) of the requested page within `total` items.
std::pair<std::size_t, std::size_t> pageBounds(std::size_t total, int page, int pageSize) {
    const auto begin = std::min(total, static_cast<std::size_t>(page - 1) * static_cast<std::size_t>(pageSize));
    const auto end = std::min(total, begin + static_cast<std::size_t>(pageSize));
    return {begin, end};
}

}  // namespace

CopyFacts toFacts(const catalog::BookCopy& copy) {
    CopyFacts facts;
    facts.copyId = copy.id;
    facts.ownerId = copy.ownerId;
    facts.title = copy.title;
    facts.author = copy.author;
    facts.edition = copy.edition;
    facts.language = copy.language;
    facts.genre = copy.genre;
    facts.condition = copy.condition;
    facts.conditionRank = conditionRank(copy.condition);
    facts.areaId = copy.exchangeAreaId;
    facts.createdAt = copy.createdAt;
    facts.titleKey = normaliseKey(copy.title);
    facts.authorKey = normaliseKey(copy.author);
    return facts;
}

WishFacts toFacts(const wishlist_search::OwnedWishItem& owned) {
    const auto& details = owned.item.details;
    WishFacts facts;
    facts.wishId = owned.item.id;
    facts.userId = owned.userId;
    facts.kind = details.kind;
    facts.title = details.title.value_or("");
    facts.titleKey = normaliseKey(facts.title);
    facts.authorKey = normaliseKey(details.author.value_or(""));
    facts.genre = details.genre.value_or("");
    facts.language = details.language.value_or("");
    facts.minCondition = details.minCondition.value_or("");
    facts.minConditionRank = conditionRank(facts.minCondition);
    facts.priority = details.priority;
    facts.createdAt = owned.item.createdAt;
    return facts;
}

MatchingService::MatchingService(std::shared_ptr<catalog::CatalogService> catalog,
                                 std::shared_ptr<wishlist_search::WishlistSearchService> wishlist,
                                 std::shared_ptr<accounts::AccountService> accounts,
                                 std::shared_ptr<ExchangeHistorySource> history, MatchingSettings settings)
    : catalog_(std::move(catalog)),
      wishlist_(std::move(wishlist)),
      accounts_(std::move(accounts)),
      history_(std::move(history)),
      settings_(settings) {}

drogon::Task<std::shared_ptr<const ExchangeGraph>> MatchingService::graph(bool fresh) {
    std::shared_ptr<const ExchangeGraph> cached;
    {
        std::lock_guard lock(cacheMutex_);
        if (!fresh && cachedGraph_ && std::chrono::steady_clock::now() - cachedAt_ < settings_.snapshotTtl) {
            cached = cachedGraph_;
        }
    }
    if (cached) co_return cached;

    const auto copies = co_await catalog_->listAvailableCopies();
    const auto wishes = co_await wishlist_->listOpenWishItems();
    std::vector<CopyFacts> copyFacts;
    copyFacts.reserve(copies.size());
    for (const auto& copy : copies) copyFacts.push_back(toFacts(copy));
    std::vector<WishFacts> wishFacts;
    wishFacts.reserve(wishes.size());
    for (const auto& wish : wishes) wishFacts.push_back(toFacts(wish));

    auto built = std::make_shared<const ExchangeGraph>(std::move(copyFacts), std::move(wishFacts));
    {
        std::lock_guard lock(cacheMutex_);
        cachedGraph_ = built;
        cachedAt_ = std::chrono::steady_clock::now();
    }
    co_return built;
}

drogon::Task<std::vector<ScoredCycle>> MatchingService::rankedFor(std::string userId) {
    const auto snapshot = co_await graph();
    co_return rankCycles(cyclesThrough(*snapshot, userId, settings_.limits), todayDays());
}

drogon::Task<std::vector<MatchView>> MatchingService::toViews(std::vector<Cycle> cycles, std::string viewerId) {
    std::set<std::string> ids;
    for (const auto& cycle : cycles) {
        for (const auto& leg : cycle.legs) ids.insert(leg.giverId);
    }
    const auto owners = co_await accounts_->getOwnerSummaries({ids.begin(), ids.end()});
    std::map<std::string, std::string> names;
    for (const auto& entry : owners) names[entry.first] = entry.second.displayName;

    const auto meetingAreas = co_await accounts_->listMeetingAreas();
    std::map<int, std::string> areas;
    for (const auto& area : meetingAreas) areas[area.id] = area.name;

    std::vector<MatchView> views;
    views.reserve(cycles.size());
    for (const auto& cycle : cycles) views.push_back(explain(cycle, viewerId, names, areas));
    co_return views;
}

drogon::Task<ResultPage<MatchView>> MatchingService::suggestionsFor(std::string userId, int page, int pageSize) {
    auto ranked = co_await rankedFor(userId);
    const auto bounds = pageBounds(ranked.size(), page, pageSize);
    std::vector<Cycle> onPage;
    for (auto i = bounds.first; i < bounds.second; ++i) onPage.push_back(std::move(ranked[i].cycle));

    ResultPage<MatchView> result;
    result.page = page;
    result.pageSize = pageSize;
    result.total = static_cast<std::int64_t>(ranked.size());
    result.items = co_await toViews(std::move(onPage), userId);
    co_return result;
}

drogon::Task<MatchView> MatchingService::matchFor(std::string userId, std::string matchId) {
    if (!isMatchId(matchId)) throw ApiError(ErrorCode::NotFound, kNoLongerAvailable);
    auto ranked = co_await rankedFor(userId);
    // Find first, then await once outside the loop: GCC 11 crashes on a
    // braced argument to co_await inside a loop.
    std::vector<Cycle> found;
    for (auto& scored : ranked) {
        if (scored.cycle.dedupeKey == matchId) {
            found.push_back(std::move(scored.cycle));
            break;
        }
    }
    if (found.empty()) throw ApiError(ErrorCode::NotFound, kNoLongerAvailable);
    auto views = co_await toViews(std::move(found), userId);
    co_return std::move(views.front());
}

drogon::Task<ResultPage<RecommendedListing>> MatchingService::recommendationsFor(std::string userId, int page,
                                                                                  int pageSize) {
    const auto snapshot = co_await graph();
    const auto user = co_await accounts_->getCurrentUser(userId);
    const auto received = co_await history_->booksReceivedBy(userId);

    RecommendationInput input;
    input.readerId = userId;
    input.interests = user.interests;
    input.received = received;
    if (user.meetingArea) {
        input.meetingAreaId = user.meetingArea->id;
        input.meetingAreaName = user.meetingArea->name;
    }
    for (const auto& wish : snapshot->wishes()) {
        if (wish.userId == userId) input.wishes.push_back(wish);
    }

    const auto scored = recommend(input, snapshot->copies());
    const auto bounds = pageBounds(scored.size(), page, pageSize);

    ResultPage<RecommendedListing> result;
    result.page = page;
    result.pageSize = pageSize;
    result.total = static_cast<std::int64_t>(scored.size());
    for (auto i = bounds.first; i < bounds.second; ++i) {
        try {
            auto listing = co_await catalog_->getPublicListing(scored[i].copyId);
            if (listing.copy.status != catalog::status::kAvailable) continue;  // reserved since the snapshot
            result.items.push_back(RecommendedListing{std::move(listing), scored[i].reasons});
        } catch (const ApiError&) {
            // Withdrawn or deleted since the snapshot was taken; leave it out.
        }
    }
    co_return result;
}

drogon::Task<std::vector<Cycle>> MatchingService::findAllCycles() {
    const auto snapshot = co_await graph(true);
    co_return topCyclesForEveryReader(*snapshot, settings_.recordedPerReader, todayDays(), settings_.limits);
}

}  // namespace swapcycle::matching
