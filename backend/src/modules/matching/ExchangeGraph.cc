#include "ExchangeGraph.h"

#include <algorithm>
#include <set>
#include <utility>

namespace swapcycle::matching {

namespace {

int priorityWeight(const std::string& priority) {
    if (priority == "HIGH") return 2;
    if (priority == "MEDIUM") return 1;
    return 0;
}

const std::vector<std::size_t>& lookup(const std::unordered_map<std::string, std::vector<std::size_t>>& index,
                                       const std::string& key) {
    static const std::vector<std::size_t> kEmpty;
    const auto it = index.find(key);
    return it == index.end() ? kEmpty : it->second;
}

std::vector<std::string> sortedUnique(std::set<std::string> values) {
    return {values.begin(), values.end()};
}

}  // namespace

bool satisfies(const WishFacts& wish, const CopyFacts& copy) {
    if (wish.userId == copy.ownerId) return false;
    if (wish.kind == "TITLE") {
        if (wish.titleKey.empty() || wish.titleKey != copy.titleKey) return false;
        if (!wish.authorKey.empty() && wish.authorKey != copy.authorKey) return false;
    } else if (wish.kind == "INTEREST") {
        if (wish.genre.empty() || wish.genre != copy.genre) return false;
    } else {
        return false;
    }
    if (!wish.language.empty() && wish.language != copy.language) return false;
    return copy.conditionRank >= wish.minConditionRank;
}

bool isBetterLeg(const Leg& a, const Leg& b) {
    const bool aTitle = a.wish.kind == "TITLE";
    const bool bTitle = b.wish.kind == "TITLE";
    if (aTitle != bTitle) return aTitle;
    const int aPriority = priorityWeight(a.wish.priority);
    const int bPriority = priorityWeight(b.wish.priority);
    if (aPriority != bPriority) return aPriority > bPriority;
    if (a.copy.conditionRank != b.copy.conditionRank) return a.copy.conditionRank > b.copy.conditionRank;
    if (a.wish.createdAt != b.wish.createdAt) return a.wish.createdAt < b.wish.createdAt;  // ISO-8601 sorts by time
    if (a.copy.copyId != b.copy.copyId) return a.copy.copyId < b.copy.copyId;
    return a.wish.wishId < b.wish.wishId;
}

ExchangeGraph::ExchangeGraph(std::vector<CopyFacts> copies, std::vector<WishFacts> wishes)
    : copies_(std::move(copies)), wishes_(std::move(wishes)) {
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        const auto& copy = copies_[i];
        copiesByOwner_[copy.ownerId].push_back(i);
        copiesByTitle_[copy.titleKey].push_back(i);
        copiesByGenre_[copy.genre].push_back(i);
    }
    for (std::size_t i = 0; i < wishes_.size(); ++i) {
        const auto& wish = wishes_[i];
        wishesByUser_[wish.userId].push_back(i);
        if (wish.kind == "TITLE") titleWishesByTitle_[wish.titleKey].push_back(i);
        if (wish.kind == "INTEREST") interestWishesByGenre_[wish.genre].push_back(i);
    }
}

std::vector<std::string> ExchangeGraph::receiversOf(const std::string& giverId) const {
    std::set<std::string> receivers;
    for (const auto copyIndex : lookup(copiesByOwner_, giverId)) {
        const auto& copy = copies_[copyIndex];
        for (const auto* index : {&titleWishesByTitle_, &interestWishesByGenre_}) {
            const auto& key = index == &titleWishesByTitle_ ? copy.titleKey : copy.genre;
            for (const auto wishIndex : lookup(*index, key)) {
                const auto& wish = wishes_[wishIndex];
                if (!receivers.count(wish.userId) && satisfies(wish, copy)) receivers.insert(wish.userId);
            }
        }
    }
    return sortedUnique(std::move(receivers));
}

std::vector<std::string> ExchangeGraph::giversTo(const std::string& receiverId) const {
    std::set<std::string> givers;
    for (const auto wishIndex : lookup(wishesByUser_, receiverId)) {
        const auto& wish = wishes_[wishIndex];
        const auto& candidates =
            wish.kind == "TITLE" ? lookup(copiesByTitle_, wish.titleKey) : lookup(copiesByGenre_, wish.genre);
        for (const auto copyIndex : candidates) {
            const auto& copy = copies_[copyIndex];
            if (!givers.count(copy.ownerId) && satisfies(wish, copy)) givers.insert(copy.ownerId);
        }
    }
    return sortedUnique(std::move(givers));
}

std::optional<Leg> ExchangeGraph::bestLeg(const std::string& giverId, const std::string& receiverId) const {
    if (giverId == receiverId) return std::nullopt;
    std::optional<Leg> best;
    const auto& giverCopies = lookup(copiesByOwner_, giverId);
    if (giverCopies.empty()) return std::nullopt;
    for (const auto wishIndex : lookup(wishesByUser_, receiverId)) {
        const auto& wish = wishes_[wishIndex];
        for (const auto copyIndex : giverCopies) {
            const auto& copy = copies_[copyIndex];
            if (!satisfies(wish, copy)) continue;
            Leg candidate{giverId, receiverId, copy, wish};
            if (!best || isBetterLeg(candidate, *best)) best = std::move(candidate);
        }
    }
    return best;
}

std::vector<std::string> ExchangeGraph::readers() const {
    std::set<std::string> all;
    for (const auto& entry : copiesByOwner_) all.insert(entry.first);
    for (const auto& entry : wishesByUser_) all.insert(entry.first);
    return sortedUnique(std::move(all));
}

}  // namespace swapcycle::matching
