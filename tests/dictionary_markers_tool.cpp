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
//   dictionary_markers fallbacks LANGDIR CODE OUT.txt              (s45) the banks the language pack does not ship, one per line
// CODE "en" is the built-in English (UK). Exit status 1 and a message on any problem.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

using namespace game;

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: see source\n"); return 2; }
    const std::string mode = argv[1], dir = argv[2], code = std::string(argv[3]) == "en" ? "" : argv[3], out = argv[4];
    if (!TypingLanguageSet(code, dir)) { std::fprintf(stderr, "cannot load language %s\n", argv[3]); return 1; }
    DictionaryResetAll();
    Dictionary d = DictionaryExport(false);
    // an untranslated entry is exported as its English source; the markers are built from the language's own letters (what the cells show)
    if (mode != "export") for (auto& [name, recs] : d.banks) {
        const bool fallback = std::find(d.fallback.begin(), d.fallback.end(), name) != d.fallback.end();
        for (auto& r : recs) if (fallback || r.english == 1) { r.text = DictionaryCellsToText(r.text); r.english = -1; }
    }
    if (mode == "export") {
        std::ofstream(out, std::ios::binary | std::ios::trunc) << DictionaryToJson(d);
        return 0;
    }
    if (mode == "fallbacks") {   // the banks the language pack does not ship (the English fallback until edited), one per line
        std::ofstream list(out, std::ios::binary | std::ios::trunc);
        for (const auto& name : d.fallback) list << name << '\n';
        return 0;
    }
    if (mode == "allmarkers" || mode == "twins") {
        Dictionary part;
        part.language = d.language; part.languageName = d.languageName;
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
                        if (cellOf[i].size() + cellOf[k].size() > kDictionaryMaxTextCells) continue;
                        if (seen.count(a.text + recs[k].text)) continue;
                        if (best == recs.size() || cellOf[k].size() < cellOf[best].size()) best = k;
                    }
                    if (best != recs.size()) {
                        m.text = a.text + recs[best].text;
                        for (auto sy : recs[best].symbols) { sy.start += int(cellOf[i].size()); sy.end += int(cellOf[i].size()); m.symbols.push_back(sy); }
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
        std::ofstream(out, std::ios::binary | std::ios::trunc) << DictionaryToJson(part);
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
    Dictionary part;
    part.language = d.language; part.languageName = d.languageName;
    std::set<std::string> cells;
    for (const auto& [name, recs] : d.banks) {
        if (!wanted(name) || recs.size() < 2) continue;
        std::vector<DictRecord> made;
        std::set<std::string> seen;
        for (size_t i = 0; i < recs.size(); ++i) {
            for (size_t k = 1; k < recs.size(); ++k) {            // the first partner that gives a text not used yet
                const DictRecord& a = recs[i];
                const DictRecord& b = recs[(i + k) % recs.size()];
                if (a.symbols.empty() != b.symbols.empty()) continue;
                std::string ca, cb, prob;
                if (!DictionaryTextToCells(a.text, ca, prob) || !DictionaryTextToCells(b.text, cb, prob)) continue;
                if (ca.size() + cb.size() > kDictionaryMaxTextCells) continue;                 // the importer's limit is 80 characters per entry
                DictRecord m;
                m.text = a.text + b.text;
                if (!seen.insert(m.text).second && DictionaryBankGrows(name)) continue;   // only growing banks refuse a repeat
                m.symbols = a.symbols;
                for (auto sy : b.symbols) { sy.start += int(ca.size()); sy.end += int(ca.size()); m.symbols.push_back(sy); }
                std::string mc;
                if (!DictionaryTextToCells(m.text, mc, prob)) { std::fprintf(stderr, "%s: marker %s not valid: %s\n", name.c_str(), m.text.c_str(), prob.c_str()); return 1; }
                cells.insert(mc);
                made.push_back(std::move(m));
                break;
            }
        }
        for (const auto& r : recs) { std::string c, prob; if (DictionaryTextToCells(r.text, c, prob)) stock.insert(c); }
        bankLines += name + "\n";
        if (made.size() != recs.size()) { std::fprintf(stderr, "%s: only %zu of %zu markers\n", name.c_str(), made.size(), recs.size()); return 1; }
        part.banks[name] = std::move(made);
    }
    if (part.banks.empty()) { std::fprintf(stderr, "no Z000 bank\n"); return 1; }
    if (boss) {   // the file must be importable as it is
        std::vector<std::string> problems;
        if (!DictionaryApply(part, false, problems)) {
            for (const auto& p : problems) std::fprintf(stderr, "%s\n", p.c_str());
            return 1;
        }
        DictionaryResetAll();
    }
    std::ofstream(out, std::ios::binary | std::ios::trunc) << DictionaryToJson(part);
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
