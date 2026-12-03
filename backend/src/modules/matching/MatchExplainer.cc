#include "MatchExplainer.h"

#include <algorithm>
#include <cctype>

namespace swapcycle::matching {

namespace {

constexpr const char* kUnknownReader = "Another reader";

std::string nameOf(const std::string& userId, const std::string& viewerId,
                   const std::map<std::string, std::string>& names) {
    if (userId == viewerId) return "you";
    const auto it = names.find(userId);
    return it == names.end() || it->second.empty() ? kUnknownReader : it->second;
}

std::string possessive(const std::string& userId, const std::string& viewerId,
                       const std::map<std::string, std::string>& names) {
    if (userId == viewerId) return "your";
    return nameOf(userId, viewerId, names) + "'s";
}

std::string capitalised(std::string text) {
    if (!text.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}

std::string lowerFirst(std::string text) {
    if (!text.empty()) text[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[0])));
    return text;
}

MatchBook bookOf(const CopyFacts& copy, const std::map<int, std::string>& areaNames) {
    MatchBook book{copy.copyId, copy.title, copy.author, copy.edition, copy.language, copy.genre, copy.condition,
                   std::nullopt};
    if (copy.areaId) {
        const auto it = areaNames.find(*copy.areaId);
        if (it != areaNames.end()) book.exchangeArea = Area{*copy.areaId, it->second};
    }
    return book;
}

}  // namespace

std::vector<Reason> explainLeg(const Leg& leg, const std::string& viewerId,
                               const std::map<std::string, std::string>& names) {
    std::vector<Reason> reasons;
    const auto& wish = leg.wish;
    const auto receiver = nameOf(leg.receiverId, viewerId, names);
    const auto receivers = possessive(leg.receiverId, viewerId, names);
    const bool receiverIsViewer = leg.receiverId == viewerId;

    if (wish.kind == "TITLE") {
        reasons.push_back({std::string(reason::kWishlistTitle),
                           "\xE2\x80\x9C" + leg.copy.title + "\xE2\x80\x9D is on " + receivers + " wish list."});
    } else {
        reasons.push_back({std::string(reason::kWishlistInterest),
                           capitalised(receiver) + (receiverIsViewer ? " are" : " is") + " looking for " +
                               lowerFirst(genreLabel(wish.genre)) + " books."});
    }
    if (!wish.language.empty()) {
        reasons.push_back({std::string(reason::kLanguage), "It is in " + languageName(leg.copy.language) +
                                                               ", the language " + receiver + " asked for."});
    }
    if (!wish.minCondition.empty()) {
        reasons.push_back({std::string(reason::kCondition),
                           "Its condition (" + conditionLabel(leg.copy.condition) + ") meets " + receivers +
                               " minimum of " + conditionLabel(wish.minCondition) + "."});
    }
    return reasons;
}

std::string summarise(const Cycle& cycle, const std::string& viewerId,
                      const std::map<std::string, std::string>& names) {
    // Name the others in the order the books travel from the viewer.
    const auto start = std::find_if(cycle.legs.begin(), cycle.legs.end(),
                                    [&](const Leg& leg) { return leg.giverId == viewerId; });
    const std::size_t offset = start == cycle.legs.end() ? 0 : static_cast<std::size_t>(start - cycle.legs.begin());
    std::vector<std::string> others;
    for (std::size_t i = 0; i < cycle.legs.size(); ++i) {
        const auto& leg = cycle.legs[(offset + i) % cycle.legs.size()];
        if (leg.giverId != viewerId) others.push_back(nameOf(leg.giverId, viewerId, names));
    }
    if (cycle.legs.size() == 2 && others.size() == 1) {
        return "A direct swap: you and " + others[0] + " each have a book the other wants.";
    }
    if (cycle.legs.size() == 3 && others.size() == 2) {
        return "A three-way swap: no direct swap works between you, " + others[0] + " and " + others[1] +
               ", but if each of you gives one book, everyone receives a book they asked for.";
    }
    return "A swap where everyone gives one book and receives one they asked for.";
}

MatchView explain(const Cycle& cycle, const std::string& viewerId, const std::map<std::string, std::string>& names,
                  const std::map<int, std::string>& areaNames) {
    MatchView view;
    view.id = cycle.dedupeKey;
    view.size = static_cast<int>(cycle.legs.size());
    view.summary = summarise(cycle, viewerId, names);

    auto start = std::find_if(cycle.legs.begin(), cycle.legs.end(),
                              [&](const Leg& leg) { return leg.giverId == viewerId; });
    const std::size_t offset = start == cycle.legs.end() ? 0 : static_cast<std::size_t>(start - cycle.legs.begin());

    for (std::size_t i = 0; i < cycle.legs.size(); ++i) {
        const auto& leg = cycle.legs[(offset + i) % cycle.legs.size()];
        LegView legView;
        legView.giver = Person{leg.giverId, capitalised(nameOf(leg.giverId, viewerId, names))};
        legView.receiver = Person{leg.receiverId, capitalised(nameOf(leg.receiverId, viewerId, names))};
        legView.book = bookOf(leg.copy, areaNames);
        legView.reasons = explainLeg(leg, viewerId, names);
        if (leg.giverId == viewerId) view.youGive = legView.book;
        if (leg.receiverId == viewerId) view.youReceive = legView.book;
        view.legs.push_back(std::move(legView));
    }
    return view;
}

}  // namespace swapcycle::matching
