#pragma once

// Small builders for matching tests.

#include <string>

#include "modules/matching/MatchingTypes.h"

namespace swapcycle::matching::testdata {

inline CopyFacts copy(const std::string& id, const std::string& owner, const std::string& title,
                      const std::string& genre, const std::string& condition = "GOOD",
                      const std::string& language = "en", std::optional<int> area = 1,
                      const std::string& author = "Some Author") {
    CopyFacts facts;
    facts.copyId = id;
    facts.ownerId = owner;
    facts.title = title;
    facts.author = author;
    facts.language = language;
    facts.genre = genre;
    facts.condition = condition;
    facts.conditionRank = conditionRank(condition);
    facts.areaId = area;
    facts.createdAt = "2026-11-20T10:00:00Z";
    facts.titleKey = normaliseKey(title);
    facts.authorKey = normaliseKey(author);
    return facts;
}

inline WishFacts titleWish(const std::string& id, const std::string& user, const std::string& title,
                           const std::string& priority = "MEDIUM", const std::string& language = "",
                           const std::string& minCondition = "", const std::string& author = "") {
    WishFacts wish;
    wish.wishId = id;
    wish.userId = user;
    wish.kind = "TITLE";
    wish.title = title;
    wish.titleKey = normaliseKey(title);
    wish.authorKey = normaliseKey(author);
    wish.language = language;
    wish.minCondition = minCondition;
    wish.minConditionRank = conditionRank(minCondition);
    wish.priority = priority;
    wish.createdAt = "2026-11-25T10:00:00Z";
    return wish;
}

inline WishFacts interestWish(const std::string& id, const std::string& user, const std::string& genre,
                              const std::string& priority = "MEDIUM", const std::string& language = "",
                              const std::string& minCondition = "") {
    WishFacts wish;
    wish.wishId = id;
    wish.userId = user;
    wish.kind = "INTEREST";
    wish.genre = genre;
    wish.language = language;
    wish.minCondition = minCondition;
    wish.minConditionRank = conditionRank(minCondition);
    wish.priority = priority;
    wish.createdAt = "2026-11-25T10:00:00Z";
    return wish;
}

}  // namespace swapcycle::matching::testdata
