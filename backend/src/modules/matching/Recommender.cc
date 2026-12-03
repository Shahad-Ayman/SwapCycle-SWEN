#include "Recommender.h"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

#include "ExchangeGraph.h"

namespace swapcycle::matching {

namespace {

// Relevance points. A copy is only recommended if it earns at least one of these.
constexpr int kWishedTitle = 50;
constexpr int kWishedGenre = 25;
constexpr int kInterestGenre = 15;
constexpr int kReceivedAuthor = 12;
constexpr int kReceivedGenre = 6;
// Tie-breaker points: they reorder relevant books but never make a book relevant.
constexpr int kKnownLanguage = 4;
constexpr int kNearby = 3;

struct Profile {
    std::set<std::string> interestGenres;
    std::map<std::string, std::string> interestByGenre;  // genre -> category label
    std::set<std::string> receivedAuthors;
    std::set<std::string> receivedGenres;
    std::set<std::string> languages;
};

Profile profileOf(const RecommendationInput& input) {
    Profile profile;
    for (const auto& category : input.interests) {
        for (auto genre : genresForInterest(category)) {
            profile.interestGenres.insert(std::string(genre));
            profile.interestByGenre.emplace(std::string(genre), genreLabel(category));
        }
    }
    for (const auto& book : input.received) {
        if (!book.author.empty()) profile.receivedAuthors.insert(normaliseKey(book.author));
        if (!book.genre.empty()) profile.receivedGenres.insert(book.genre);
        if (!book.language.empty()) profile.languages.insert(book.language);
    }
    for (const auto& wish : input.wishes) {
        if (!wish.language.empty()) profile.languages.insert(wish.language);
    }
    return profile;
}

}  // namespace

std::vector<Recommendation> recommend(const RecommendationInput& input, const std::vector<CopyFacts>& copies) {
    const auto profile = profileOf(input);
    std::vector<Recommendation> results;
    std::unordered_map<std::string, std::string> createdAt;

    for (const auto& copy : copies) {
        if (copy.ownerId == input.readerId) continue;
        Recommendation rec{copy.copyId, 0, {}};

        const WishFacts* titleWish = nullptr;
        const WishFacts* genreWish = nullptr;
        for (const auto& wish : input.wishes) {
            if (!satisfies(wish, copy)) continue;
            if (wish.kind == "TITLE" && !titleWish) titleWish = &wish;
            if (wish.kind == "INTEREST" && !genreWish) genreWish = &wish;
        }
        if (titleWish) {
            rec.score += kWishedTitle;
            rec.reasons.push_back("It is on your wish list.");
        } else if (genreWish) {
            rec.score += kWishedGenre;
            rec.reasons.push_back("You are looking for " + genreLabel(copy.genre) + " books.");
        }
        if (profile.interestGenres.count(copy.genre)) {
            rec.score += kInterestGenre;
            rec.reasons.push_back("Matches your interest in " + profile.interestByGenre.at(copy.genre) + ".");
        }
        if (profile.receivedAuthors.count(copy.authorKey)) {
            rec.score += kReceivedAuthor;
            rec.reasons.push_back("You swapped for a book by " + copy.author + " before.");
        } else if (profile.receivedGenres.count(copy.genre)) {
            rec.score += kReceivedGenre;
            rec.reasons.push_back("Like " + genreLabel(copy.genre) + " books you swapped for before.");
        }
        if (rec.score == 0) continue;  // nothing relevant: language and area alone are not enough

        if (profile.languages.count(copy.language)) rec.score += kKnownLanguage;
        if (input.meetingAreaId && copy.areaId == input.meetingAreaId) {
            rec.score += kNearby;
            rec.reasons.push_back("Available in your area" +
                                  (input.meetingAreaName ? " (" + *input.meetingAreaName + ")" : std::string()) + ".");
        }
        createdAt[copy.copyId] = copy.createdAt;
        results.push_back(std::move(rec));
    }

    std::sort(results.begin(), results.end(), [&](const Recommendation& a, const Recommendation& b) {
        if (a.score != b.score) return a.score > b.score;
        const auto& aCreated = createdAt[a.copyId];
        const auto& bCreated = createdAt[b.copyId];
        if (aCreated != bCreated) return aCreated > bCreated;
        return a.copyId < b.copyId;
    });
    return results;
}

}  // namespace swapcycle::matching
