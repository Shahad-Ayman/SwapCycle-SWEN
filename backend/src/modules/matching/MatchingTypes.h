#pragma once

// Edge, cycle and match types for the matching module.
//
// Vocabulary: a *leg* is one hand-over inside a swap: the giver hands one of
// their copies to the receiver, because it satisfies one of the receiver's
// wish list entries. A *cycle* is 2 or 3 legs where every reader gives exactly
// one book and receives exactly one.

#include <json/json.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace swapcycle::matching {

// A physical copy as matching sees it (from CatalogService).
struct CopyFacts {
    std::string copyId;
    std::string ownerId;
    std::string title;
    std::string author;
    std::string edition;
    std::string language;
    std::string genre;
    std::string condition;
    int conditionRank = 0;  // NEW = 5 ... POOR = 1
    std::optional<int> areaId;
    std::string createdAt;
    // Lower-cased, whitespace-collapsed title and author, for comparisons.
    std::string titleKey;
    std::string authorKey;
};

// A wish list entry that is still wanted (from WishlistSearchService).
struct WishFacts {
    std::string wishId;
    std::string userId;
    std::string kind;  // "TITLE" or "INTEREST"
    std::string title;
    std::string titleKey;
    std::string authorKey;  // empty = any author
    std::string genre;      // INTEREST only
    std::string language;   // empty = any language
    std::string minCondition;  // empty = any condition
    int minConditionRank = 0;
    std::string priority;  // HIGH, MEDIUM, LOW
    std::string createdAt;
};

struct Leg {
    std::string giverId;
    std::string receiverId;
    CopyFacts copy;
    WishFacts wish;  // the receiver's entry this copy satisfies
};

struct Cycle {
    std::vector<Leg> legs;  // legs[i].receiverId == legs[i + 1].giverId, wrapping around
    std::string dedupeKey;
};

// ---- What the API returns ----------------------------------------------------

namespace reason {
inline constexpr std::string_view kWishlistTitle = "WISHLIST_TITLE";
inline constexpr std::string_view kWishlistInterest = "WISHLIST_INTEREST";
inline constexpr std::string_view kLanguage = "LANGUAGE";
inline constexpr std::string_view kCondition = "CONDITION";
}  // namespace reason

struct Reason {
    std::string code;
    std::string text;
};

struct Person {
    std::string id;
    std::string displayName;
};

struct Area {
    int id = 0;
    std::string name;
};

struct MatchBook {
    std::string copyId;
    std::string title;
    std::string author;
    std::string edition;
    std::string language;
    std::string genre;
    std::string condition;
    std::optional<Area> exchangeArea;
};

struct LegView {
    Person giver;
    Person receiver;
    MatchBook book;
    std::vector<Reason> reasons;
};

// One suggested swap, written from the point of view of one participant.
struct MatchView {
    std::string id;  // the cycle's dedupe key: stable while the same books and readers match
    int size = 0;    // 2 or 3
    std::string summary;
    MatchBook youGive;
    MatchBook youReceive;
    std::vector<LegView> legs;  // starts with the viewer's own hand-over
};

struct Recommendation {
    std::string copyId;
    int score = 0;
    std::vector<std::string> reasons;
};

// A book the reader received in a completed exchange (for recommendations).
struct HistoryBook {
    std::string author;
    std::string genre;
    std::string language;
};

Json::Value toJson(const MatchView& match);
Json::Value toJson(const MatchBook& book);

// Lower-cases ASCII letters, trims, and collapses runs of whitespace to one
// space, so "  The  Hobbit" and "the hobbit" compare equal.
std::string normaliseKey(std::string_view text);

// NEW = 5 ... POOR = 1; 0 for empty or unknown.
int conditionRank(std::string_view condition);

// Interest category (profile) -> the genres it covers.
std::vector<std::string_view> genresForInterest(std::string_view category);

// Display labels, e.g. "SCIENCE_FICTION" -> "Science fiction", "en" -> "English".
std::string genreLabel(std::string_view genre);
std::string conditionLabel(std::string_view condition);
std::string languageName(std::string_view code);

}  // namespace swapcycle::matching
