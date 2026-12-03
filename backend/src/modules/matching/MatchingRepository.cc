#include "MatchingRepository.h"

#include <stdexcept>
#include <utility>

#include "common/Uuid.h"

namespace swapcycle::matching {

namespace {

// Postgres array literal from values that are already known to be UUIDs.
std::string uuidArray(const std::vector<std::string>& ids) {
    std::string out = "{";
    for (const auto& id : ids) {
        if (!common::isValidUuid(id)) throw std::invalid_argument("matching: not a UUID");
        if (out.size() > 1) out += ',';
        out += id;
    }
    return out + "}";
}

}  // namespace

PostgresMatchingRepository::PostgresMatchingRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

drogon::Task<std::string> PostgresMatchingRepository::currentTime() {
    const auto result = co_await db_->execSqlCoro(
        "SELECT to_char(now() AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS.US\"Z\"') AS now");
    co_return result[0]["now"].as<std::string>();
}

drogon::Task<void> PostgresMatchingRepository::recordCycle(Cycle cycle) {
    std::vector<std::string> users;
    std::vector<std::string> copies;
    for (const auto& leg : cycle.legs) {
        users.push_back(leg.giverId);
        copies.push_back(leg.copy.copyId);
    }
    // One statement, so the swap and its participants are written together.
    co_await db_->execSqlCoro(R"SQL(
        WITH suggestion AS (
            INSERT INTO match_suggestions (dedupe_key, cycle_size) VALUES ($1, $2::int)
            ON CONFLICT (dedupe_key) DO UPDATE SET last_found_at = now(), closed_at = NULL
            RETURNING id
        )
        INSERT INTO match_suggestion_participants (suggestion_id, user_id, gives_copy_id)
        SELECT suggestion.id, p.user_id, p.copy_id
        FROM suggestion, unnest($3::uuid[], $4::uuid[]) AS p (user_id, copy_id)
        ON CONFLICT (suggestion_id, user_id) DO NOTHING
    )SQL",
                              cycle.dedupeKey, static_cast<int>(cycle.legs.size()), uuidArray(users),
                              uuidArray(copies));
}

drogon::Task<int> PostgresMatchingRepository::closeNotSeenSince(std::string since) {
    const auto result = co_await db_->execSqlCoro(
        "UPDATE match_suggestions SET closed_at = now() "
        "WHERE closed_at IS NULL AND last_found_at < $1::timestamptz",
        since);
    co_return static_cast<int>(result.affectedRows());
}

drogon::Task<std::vector<MatchNotice>> PostgresMatchingRepository::claimUnnotified() {
    const auto result = co_await db_->execSqlCoro(R"SQL(
        UPDATE match_suggestion_participants p SET notified_at = now()
        FROM match_suggestions s
        WHERE p.suggestion_id = s.id AND s.closed_at IS NULL AND p.notified_at IS NULL
        RETURNING p.user_id::text AS user_id, s.dedupe_key, s.cycle_size::int AS cycle_size
    )SQL");
    std::vector<MatchNotice> notices;
    for (const auto& row : result) {
        notices.push_back(MatchNotice{row["user_id"].as<std::string>(), row["dedupe_key"].as<std::string>(),
                                      row["cycle_size"].as<int>()});
    }
    co_return notices;
}

}  // namespace swapcycle::matching
