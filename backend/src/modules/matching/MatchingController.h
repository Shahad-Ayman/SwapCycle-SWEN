#pragma once

// HTTP endpoints for match suggestions and recommendations:
// /api/matches, /api/matches/{matchId}, /api/recommendations.
// All require a session; a reader only ever sees swaps they are part of.

#include <drogon/HttpController.h>

#include <memory>
#include <string>

#include "MatchingService.h"

namespace swapcycle::matching {

class MatchingController final : public drogon::HttpController<MatchingController, false> {
public:
    explicit MatchingController(std::shared_ptr<MatchingService> service);

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(MatchingController::list, "/api/matches", drogon::Get, "AuthFilter");
    ADD_METHOD_VIA_REGEX(MatchingController::get, "/api/matches/([0-9a-f]{64})", drogon::Get, "AuthFilter");
    ADD_METHOD_TO(MatchingController::recommendations, "/api/recommendations", drogon::Get, "AuthFilter");
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string matchId);
    drogon::Task<drogon::HttpResponsePtr> recommendations(drogon::HttpRequestPtr req);

private:
    std::shared_ptr<MatchingService> service_;
};

}  // namespace swapcycle::matching
