#include "game/typing_catalogue.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

namespace game {
namespace {
// Original bank group -> category.
bool CategoryOfGroup(int group, DictCategory& out) {
    switch (group) {
    case 0: out = DictCategory::Pools; return true;
    case 1: out = DictCategory::Boss; return true;
    case 2: case 4: case 5: out = DictCategory::Letters; return true;
    case 3: out = DictCategory::Quiz; return true;
    case 6: out = DictCategory::Story; return true;
    case 7: out = DictCategory::Genre; return true;
    case 8: out = DictCategory::Survey; return true;
    case 9: case 10: out = DictCategory::Symbols; return true;
    default: return false;
    }
}

std::string FirstEntry(std::string_view bank) {
    const auto words = TypingLanguageBank(bank);
    const auto use = words.empty() ? TypingShippedWords(bank) : words;
    if (use.empty()) return {};
    if (const std::string english = DictionaryEntryEnglish(bank, 0); !english.empty()) return english;   // the English source, readable
    return DictionaryCellsToText(use[0].text);
}
}  // namespace

const char* DictCategoryTitle(DictCategory c) {
    static const char* const kTitles[kDictCategoryCount] = {"Word pools", "Special lists", "Story banks", "Genre dictionaries", "Quizzes",
                                                            "Surveys", "Boss names", "Letter lists", "Symbol sequences"};
    return kTitles[int(c)];
}

bool DictCategoryOf(std::string_view bank, DictCategory& out) {
    if (FindTypingBuiltinBank(bank)) { out = DictCategory::Special; return true; }
    const auto* b = FindTypingWordBank(bank);
    return b && CategoryOfGroup(b->group, out);
}

std::vector<DictGroup> DictCategoryGroups(DictCategory c) {
    // every bank of the game for every language (what the pack does not ship is the English text until edited)
    std::set<std::string> names;
    for (auto& n : DictionaryAllBanks()) names.insert(std::move(n));
    struct Item { int group, level; std::string bank; };
    std::vector<Item> items;
    for (const auto& name : names) {
        DictCategory of;
        if (!DictCategoryOf(name, of) || of != c) continue;
        if (const auto* b = FindTypingWordBank(name)) items.push_back({b->group, b->level, name});
        else items.push_back({-1, 0, name});   // built-in lists keep their table order below
    }
    if (c == DictCategory::Special) {
        std::vector<DictGroup> out;
        for (const auto& b : TypingBuiltinBanks())
            if (names.count(std::string(b.name))) out.push_back({std::string(b.name), std::string(b.name), "", true});
        return out;
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.group != b.group ? a.group < b.group : a.level < b.level; });
    static const char* const kPrefix[kDictCategoryCount] = {"Pool", "", "Story", "Genre", "Quiz", "Survey", "Boss names", "Letters", "Symbols"};
    std::vector<DictGroup> out;
    int number = 0;
    for (const auto& item : items) {
        ++number;
        DictGroup g;
        g.bank = item.bank;
        g.grows = DictionaryBankGrows(item.bank);
        const DictProgress progress = DictionaryBankProgress(item.bank);
        g.translated = progress.translated;
        g.entries = progress.entries;
        g.translatedEntries = progress.translatedEntries;
        g.title = std::string(kPrefix[int(c)]) + " " + std::to_string(c == DictCategory::Pools ? std::max(1, item.level) : number);
        if (c != DictCategory::Pools) g.hint = FirstEntry(item.bank);
        out.push_back(std::move(g));
    }
    return out;
}

int DictPercent(int part, int total) { return total <= 0 ? 100 : int(int64_t(part) * 100 / total); }

DictCategoryProgress DictCategoryProgressOf(DictCategory c) {
    DictCategoryProgress out;
    for (const auto& name : DictionaryAllBanks()) {
        DictCategory of;
        if (!DictCategoryOf(name, of) || of != c) continue;
        const DictProgress p = DictionaryBankProgress(name);
        ++out.banks;
        out.translatedBanks += p.translated ? 1 : 0;
        out.entries += p.entries;
        out.translatedEntries += p.translatedEntries;
    }
    return out;
}

DictCategoryProgress DictOverallProgress() {
    DictCategoryProgress out;
    for (int c = 0; c < kDictCategoryCount; ++c) {
        const auto p = DictCategoryProgressOf(DictCategory(c));
        out.banks += p.banks; out.translatedBanks += p.translatedBanks;
        out.entries += p.entries; out.translatedEntries += p.translatedEntries;
    }
    return out;
}

std::string DictEntryRole(std::string_view bank, int index, int flags) {
    const auto* b = FindTypingWordBank(bank);
    if (!b) return {};
    switch (b->group) {
    case 3:  // Hydra quiz: records 1..8 are the correct answers, 9.. the wrong ones (BeginTypingQuiz).
        if (index == 0) return "Question";
        return index <= 8 ? "Correct answer " + std::to_string(index) : "Wrong answer " + std::to_string(index - 8);
    case 8:  // Emperor's survey: the flags of the picked answers add up and choose the ending (see PLAN.md, flags).
        if (index == 0) return "Question";
        return "Answer " + std::to_string(index) + (flags >= 0 ? " (ending weight " + std::to_string(flags) + ")" : "");
    case 6: case 7: return "Line " + std::to_string(index + 1);
    default: return {};
    }
}

std::string DictQuizWarning(std::string_view bank) {
    const auto* b = FindTypingWordBank(bank);
    if (!b || b->group != 3) return {};
    std::vector<std::string> answers;
    for (size_t i = 1, n = DictionaryBankSize(bank); i < n; ++i) {
        DictRecord r;
        if (DictionaryEntry(bank, i, r)) answers.push_back(r.text);
    }
    return DictionaryQuizProblem(answers);
}
}  // namespace game
