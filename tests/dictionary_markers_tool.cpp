// Helper of tools/check_edited_drill.py (not a ctest). Works on a language of lang/ without the game:
//   dictionary_markers export  LANGDIR CODE OUT.json                 full export, exactly what Configuration Mode's Export writes
//   dictionary_markers markers LANGDIR CODE OUT.json CELLS.txt       a partial import file replacing every Z000* pool word with
//                                                                    "word i + word i+1" of the same bank (valid in every script);
//                                                                    CELLS.txt = the cell strings (as the game shows them) of those words
//   dictionary_markers allmarkers LANGDIR CODE OUT.json MAP.tsv     (session s37, tools/check_edited_arcade.py) the same for EVERY bank of the
//                                                                    language (pools, KEYS/SHORT..., quizzes, story, genre, surveys, names):
//                                                                    entry i becomes "entry i + entry k" (shortest partner that fits 80 cells); an entry
//                                                                    that cannot be made longer stays as it is. MAP.tsv: bank TAB cells TAB marker|shipped
//   dictionary_markers twins LANGDIR CODE OUT.json MAP.tsv         (reference-line languages) the Z000 pools with two records of the SAME letters and
//                                                                    different symbols: every entry of a (cells, symbols) group gets the letters of the group's first entry and keeps its own symbols
//   dictionary_markers bossmarkers LANGDIR CODE OUT.json CELLS.txt STOCK.txt BANKS.txt
//                                                                    the same for every bank a boss fight reads (pools Z000*, quiz ZE01*, story ZE04*,
//                                                                    survey ZE06*, the built-in lists), validated like an import (DictionaryApply).
//                                                                    CELLS = marker cell strings, STOCK = the cell strings of those banks' shipped words
//                                                                    that are not markers, BANKS = per line "bank" of the language that the file replaces
//                                                                    (and "own GROUP bank" for the first own bank of the group 3/6/8 banks, for HOTD2_BOSS_BANKS)
//   dictionary_markers english LANGDIR CODE OUT.tsv                key, bank and English source of every entry not translated yet
//   dictionary_markers fallbacks LANGDIR CODE OUT.txt              (s45) the banks the language pack does not ship, one per line
// CODE "en" is the built-in English (UK). Exit status 1 and a message on any problem.
// The files are sparse todi18n-translations files (docs/DICTIONARY-KEYS.md): a record per entry the mode changes or lists (a whole bank when it is
// translated), the user's own words as local keys. `export` is what the Export button writes for an unedited language (no records); `full` has a record for every entry of every bank (what a full translation leaves).
//   dictionary_markers full    LANGDIR CODE OUT.json                 a record for every entry of every bank
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include "dictionary_support.h"
#include "game/typing_catalogue.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

