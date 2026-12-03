#pragma once

// Book recommendations from reading interests, the wish list and past exchanges.
//
// Unlike matches, a recommendation is one-sided: "you might like this book",
// whether or not its owner wants anything of yours. Every recommendation says
// why it was made. A reader with no exchange history simply gets no
// history-based reasons; nothing counts against them.

#include <optional>
#include <string>
#include <vector>

#include "MatchingTypes.h"

namespace swapcycle::matching {

struct RecommendationInput {
    std::string readerId;
    std::vector<std::string> interests;  // profile categories, e.g. FICTION
    std::vector<WishFacts> wishes;       // the reader's open wish list entries
    std::vector<HistoryBook> received;   // books received in past exchanges
    std::optional<int> meetingAreaId;
    std::optional<std::string> meetingAreaName;
};

// Scores every available copy (except the reader's own) and returns those with
// at least one relevance reason, best first. Ties: newest listing first, then id.
std::vector<Recommendation> recommend(const RecommendationInput& input, const std::vector<CopyFacts>& copies);

}  // namespace swapcycle::matching
