#include "MatchingTypes.h"

#include <array>
#include <cctype>
#include <utility>

namespace swapcycle::matching {

namespace {

Json::Value personJson(const Person& person) {
    Json::Value json;
    json["id"] = person.id;
    json["displayName"] = person.displayName;
    return json;
}

}  // namespace

Json::Value toJson(const MatchBook& book) {
    Json::Value json;
    json["copyId"] = book.copyId;
    json["title"] = book.title;
    json["author"] = book.author;
    json["edition"] = book.edition;
    json["language"] = book.language;
    json["genre"] = book.genre;
    json["condition"] = book.condition;
    if (book.exchangeArea) {
        json["exchangeArea"]["id"] = book.exchangeArea->id;
        json["exchangeArea"]["name"] = book.exchangeArea->name;
    } else {
        json["exchangeArea"] = Json::Value(Json::nullValue);
    }
    return json;
}

Json::Value toJson(const MatchView& match) {
    Json::Value json;
    json["id"] = match.id;
    json["size"] = match.size;
    json["summary"] = match.summary;
    json["youGive"] = toJson(match.youGive);
    json["youReceive"] = toJson(match.youReceive);
    json["legs"] = Json::Value(Json::arrayValue);
    for (const auto& leg : match.legs) {
        Json::Value legJson;
        legJson["giver"] = personJson(leg.giver);
        legJson["receiver"] = personJson(leg.receiver);
        legJson["book"] = toJson(leg.book);
        legJson["reasons"] = Json::Value(Json::arrayValue);
        for (const auto& reason : leg.reasons) {
            Json::Value reasonJson;
            reasonJson["code"] = reason.code;
            reasonJson["text"] = reason.text;
            legJson["reasons"].append(std::move(reasonJson));
        }
        json["legs"].append(std::move(legJson));
    }
    return json;
}

std::string normaliseKey(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool pendingSpace = false;
    for (unsigned char c : text) {
        if (std::isspace(c)) {
            pendingSpace = !out.empty();
            continue;
        }
        if (pendingSpace) out.push_back(' ');
        pendingSpace = false;
        out.push_back(c < 0x80 ? static_cast<char>(std::tolower(c)) : static_cast<char>(c));
    }
    return out;
}

int conditionRank(std::string_view condition) {
    if (condition == "NEW") return 5;
    if (condition == "LIKE_NEW") return 4;
    if (condition == "GOOD") return 3;
    if (condition == "FAIR") return 2;
    if (condition == "POOR") return 1;
    return 0;
}

std::vector<std::string_view> genresForInterest(std::string_view category) {
    if (category == "FICTION") {
        return {"FICTION", "MYSTERY", "SCIENCE_FICTION", "FANTASY", "ROMANCE", "THRILLER", "POETRY"};
    }
    if (category == "NON_FICTION") return {"BIOGRAPHY", "HISTORY", "TRAVEL"};
    if (category == "SCIENCE") return {"SCIENCE"};
    if (category == "TECHNOLOGY") return {"TECHNOLOGY"};
    if (category == "ART_DESIGN") return {"ART_DESIGN"};
    if (category == "SELF_HELP") return {"SELF_HELP"};
    if (category == "BUSINESS") return {"BUSINESS"};
    if (category == "OTHER") return {"OTHER"};
    return {};
}

std::string genreLabel(std::string_view genre) {
    if (genre == "ART_DESIGN") return "Art & design";
    if (genre == "SELF_HELP") return "Self-help";
    if (genre == "NON_FICTION") return "Non-fiction";
    std::string label;
    for (char c : genre) label.push_back(c == '_' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (!label.empty()) label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
    return label;
}

std::string conditionLabel(std::string_view condition) {
    if (condition == "LIKE_NEW") return "Like new";
    return genreLabel(condition);
}

std::string languageName(std::string_view code) {
    // Same list as frontend/src/utils/constants.ts LANGUAGES.
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 15> kNames{{
        {"en", "English"}, {"ar", "Arabic"},   {"zh", "Chinese"},    {"fr", "French"},  {"de", "German"},
        {"hi", "Hindi"},   {"it", "Italian"},  {"ja", "Japanese"},   {"ko", "Korean"},  {"fa", "Persian"},
        {"pt", "Portuguese"}, {"ru", "Russian"}, {"es", "Spanish"}, {"tr", "Turkish"}, {"ur", "Urdu"},
    }};
    for (const auto& [known, name] : kNames) {
        if (known == code) return std::string(name);
    }
    std::string upper(code);
    for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return upper;
}

}  // namespace swapcycle::matching
