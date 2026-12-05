#pragma once
// Which word banks Configuration Mode shows and how it names them (docs/tod-parity/config-mode/PLAN.md section 2).
// Nine categories; every bank of the active language (all of the built-in English) is in exactly one.
#include <string>
#include <string_view>
#include <vector>

namespace game {

enum class DictCategory { Pools, Special, Story, Genre, Quiz, Survey, Boss, Letters, Symbols };
constexpr int kDictCategoryCount = 9;

struct DictGroup {
    std::string bank;    // Z000L010
    std::string title;   // "Pool 1", "Story 12" ...
    std::string hint;    // first entry as Unicode, for the numbered groups
    bool grows = false;  // entries can be added (pools, special lists)
    // Translation state (typing_dictionary.h): `translated` = shipped by the language pack or edited away from the English text.
    bool translated = true;
    int entries = 0, translatedEntries = 0;
};
// How much of a category is translated in the active language: banks (the primary measure) and entries.
struct DictCategoryProgress { int banks = 0, translatedBanks = 0, entries = 0, translatedEntries = 0; };
DictCategoryProgress DictCategoryProgressOf(DictCategory c);
// The same over all nine categories. 100 % for the built-in English and every pack that ships all banks.
DictCategoryProgress DictOverallProgress();
// Whole percent of `part` in `total` (rounded down, so 100 % means really everything; 100 for an empty total).
int DictPercent(int part, int total);

const char* DictCategoryTitle(DictCategory c);
// The category of a bank by name (unknown names: Special if built-in, else Symbols is NOT assumed: returns false).
bool DictCategoryOf(std::string_view bank, DictCategory& out);
// The active language's banks of a category, in game order (group, level), titled and hinted.
std::vector<DictGroup> DictCategoryGroups(DictCategory c);
// The role of entry `index` (0-based) of a bank, e.g. "Question", "Answer 2", "Line 3"; "" for plain lists.
// `flags` (the record's, or -1 if unknown) is shown for the survey answers, where it is the ending weight.
// A quiz bank's problem the player would hit (the three answers shown must start with different letters), or empty.
std::string DictQuizWarning(std::string_view bank);
std::string DictEntryRole(std::string_view bank, int index, int flags = -1);

}  // namespace game
