// LANG.map of the reference-line languages: every glyph the bank's @ spans use has a code point, and glyph <-> code point round-trips.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include "game/typing_language.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    for (const char* code : {"ja", "zh", "yue", "wuu"}) {
        CHECK(TypingLanguageSet(code, dir));
        std::ifstream f(dir + "/" + code + ".bank");
        CHECK(f);
        std::string line;
        int spans = 0;
        while (std::getline(f, line)) {
            if (line.rfind("@ ", 0) != 0) continue;
            std::istringstream in(line.substr(2));
            std::string item;
            while (in >> item) {
                const int glyph = std::atoi(item.c_str());  // "glyph:start:end"
                const char32_t cp = TypingLanguageGlyphSymbol(glyph);
                CHECK(cp != 0);
                CHECK(TypingLanguageSymbolGlyph(cp) == glyph);
                ++spans;
            }
        }
        CHECK(spans > 100);
        CHECK(TypingLanguageSymbolGlyph(U'\x1F600') == -1);
        CHECK(TypingLanguageGlyphSymbol(-5) == 0);
    }
    CHECK(TypingLanguageSet("ja", dir));
    CHECK(TypingLanguageSymbolGlyph(U'あ') >= 0 && TypingLanguageSymbolGlyph(U'ア') >= 0 && TypingLanguageSymbolGlyph(U'ー') >= 0);
    CHECK(TypingLanguageSet("de", dir));
    CHECK(TypingLanguageSymbolGlyph(U'あ') == -1);
    std::puts("typing_symbol_test ok");
}
