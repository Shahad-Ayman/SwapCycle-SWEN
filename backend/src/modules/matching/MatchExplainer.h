#pragma once

// Builds the explanation shown with each match.
//
// Every hand-over gets the reasons it was chosen, in plain language: the wish
// list entry it satisfies (a specific title or a genre interest), the language
// asked for, and the minimum condition. Text is written for the viewer
// ("you", "your") and only uses display names and exchange area names, never
// e-mail addresses or other private details.

#include <map>
#include <string>
#include <vector>

#include "MatchingTypes.h"

namespace swapcycle::matching {

std::vector<Reason> explainLeg(const Leg& leg, const std::string& viewerId,
                               const std::map<std::string, std::string>& displayNames);

std::string summarise(const Cycle& cycle, const std::string& viewerId,
                      const std::map<std::string, std::string>& displayNames);

// The full view for one participant. The legs are rotated so the viewer's own
// hand-over comes first. `viewerId` must be in the cycle.
MatchView explain(const Cycle& cycle, const std::string& viewerId,
                  const std::map<std::string, std::string>& displayNames, const std::map<int, std::string>& areaNames);

}  // namespace swapcycle::matching