using namespace game;

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: see source\n"); return 2; }
    const std::string mode = argv[1], dir = argv[2], code = std::string(argv[3]) == "en" ? "" : argv[3], out = argv[4];
    if (!TypingLanguageSet(code, dir)) { std::fprintf(stderr, "cannot load language %s\n", argv[3]); return 1; }
    DictionaryResetAll();
    // two words joined: in Telex a tone key ends a syllable, so a space keeps them apart (it belongs to no symbol); elsewhere they follow each other
    const std::string sep = TypingLanguageTelex() ? " " : "";
    // the markers are built from the language's own letters (what the cells show), also for the banks the pack does not ship
    TestBanks d = ExportAll();
    // Writes the user's records (made in memory by ApplyBanks) as a file, after the importer's own validation.
    const auto write = [&](const TestBanks& part, std::string& why) {
        std::vector<std::string> problems;
        const bool ok = ApplyBanks(part, problems, true);
        for (const auto& p : problems) std::fprintf(stderr, "%s\n", p.c_str());
        if (!ok || !DictionaryExportFile(out, why)) return false;
        DictionaryResetAll();
        return true;
    };
    if (mode == "export") {   // exactly what Configuration Mode's Export writes for an unedited language: no records
        std::string why;
        if (!DictionaryExportFile(out, why)) { std::fprintf(stderr, "export failed %s\n", why.c_str()); return 1; }
        return 0;
    }
    if (mode == "full") {
        std::string why;
        if (!write(d, why)) { std::fprintf(stderr, "export failed %s\n", why.c_str()); return 1; }
        return 0;
    }
    if (mode == "english") {   // key TAB bank TAB English source of every entry that is not translated yet (for a translator)
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        for (const auto& [name, recs] : d.banks) {
            int cat = -1, group = -1;   // where the editor lists the bank: category and group index in its menus
            for (int c = 0; c < kDictCategoryCount && cat < 0; ++c) {
                const auto groups = DictCategoryGroups(DictCategory(c));
                for (size_t g = 0; g < groups.size(); ++g) if (groups[g].bank == name) { cat = c; group = int(g); break; }
            }
            for (size_t i = 0; i < recs.size(); ++i)
                if (DictionaryEntryUntranslated(name, i))
                    list << DictionaryEntryKey(name, i) << '\t' << name << '\t' << DictionaryEntryEnglish(name, i) << '\t' << cat << '\t' << group << '\t' << i << '\t' << int(DictionaryBankGrows(name)) << '\n';
        }
        return 0;
    }
    if (mode == "untypable") {   // untypable LANGDIR CODE OUT.tsv TEXTS.tsv: the keys of TEXTS whose text the language cannot type
        std::ifstream in(argv[5]);
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        std::string line;
        while (std::getline(in, line)) {
            const auto t = line.find('\t');
            std::string cells, why;
            if (!DictionaryTextToCells(line.substr(t + 1), cells, why)) list << line.substr(0, t) << '\t' << why << '\n';
        }
        return 0;
    }
    if (mode == "order") {   // order LANGDIR CODE OUT.txt PREFIX BANK: the entries of BANK, key and text, as the game lists them with the user's file of PREFIX
        DictionarySetUserPrefix(argv[5]);
        DictionaryResetAll();
        DictionaryLoadUser(code);
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        for (size_t i = 0; i < DictionaryBankSize(argv[6]); ++i) { DictRecord r; DictionaryEntry(argv[6], i, r); list << i << '\t' << DictionaryEntryKey(argv[6], i) << '\t' << r.text << '\t' << DictionaryEntryUntranslated(argv[6], i) << '\n'; }
        return 0;
    }
    if (mode == "schedule") {   // schedule LANGDIR CODE OUT.tsv TEXTS.tsv ROWS.tsv: the list position of each growing-bank edit when it is made
        // TEXTS = key TAB text; ROWS = key TAB bank, in the order the entries are edited. The edits are made here too, so the order shifts as in the game.
        std::map<std::string, std::string> text;
        { std::ifstream in(argv[5]); std::string line; while (std::getline(in, line)) { const auto t = line.find('\t'); if (t != std::string::npos) text[line.substr(0, t)] = line.substr(t + 1); } }
        std::ifstream rows(argv[6]);
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        std::string line;
        while (std::getline(rows, line)) {
            const auto t = line.find('\t');
            const std::string key = line.substr(0, t), bank = line.substr(t + 1);
            size_t at = DictionaryBankSize(bank);
            for (size_t i = 0; i < DictionaryBankSize(bank); ++i) if (DictionaryEntryKey(bank, i) == key) { at = i; break; }
            if (at == DictionaryBankSize(bank) || !text.count(key)) { std::fprintf(stderr, "no entry %s\n", key.c_str()); return 1; }
            std::string why;
            if (DictionaryEditEntry(bank, at, text[key], why) < 0) { std::fprintf(stderr, "%s refused: %s\n", key.c_str(), why.c_str()); continue; }   // stays English, not scheduled
            list << key << '\t' << at << '\n';
        }
        return 0;
    }
    if (mode == "fallbacks") {   // the banks the language pack does not ship (the English fallback until edited), one per line
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        for (const auto& [name, recs] : d.banks) if (DictionaryFallback(name)) list << name << '\n';
        return 0;
    }
    if (mode == "twins" && TypingLanguageTelex()) { std::fprintf(stderr, "twins: Telex symbols are fixed by the letters, no same-letters-other-symbols case\n"); return 1; }
    if (mode == "allmarkers" || mode == "twins") {
        TestBanks part;
        std::ofstream map(argv[5], std::ios::binary | std::ios::trunc);
        for (const auto& [name, recs] : d.banks) {
            if (mode == "twins" && name.compare(0, 4, "Z000") != 0) continue;
            std::vector<DictRecord> made;
            std::set<std::string> seen;
            std::vector<std::string> cellOf(recs.size());
            std::map<std::pair<size_t, size_t>, size_t> groupFirst;
            for (size_t i = 0; i < recs.size(); ++i) { std::string prob; if (!DictionaryTextToCells(recs[i].text, cellOf[i], prob)) cellOf[i].clear(); }
            for (size_t i = 0; i < recs.size(); ++i) {
                const DictRecord& a = recs[i];
                DictRecord m = a;
                bool done = false;
                if (mode == "twins") {
                    // every entry of a (cell count, symbol count) group gets the letters of the group's first entry and keeps its own symbols,
                    // so a group is many records of the same letters under different symbols (only entries with other hanzi / kana than the first)
                    if (!a.symbols.empty() && !cellOf[i].empty()) {
                        const auto key = std::make_pair(cellOf[i].size(), a.symbols.size());
                        const auto first = groupFirst.emplace(key, i).first->second;
                        if (first != i && recs[first].symbols[0].cp != a.symbols[0].cp) { m = recs[first]; m.symbols = a.symbols; }
                    }
                    done = !a.symbols.empty();
                } else if (!cellOf[i].empty()) {
                    // the partner: the shortest other entry of the bank that fits and has symbols like ours (or none for both)
                    size_t best = recs.size();
                    for (size_t k = 0; k < recs.size(); ++k) {
                        if (k == i || cellOf[k].empty() || a.symbols.empty() != recs[k].symbols.empty()) continue;
                        if (cellOf[i].size() + sep.size() + cellOf[k].size() > kDictionaryMaxTextCells) continue;
                        if (seen.count(a.text + sep + recs[k].text)) continue;
                        if (best == recs.size() || cellOf[k].size() < cellOf[best].size()) best = k;
                    }
                    if (best != recs.size()) {
                        m.text = a.text + sep + recs[best].text;
                        for (auto sy : recs[best].symbols) { sy.start += int(cellOf[i].size() + sep.size()); sy.end += int(cellOf[i].size() + sep.size()); m.symbols.push_back(sy); }
                        std::string mc, prob;
                        if (DictionaryTextToCells(m.text, mc, prob)) done = true;
                        else m = a;
                    }
                }
                if (done) seen.insert(m.text);
                std::string mc, prob;
                DictionaryTextToCells(m.text, mc, prob);
                map << name << '\t' << mc << '\t' << (done ? "marker" : "shipped") << '\n';
                made.push_back(std::move(m));
            }
            part.banks[name] = std::move(made);
        }
        std::string why;
        if (!write(part, why)) { std::fprintf(stderr, "%s: %s\n", mode.c_str(), why.c_str()); return 1; }
        return 0;
    }
    const bool boss = mode == "bossmarkers";
    if ((mode != "markers" && !boss) || argc < 6 || (boss && argc < 8)) return 2;
    const auto wanted = [&](const std::string& name) {
        if (!boss) return name.compare(0, 4, "Z000") == 0;
        return name.compare(0, 4, "Z000") == 0 || name.compare(0, 4, "ZE01") == 0 || name.compare(0, 4, "ZE04") == 0 ||
               name.compare(0, 4, "ZE06") == 0 || FindTypingBuiltinBank(name) != nullptr;
    };
    std::set<std::string> stock;
    std::string bankLines;
    TestBanks part;
    std::set<std::string> cells;
    for (const auto& [name, recs] : d.banks) {
        if (!wanted(name) || recs.size() < 2) continue;
        std::vector<DictRecord> made;
        std::set<std::string> seen;
        for (size_t i = 0; i < recs.size(); ++i) {
            const size_t before = made.size();
            for (size_t k = 1; k < recs.size(); ++k) {            // the first partner that gives a text not used yet
                const DictRecord& a = recs[i];
                const DictRecord& b = recs[(i + k) % recs.size()];
                if (a.symbols.empty() != b.symbols.empty()) continue;
                std::string ca, cb, prob;
                if (!DictionaryTextToCells(a.text, ca, prob) || !DictionaryTextToCells(b.text, cb, prob)) continue;
                if (ca.size() + sep.size() + cb.size() > kDictionaryMaxTextCells) continue;                 // the importer's limit is 80 characters per entry
                DictRecord m;
                m.text = a.text + sep + b.text;
                if (!seen.insert(m.text).second && DictionaryBankGrows(name)) continue;   // only growing banks refuse a repeat
                m.symbols = a.symbols;
                for (auto sy : b.symbols) { sy.start += int(ca.size() + sep.size()); sy.end += int(ca.size() + sep.size()); m.symbols.push_back(sy); }
                std::string mc;
                if (!DictionaryTextToCells(m.text, mc, prob)) { std::fprintf(stderr, "%s: marker %s not valid: %s\n", name.c_str(), m.text.c_str(), prob.c_str()); return 1; }
                cells.insert(mc);
                made.push_back(std::move(m));
                break;
            }
            if (made.size() == before) made.push_back(recs[i]);   // no partner fits in 80 cells (long story lines): the entry stays, and is stock
        }
        for (const auto& r : recs) { std::string c, prob; if (DictionaryTextToCells(r.text, c, prob)) stock.insert(c); }
        bankLines += name + "\n";
        if (made.size() != recs.size()) { std::fprintf(stderr, "%s: only %zu of %zu markers\n", name.c_str(), made.size(), recs.size()); return 1; }
        part.banks[name] = std::move(made);
    }
    if (part.banks.empty()) { std::fprintf(stderr, "no Z000 bank\n"); return 1; }
    {   // the file must be importable as it is (ApplyBanks validates it like an import)
        std::string why;
        if (!write(part, why)) { std::fprintf(stderr, "%s: %s\n", mode.c_str(), why.c_str()); return 1; }
    }
    std::ofstream c(argv[5], std::ios::binary | std::ios::trunc);
    for (const auto& s : cells) c << s << '\n';
    if (boss) {
        std::ofstream st(argv[6], std::ios::binary | std::ios::trunc);
        for (const auto& s : stock) if (!cells.count(s)) st << s << '\n';
        std::ofstream b(argv[7], std::ios::binary | std::ios::trunc);
        b << bankLines;
        for (int g : {3, 6, 8})   // the first own bank of each boss group, for HOTD2_BOSS_BANKS
            for (const auto& [name, recs] : part.banks) {
                const auto* bk = FindTypingWordBank(name);
                if (bk && bk->group == g) { b << "own " << g << " " << name << "\n"; break; }
            }
    }
    return 0;
}
