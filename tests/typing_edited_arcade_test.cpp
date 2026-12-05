// Edited dictionaries reach the Arcade word picker (session s37; tools/check_edited_arcade.py does the same in the running game).
// Per language: every bank is replaced by marker words (each entry doubled: "wordword", valid in every script; entries of 41+ cells stay),
// then TypingModeController::assignWord is driven the way Arcade drives it - every chapter, every actor flag that selects a list
// (one key, SHORT, abbreviations, index ranges), ordinary pools at all difficulties, genre dictionaries - and every word it hands out
// must be a marker. Words of a bank the language does not ship (it uses the built-in English list) are counted and listed, not failed.
// usage: typing_edited_arcade_test LANGDIR [code ...]   (no codes: en-GB de hi ar zh ja ko)
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_mode.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static int CheckLanguage(const std::string& dir, const std::string& code) {
    CHECK(TypingLanguageSet(code == "en-GB" ? "" : code, dir));
    DictionaryResetAll();
    Dictionary d = DictionaryExport(false);
    std::set<std::string> markers, unedited, fallback;
    std::set<std::string> ownBanks;
    const size_t notShipped = d.fallback.size();   // banks the pack does not ship: the export lists them with their English text (s45)
    for (auto& [name, recs] : d.banks) {
        ownBanks.insert(name);
        if (std::find(d.fallback.begin(), d.fallback.end(), name) != d.fallback.end())
            for (auto& r : recs) r.text = DictionaryCellsToText(r.text);   // the editor would show them as English; markers are made from the cells' letters
        std::set<std::string> folded;   // the importer's repeat rule folds case
        for (auto& r : recs) {
            std::string cells, prob, low;
            for (char c : r.text) low += (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
            if (!DictionaryTextToCells(r.text, cells, prob) || cells.size() * 2 > kDictionaryMaxTextCells || !folded.insert(low).second) { unedited.insert(cells); continue; }
            r.text += r.text;
            std::vector<DictSymbol> extra;
            for (auto s : r.symbols) { s.start += int(cells.size()); s.end += int(cells.size()); extra.push_back(s); }
            r.symbols.insert(r.symbols.end(), extra.begin(), extra.end());
            std::string both;
            CHECK(DictionaryTextToCells(r.text, both, prob));
            markers.insert(both);
        }
    }
    d.fallback.clear();
    std::vector<std::string> problems;
    if (!DictionaryApply(d, false, problems)) { for (auto& p : problems) std::fprintf(stderr, "%s: %s\n", code.c_str(), p.c_str()); CHECK(false); }
    // built-in English texts of banks the language does not ship
    for (const auto& b : TypingWordBanks()) if (!ownBanks.count(std::string(b.name))) for (const auto& w : TypingWords(b)) fallback.insert(std::string(w.text));
    for (const auto& b : TypingBuiltinBanks()) if (!ownBanks.count(std::string(b.name))) for (const auto& w : TypingWords(b)) fallback.insert(std::string(w.text));

    std::map<std::string, int> seen;   // kind -> count
    std::set<std::string> fallbackSeen;
    const uint32_t flagSets[] = {0, 0x10, 0x20, 0x40, 0x80, 0x100, 0x01000000, 0x00800000};
    struct Pick { int group, selector; };
    const Pick picks[] = {{-1, 50}, {-1, 100}, {-1, 400}, {-1, 1000}, {0, -2}, {0, 700}, {7, -2}, {2, -2}, {4, -2}, {5, -2}, {9, -2}, {10, -2}};
    uint32_t serial = 1;
    for (int chapter = 1; chapter <= 6; ++chapter)
        for (const Pick& pick : picks)
            for (uint32_t flags : flagSets)
                for (int seed = 1; seed <= 3; ++seed) {
                    TypingModeController mode(seed * 7919 + chapter);
                    mode.setChapter(chapter);
                    mode.setWordSelection(pick.group, pick.selector);
                    for (int round = 0; round < 6; ++round) {
                        std::vector<TypingTarget> targets;
                        for (int i = 0; i < 3; ++i) { TypingTarget t; t.serial = serial++; t.token = 1; t.flags = flags; t.chapter = chapter; t.projectile = flags == 0x10; targets.push_back(t); }
                        mode.syncTargets(targets);
                        for (const auto& p : mode.prompts()) {
                            if (markers.count(p.text)) ++seen["marker"];
                            else if (fallback.count(p.text)) { ++seen["fallback"]; fallbackSeen.insert(p.text); }
                            else if (unedited.count(p.text)) ++seen["unedited"];
                            else { std::fprintf(stderr, "%s: chapter %d group %d selector %d flags %x: word '%s' is neither an edited word nor a built-in fallback\n", code.c_str(), chapter, pick.group, pick.selector, flags, p.text.c_str()); return 1; }
                        }
                        mode.syncTargets({});
                    }
                }
    CHECK(seen["marker"] > 0);
    CHECK(seen["fallback"] == 0);   // since s45 the English fallback banks are editable too: after editing every bank no English word is left
    std::printf("%-6s markers %d (all %zu banks edited, %zu of them were the English fallback before), fallback words left %d, unedited long entries %d\n", code.c_str(), seen["marker"], ownBanks.size(), notShipped, seen["fallback"], seen["unedited"]);
    DictionaryResetAll();
    return 0;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    std::vector<std::string> codes;
    for (int i = 2; i < argc; ++i) codes.push_back(argv[i]);
    if (codes.empty()) codes = {"en-GB", "de", "hi", "ar", "zh", "ja", "ko"};
    std::filesystem::path tmp = std::filesystem::temp_directory_path() / "edited-arcade-test";
    std::filesystem::remove_all(tmp); std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryInstallHook();
    int bad = 0;
    for (const auto& c : codes) bad += CheckLanguage(dir, c);
    std::filesystem::remove_all(tmp);
    if (bad) { std::fprintf(stderr, "%d language(s) failed\n", bad); return 1; }
    std::puts("typing_edited_arcade_test: ok");
    return 0;
}
