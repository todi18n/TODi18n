#pragma once
// Options > Language settings: the list of selectable languages and its filter. Pure logic (tests/language_menu_test.cpp).
// Entries: English (UK) first, then every other language alphabetically by its English name; a language that is not English
// is written "English name (own name)", e.g. "German (Deutsch)". The filter takes the start of any word of that label.
#include <string>
#include <string_view>
#include <vector>
#include "game/typing_language.h"

namespace game {

struct LanguageEntry {
    std::string code;     // "" = the built-in English (UK), else the lang file's code
    std::string english;  // "German"
    std::string native;   // "Deutsch"; empty for the English editions
    std::string label;    // what the list shows: "German (Deutsch)"
    std::string folded;   // label without case and Latin accents, for the filter
};

// The English name of a language by code ("pt-BR" -> "Brazilian Portuguese"); `fallback` (the lang file's menu text) when unknown.
std::string LanguageEnglishName(std::string_view code, std::string_view fallback);
std::vector<LanguageEntry> LanguageEntries(const std::vector<TypingLanguageInfo>& installed);
// Lower case, Latin letters with accents reduced to the plain letter ("Türkçe" -> "turkce"); other scripts pass through.
std::string LanguageFold(std::string_view utf8);
// Indices of the entries whose label has a word starting with the filter (a filter of several words must match consecutive words'
// start as typed: "brazilian port"); an empty filter keeps all.
std::vector<int> LanguageFilter(const std::vector<LanguageEntry>& entries, std::string_view filter);

}  // namespace game
