// Edited words in the banks Boss mode reads (session s38): pools (Judgment, Hierophant, Magician, Emperor), the Tower quiz (ZE01*),
// Strength's stories (ZE04*), the Emperor's survey (ZE06*) and the built-in lists. The game reads every one of them through
// TypingWords(), so after DictionaryApply the records of those banks must be the edited ones for each language that owns the bank
// (and the built-in English for a bank the language lacks). Also: same letters under other symbols in a quiz / story / survey bank
// keep their own symbols through the record identity (the pointer the boss fights hand on as TypingPrompt::source), and the
// HOTD2_BOSS_BANKS test hook picks the named banks.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static bool BossBank(const TypingWordBank& b) { return b.group == 0 || b.group == 3 || b.group == 6 || b.group == 8; }
static std::string Cells(const std::string& utf8) { std::string c, p; CHECK(DictionaryTextToCells(utf8, c, p)); return c; }

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    setenv("HOTD2_BOSS_BANKS", "ZE01L128,ZE04L188", 1);   // read once, so before the first use
    CHECK(TypingBossBankOverride(3) && TypingBossBankOverride(3)->name == "ZE01L128");
    CHECK(TypingBossBankOverride(6) && TypingBossBankOverride(6)->name == "ZE04L188");
    CHECK(!TypingBossBankOverride(8) && !TypingBossBankOverride(0));

    for (const char* code : {"", "de", "hi", "zh", "ja", "ar"}) {
        CHECK(TypingLanguageSet(code, dir));
        DictionaryResetAll();
        Dictionary d = DictionaryExport(false);
        // an entry that still is the English text is exported as that English source (s45); the markers are made from the language's letters
        for (auto& [name, recs] : d.banks)
            if (std::find(d.fallback.begin(), d.fallback.end(), name) != d.fallback.end())
                for (auto& r : recs) r.text = DictionaryCellsToText(r.text);
        d.fallback.clear();
        Dictionary part;
        part.language = d.language; part.languageName = d.languageName;
        size_t editedBanks = 0, ownBossBanks = 0;
        for (const auto& [name, recs] : d.banks) {
            const auto* bank = FindTypingWordBank(name);
            if (!bank || !BossBank(*bank) || recs.size() < 2) continue;
            std::vector<DictRecord> made;
            for (size_t i = 0; i < recs.size(); ++i) {
                DictRecord m = recs[i];
                for (size_t k = 1; k < recs.size(); ++k) {   // glue a partner on (same symbol kind), within the importer's 80 cells
                    const DictRecord& b = recs[(i + k) % recs.size()];
                    if (recs[i].symbols.empty() != b.symbols.empty()) continue;
                    if (Cells(recs[i].text).size() + Cells(b.text).size() > kDictionaryMaxTextCells) continue;
                    m.text = recs[i].text + b.text;
                    const int shift = int(Cells(recs[i].text).size());
                    for (auto sy : b.symbols) { sy.start += shift; sy.end += shift; m.symbols.push_back(sy); }
                    break;
                }
                made.push_back(std::move(m));
            }
            part.banks[name] = std::move(made);
            ++editedBanks;
            if (bank->group != 0) ++ownBossBanks;
        }
        CHECK(editedBanks >= 20);
        std::vector<std::string> problems;
        CHECK(DictionaryApply(part, false, problems));
        size_t checked = 0;
        for (const auto& bank : TypingWordBanks()) {
            if (!BossBank(bank)) continue;
            const auto words = TypingWords(bank);                  // what a boss fight reads
            const auto shipped = TypingShippedWords(bank.name);    // what the language ships under this name (else the built-in English)
            CHECK(!words.empty());
            const auto it = part.banks.find(std::string(bank.name));
            if (it == part.banks.end()) {                           // a bank the language lacks: the built-in English answers
                CHECK(words.size() == shipped.size());
                for (size_t i = 0; i < words.size(); ++i) CHECK(words[i].text == shipped[i].text);
                continue;
            }
            CHECK(words.size() == it->second.size());
            bool changed = false;
            for (size_t i = 0; i < words.size(); ++i) {
                CHECK(words[i].text == Cells(it->second[i].text) || DictionaryBankGrows(bank.name));   // growing banks are re-sorted by measure
                changed |= words[i].text != shipped[i].text;
            }
            CHECK(changed);
            ++checked;
        }
        CHECK(checked == editedBanks);
        for (const char* list : {"ABBREVIATIONS", "SHORT", "KEYS"})   // built-in lists the fights read
            if (const auto* b = FindTypingBuiltinBank(list); b && part.banks.count(list)) {
                bool changed = false;
                const auto words = TypingWords(*b), shipped = TypingShippedWords(list);
                for (size_t i = 0; i < words.size() && i < shipped.size(); ++i) changed |= words[i].text != shipped[i].text;
                CHECK(changed || list == std::string("KEYS"));
            }
        CHECK(ownBossBanks > 100);   // since s45 hi / ar (which ship no quiz, story or survey bank) offer the English ones for editing too: nothing is left to fall back to
        DictionaryResetAll();
    }

    // ---- zh: one reading with other hanzi, inside a story, a quiz and a survey bank (fixed banks: repeats allowed)
    CHECK(TypingLanguageSet("zh", dir));
    DictionaryResetAll();
    std::vector<DictSymbol> ditu, liwu;
    {
        DictRecord r;
        for (size_t i = 0; i < DictionaryBankSize("Z000L010"); ++i) {
            CHECK(DictionaryEntry("Z000L010", i, r));
            if (r.text == "ditu") ditu = r.symbols;
            if (r.text == "liwu") liwu = r.symbols;
        }
        CHECK(ditu.size() == 2 && liwu.size() == 2 && ditu[0].cp != liwu[0].cp);
    }
    Dictionary d = DictionaryExport(false);
    for (const char* bank : {"ZE04L101", "ZE01L101", "ZE06L101"}) {
        auto& recs = d.banks.at(bank);
        recs[0].text = "ditu"; recs[0].symbols = ditu;     // story line 1 / the question
        recs[1].text = "ditu"; recs[1].symbols = liwu;     // story line 2 / the first answer
        if (std::string(bank) == "ZE01L101") recs[1].text = recs[1].text, recs[1].symbols = liwu;
    }
    std::vector<std::string> problems;
    if (!DictionaryApply(d, false, problems)) { for (const auto& p : problems) std::fprintf(stderr, "%s\n", p.c_str()); CHECK(false); }
    for (const char* bank : {"ZE04L101", "ZE01L101", "ZE06L101"}) {
        const auto words = TypingWords(*FindTypingWordBank(bank));
        CHECK(words.size() >= 4 && words[0].text == "ditu" && words[1].text == "ditu");
        const std::string copy = "ditu";   // a copy of the text (the question line, the story preview) finds its glyphs through the record
        const auto a = TypingLanguageAksharas(copy, TypingRecordKey(words[0].text)), b = TypingLanguageAksharas(copy, TypingRecordKey(words[1].text));
        CHECK(a.size() == 2 && b.size() == 2 && a[0].glyph != b[0].glyph);
    }
    DictionaryResetAll();
    std::puts("typing_boss_words_test ok");
    return 0;
}
