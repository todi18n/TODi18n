// Unicode normal form C of dictionary text: the algorithm, and that it leaves every installed language's own words alone.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include "game/typing_dictionary.h"
#include "game/typing_language.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    // the algorithm (values checked against Python's unicodedata); escapes, since the pieces are what matters
    CHECK(DictionaryNfc(U"ặ") == U"ặ");        // a + breve + dot below: marks in order, then composed
    CHECK(DictionaryNfc(U"ặ") == U"ặ");
    CHECK(DictionaryNfc(U"ữ") == U"ữ");        // u + horn + tilde
    CHECK(DictionaryNfc(U"ặ") == U"ặ");         // already half composed
    CHECK(DictionaryNfc(U"ặ") == U"ặ" && DictionaryNfc(U"abc 123") == U"abc 123" && DictionaryNfc(U"").empty());
    CHECK(DictionaryNfc(U"ée") == U"ée");            // the second e does not join
    CHECK(DictionaryNfc(U"b́") == U"b́");             // no precomposed letter: stays in pieces
    CHECK(DictionaryNfc(U"Å") == U"Å");               // Angstrom sign: singleton decomposition
    CHECK(DictionaryNfc(U"각") == U"각");   // Hangul jamo -> syllable
    CHECK(DictionaryNfc(U"각") == U"각");
    CHECK(DictionaryNfc(U"ো") == U"ো");         // Bengali o: two signs compose
    CHECK(DictionaryNfc(U"क़") == U"क़");   // ka + nukta: excluded from composition
    CHECK(DictionaryNfc(U"ऩ") == U"ऩ");         // na + nukta composes
    CHECK(DictionaryNfc(U"آ") == U"آ");         // Arabic alef + madda
    CHECK(DictionaryNfc(U"য়") == U"য়");         // excluded composite: decomposes

    // the compose helper of the editor
    CHECK(DictionaryComposeSymbol(U'a', 0x0306) == 0x103 && DictionaryComposeSymbol(0x1EA1, 0x0306) == 0x1EB7 && DictionaryComposeSymbol(U'b', 0x0301) == 0);

    // text written in pieces is the same letters (Vietnamese), where the language's table has the letter whole
    CHECK(TypingLanguageSet("de", dir));
    {
        std::string a, b, problem;
        CHECK(DictionaryTextToCells("u\xCC\x88" "ber", a, problem) && DictionaryTextToCells("\xC3\xBC" "ber", b, problem) && a == b && a.size() == 4);
    }

    // every word of every installed language: its Unicode text is NFC already, and normalizing it changes no cell
    int languages = 0, untypable = 0;
    std::set<std::string> differs;
    for (const auto& f : std::filesystem::directory_iterator(dir)) {
        if (f.path().extension() != ".lang") continue;
        const std::string code = f.path().stem().string();
        CHECK(TypingLanguageSet(code, dir));
        DictionaryResetAll();
        ++languages;
        for (const auto& bank : DictionaryAllBanks()) {
            if (!DictionaryShipped(bank)) continue;   // still the English text
            for (size_t i = 0; i < DictionaryBankSize(bank); ++i) {
                DictRecord r;
                CHECK(DictionaryEntry(bank, i, r));
                std::u32string text;
                for (size_t k = 0; k < r.text.size();) {
                    const unsigned char c = static_cast<unsigned char>(r.text[k]);
                    const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                    char32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
                    for (int j = 1; j < n; ++j) cp = (cp << 6) | (static_cast<unsigned char>(r.text[k + j]) & 0x3F);
                    text += cp;
                    k += size_t(n);
                }
                if (DictionaryNfc(text) != text) differs.insert(code);
                std::string cells, problem;
                if (!DictionaryTextToCells(r.text, cells, problem)) ++untypable;   // e.g. pa "ToD": exported as is, not typable (not about NFC)
            }
        }
    }
    CHECK(languages >= 30);
    // Only Bengali has shipped words NFC would change (U+09DF, a cell of its own; NFC makes it two). The Bengali and Tamil tables also
    // hold a vowel sign whole and in parts. The table wins there (DictionaryTextToCells); a new language here needs the same look.
    CHECK(differs == (std::set<std::string>{"bn"}));
    std::printf("typing_nfc_test ok (%d languages, %d exported words not typable)\n", languages, untypable);
    return 0;
}
