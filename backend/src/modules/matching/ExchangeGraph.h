#pragma once

// Directed graph of acceptable exchanges between readers.
//
// There is an edge giver -> receiver when the giver owns an AVAILABLE copy
// that satisfies one of the receiver's open wish list entries. The graph is
// built once from a snapshot of copies and wishes, is read-only afterwards,
// and is safe to share between threads.

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "MatchingTypes.h"

namespace swapcycle::matching {

// True if `copy` satisfies `wish`, using the same rules for every reader:
//  - not the reader's own copy;
//  - TITLE: same title (and author, if the wish names one);
//    INTEREST: same genre;
//  - same language, if the wish names one;
//  - condition at least the wish's minimum, if it has one.
bool satisfies(const WishFacts& wish, const CopyFacts& copy);

// Which of two candidate legs between the same giver and receiver is the
// better fit. Specific titles beat broad interests, then higher wish priority,
// better condition, the longer-waiting wish, and finally the copy id so the
// choice never depends on input order.
bool isBetterLeg(const Leg& a, const Leg& b);

class ExchangeGraph {
public:
    ExchangeGraph(std::vector<CopyFacts> copies, std::vector<WishFacts> wishes);

    // Readers who want at least one of `giverId`'s copies (sorted, no duplicates).
    std::vector<std::string> receiversOf(const std::string& giverId) const;

    // Readers who own at least one copy that `receiverId` wants (sorted, no duplicates).
    std::vector<std::string> giversTo(const std::string& receiverId) const;

    // The best copy `giverId` could hand to `receiverId`, or nullopt if none fits.
    std::optional<Leg> bestLeg(const std::string& giverId, const std::string& receiverId) const;

    // Every reader who owns a copy or has a wish (sorted).
    std::vector<std::string> readers() const;

    const std::vector<CopyFacts>& copies() const { return copies_; }
    const std::vector<WishFacts>& wishes() const { return wishes_; }

private:
    std::vector<CopyFacts> copies_;
    std::vector<WishFacts> wishes_;

    // Indexes into copies_ / wishes_.
    std::unordered_map<std::string, std::vector<std::size_t>> copiesByOwner_;
    std::unordered_map<std::string, std::vector<std::size_t>> copiesByTitle_;
    std::unordered_map<std::string, std::vector<std::size_t>> copiesByGenre_;
    std::unordered_map<std::string, std::vector<std::size_t>> wishesByUser_;
    std::unordered_map<std::string, std::vector<std::size_t>> titleWishesByTitle_;
    std::unordered_map<std::string, std::vector<std::size_t>> interestWishesByGenre_;
};

}  // namespace swapcycle::matching
