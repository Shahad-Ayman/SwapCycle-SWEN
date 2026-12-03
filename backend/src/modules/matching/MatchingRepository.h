#pragma once

// Database access for the matching module. The only code that touches
// match_suggestions and match_suggestion_participants (migration 010).
// Books and wish lists are read through CatalogService and
// WishlistSearchService, never their tables.

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>

#include <string>
#include <vector>

#include "MatchingTypes.h"

namespace swapcycle::matching {

// A reader who has not yet been told about a swap they are part of.
struct MatchNotice {
    std::string userId;
    std::string matchId;  // the dedupe key
    int size = 0;
};

class MatchingRepository {
public:
    virtual ~MatchingRepository() = default;

    // The database clock, as an ISO-8601 timestamp, at the start of a run.
    virtual drogon::Task<std::string> currentTime() = 0;

    // Records the swap (or marks it seen again and re-opens it) with its
    // participants, in one statement. Safe to call repeatedly.
    virtual drogon::Task<void> recordCycle(Cycle cycle) = 0;

    // Closes every open swap not seen since `since`. Returns how many closed.
    virtual drogon::Task<int> closeNotSeenSince(std::string since) = 0;

    // Marks every un-notified participant of an open swap as notified and
    // returns them. Atomic, so two servers never notify the same reader twice.
    virtual drogon::Task<std::vector<MatchNotice>> claimUnnotified() = 0;
};

class PostgresMatchingRepository final : public MatchingRepository {
public:
    explicit PostgresMatchingRepository(drogon::orm::DbClientPtr db);

    drogon::Task<std::string> currentTime() override;
    drogon::Task<void> recordCycle(Cycle cycle) override;
    drogon::Task<int> closeNotSeenSince(std::string since) override;
    drogon::Task<std::vector<MatchNotice>> claimUnnotified() override;

private:
    drogon::orm::DbClientPtr db_;
};

}  // namespace swapcycle::matching
