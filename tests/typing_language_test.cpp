// Loads every language of lang/ (directory given as argv[1]) and checks the loader, the letter tables and the case folding.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "game/typing_language.h"
#include "game/typing_names.h"

using namespace game;

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    const auto languages = TypingLanguagesInstalled(dir);
    CHECK(!languages.empty());
    for (const auto& info : languages) {
        if (!TypingLanguageSet(info.code, dir)) std::fprintf(stderr, "cannot load %s\n", info.code.c_str());
        CHECK(TypingLanguageSet(info.code, dir));
        CHECK(TypingLanguageActive() && TypingLanguageCode() == info.code);
        const auto main = TypingLanguageBank("Z000L010");
        CHECK(!main.empty());
        for (const auto& word : main) {
            CHECK(!word.text.empty());
            for (const char c : word.text) {
                CHECK(c >= 32 && c <= 126);
                // Every cell character in a word is a letter of the language or plain text; a letter's cell maps back to its code point.
                if (const auto* letter = TypingLanguageLetter(c)) CHECK(TypingLanguageCell(letter->codepoint) == c);
            }
        }
        for (char cell = 33; cell < 127; ++cell) {
            if (const auto* letter = TypingLanguageLetter(cell)) {
                CHECK(letter->cell == cell);
                CHECK(TypingLanguageReserved(cell));
                // Folding is idempotent and lands on a lower-case key.
                const char folded = TypingLanguageFold(cell);
                CHECK(TypingLanguageFold(folded) == folded);
            }
        }
        if (const auto* atlas = TypingLanguageAtlas()) {
            // A glyph language: every letter has an atlas glyph and every word's aksharas point into the atlas and the word.
            CHECK(atlas->width > 0 && atlas->alpha.size() == size_t(atlas->width) * size_t(atlas->height) && !atlas->rects.empty());
            for (char cell = 33; cell < 127; ++cell)
                if (TypingLanguageLetter(cell) && !atlas->referenceOnly) CHECK(TypingLanguageCellGlyph(cell) >= 0 && size_t(TypingLanguageCellGlyph(cell)) < atlas->rects.size());
            size_t shaped = 0;
            for (const auto& word : main) {
                const auto glyphs = TypingLanguageAksharas(word.text);
                shaped += !glyphs.empty() || !TypingLanguageForms(word.text).empty();
                int previous = -1;
                for (const auto& g : glyphs) {
                    CHECK(g.glyph >= 0 && size_t(g.glyph) < atlas->rects.size());
                    CHECK(g.start > previous && size_t(g.start) < word.text.size());
                    previous = g.start;
                }
            }
            CHECK(shaped == 0 || shaped == main.size());  // plain glyph languages (Russian, Georgian) have no shaped lists
            // A joining letter is stored as its lower-case cell when it joins the next one: the same key as the upper-case cell.
            for (char cell = 'A'; cell <= 'Z'; ++cell)
                if (TypingLanguageLetter(cell)) CHECK(TypingLanguageFold(cell) == TypingLanguageFold(char(cell + 32)));
            if (!atlas->referenceOnly) CHECK(!TypingLanguageBank("SHORT").empty() && !TypingLanguageBank("KEYS").empty());
        }
        std::printf("%-6s %-10s main bank %zu words\n", info.code.c_str(), info.menu.c_str(), main.size());
    }
    CHECK(TypingLanguageSet("", dir) && !TypingLanguageActive());
    CHECK(TypingLanguageBank("Z000L010").empty());
    CHECK(!TypingLanguageSet("../x", dir));
    // The two English editions: same layout, different spelling (US data is the installed game, UK the rip).
    {
        auto has = [&](const char* code, const char* word) {
            CHECK(TypingLanguageSet(code, dir));
            for (const auto& r : TypingLanguageBank("Z000L010")) if (r.text == word) return true;
            return false;
        };
        CHECK(has("en-US", "Cozy") && !has("en-US", "Cosy"));
        CHECK(has("en-GB", "Cosy") && !has("en-GB", "Cozy"));
        CHECK(!TypingLanguageBank("KEYS").empty() && !TypingLanguageBank("ZE04L101").empty());
        CHECK(TypingLanguageSet("", dir));
    }
    // Dead keys: ^ + a = a-circumflex, ~ + n = n-tilde.
    CHECK(TypingComposeDeadKey(0x5E, 'a') == 0xE2 && TypingComposeDeadKey(0x7E, 'n') == 0xF1 && TypingIsDeadAccent(0xA8));
    // Record names: UTF-8 cells, glyphs for the characters of every language from the name atlas.
    {
        const auto* names = TypingNameAtlas();
        CHECK(names && names->fontSize > 0 && names->boxHeight > 0);
        for (const char32_t c : {U'я', U'Ä', U'ñ', U'ệ', U'क', U'ب', U'ა', U'한', U'山', U'あ'}) {
            if (TypingNameGlyph(c) < 0) std::fprintf(stderr, "no name glyph for U+%04X\n", unsigned(c));
            CHECK(TypingNameGlyph(c) >= 0 && size_t(TypingNameGlyph(c)) < names->rects.size());
        }
        CHECK(TypingNameGlyph(U'a') < 0 && TypingNameGlyph(0x10FFFF) < 0);   // ASCII is the name boxes' own font
        std::string name;
        int added = 0, erased = 0;
        const auto add = [&] { ++added; };
        const auto erase = [&] { ++erased; };
        NameEdit(name, "Мир\r\x1b", 5, add, erase);
        CHECK(name == "Мир" && NameLength(name) == 3 && added == 3);
        NameEdit(name, "\b\bñ漢山", 5, add, erase);
        CHECK(name == "Мñ漢山" && NameLength(name) == 4 && erased == 2);
        NameEdit(name, "xyz", 5, add, erase);
        CHECK(NameLength(name) == 5 && name == "Мñ漢山x");   // the sixth cell is refused
        NameEdit(name, "\xC3\b\b\b\b\b\b", 5, add, erase);   // invalid UTF-8 is skipped, backspace removes whole characters
        CHECK(name.empty());
        CHECK(NameValid("山田太郎ー", 5) && !NameValid("山田太郎ーa", 5) && !NameValid("a\x01", 5) && !NameValid("\xC3", 5));
    }
    std::puts("typing_language_test passed");
    return 0;
}
