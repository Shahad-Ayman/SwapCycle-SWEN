#include "MatchingController.h"

#include <utility>

#include "common/ApiError.h"
#include "common/JsonUtils.h"
#include "middleware/AuthFilter.h"

namespace swapcycle::matching {

namespace {

using common::ApiError;
using common::ErrorCode;
using drogon::HttpRequestPtr;
using drogon::HttpResponsePtr;

// Set by AuthFilter after it verifies the session cookie.
std::string currentUserId(const HttpRequestPtr& req) {
    const auto& attributes = req->attributes();
    if (!attributes->find(kAuthUserIdKey)) throw ApiError(ErrorCode::Unauthorized, "Please log in.");
    return attributes->get<std::string>(kAuthUserIdKey);
}

template <typename T, typename ToJson>
Json::Value pageJson(const ResultPage<T>& page, ToJson&& toJsonFn) {
    Json::Value items(Json::arrayValue);
    for (const auto& item : page.items) items.append(toJsonFn(item));
    return common::pageJson(std::move(items), common::Pagination{page.page, page.pageSize}, page.total);
}

Json::Value recommendationJson(const RecommendedListing& item) {
    Json::Value json;
    json["listing"] = catalog::toJson(item.listing);
    json["reasons"] = Json::Value(Json::arrayValue);
    for (const auto& reason : item.reasons) json["reasons"].append(reason);
    return json;
}

}  // namespace

MatchingController::MatchingController(std::shared_ptr<MatchingService> service) : service_(std::move(service)) {}

drogon::Task<HttpResponsePtr> MatchingController::list(HttpRequestPtr req) {
    try {
        const auto userId = currentUserId(req);
        const auto paging = common::parsePagination(req);
        const auto page = co_await service_->suggestionsFor(userId, paging.page, paging.pageSize);
        co_return common::dataResponse(pageJson(page, [](const MatchView& match) { return toJson(match); }));
    } catch (const std::exception& error) {
        co_return common::errorResponse(error);
    }
}

drogon::Task<HttpResponsePtr> MatchingController::get(HttpRequestPtr req, std::string matchId) {
    try {
        const auto userId = currentUserId(req);
        const auto match = co_await service_->matchFor(userId, std::move(matchId));
        co_return common::dataResponse(toJson(match));
    } catch (const std::exception& error) {
        co_return common::errorResponse(error);
    }
}

drogon::Task<HttpResponsePtr> MatchingController::recommendations(HttpRequestPtr req) {
    try {
        const auto userId = currentUserId(req);
        const auto paging = common::parsePagination(req);
        const auto page = co_await service_->recommendationsFor(userId, paging.page, paging.pageSize);
        co_return common::dataResponse(pageJson(page, recommendationJson));
    } catch (const std::exception& error) {
        co_return common::errorResponse(error);
    }
}

}  // namespace swapcycle::matching
