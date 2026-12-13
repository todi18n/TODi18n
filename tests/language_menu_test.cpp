// Options > Language settings: list order, labels and filter (language_menu.h). Usage: language_menu_test LANGDIR
#include <cstdio>
#include <string>
#include "game/language_menu.h"
#include "game/typing_language.h"
#include "game/typing_names.h"
using namespace game;
static int g_failures = 0;
#define EXPECT(c) do { if (!(c)) { ++g_failures; std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::vector<std::string> Labels(const std::vector<LanguageEntry>& e, const std::vector<int>& idx) {
    std::vector<std::string> out;
    out.reserve(idx.size());
    for (int i : idx) out.push_back(e[size_t(i)].label);
    return out;
}
int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    TypingLanguageSet("", dir);   // points the glyph lookups (names.atlas) at LANGDIR
    const auto entries = LanguageEntries(TypingLanguagesInstalled(dir));
    EXPECT(entries.size() > 20);
    EXPECT(entries[0].code.empty() && entries[0].label == "English (UK)");
    for (size_t i = 2; i < entries.size(); ++i) EXPECT(LanguageFold(entries[i - 1].english) <= LanguageFold(entries[i].english));
    bool german = false, turkish = false;
    for (const auto& e : entries) {
        if (e.code == "de") { german = true; EXPECT(e.label == "German (Deutsch)"); }
        if (e.code == "tr") { turkish = true; EXPECT(e.label == "Turkish (T\xC3\xBC" "rk\xC3\xA7" "e)"); }
        if (e.code == "en-US") EXPECT(e.label == "English (US)");
        if (e.code == "pt-BR") EXPECT(e.english == "Brazilian Portuguese");
        EXPECT(!e.english.empty());
        if (!e.code.empty() && e.code.rfind("en", 0) != 0 && e.native.empty()) { ++g_failures; std::fprintf(stderr, "no native name: %s\n", e.code.c_str()); }
        for (char32_t cp : NameCodepoints(e.label)) EXPECT(cp < 0x80 || TypingNameGlyph(cp) >= 0 || (std::fprintf(stderr, "no glyph U+%04X in %s\n", unsigned(cp), e.label.c_str()), false));
    }
    EXPECT(german && turkish);
    EXPECT(LanguageFilter(entries, "").size() == entries.size());
    EXPECT(Labels(entries, LanguageFilter(entries, "deu")) == std::vector<std::string>{"German (Deutsch)"});
    EXPECT(Labels(entries, LanguageFilter(entries, "GERM")) == std::vector<std::string>{"German (Deutsch)"});
    EXPECT(Labels(entries, LanguageFilter(entries, "turkce")).size() == 1);     // accents do not matter
    EXPECT(Labels(entries, LanguageFilter(entries, "t\xC3\xBC" "rk")).size() == 1);
    EXPECT(LanguageFilter(entries, "port").size() == 2);                          // Portuguese, Brazilian Portuguese
    EXPECT(LanguageFilter(entries, "brazilian port").size() == 1);
    EXPECT(LanguageFilter(entries, "ermany").empty());                            // not the start of a word
    EXPECT(LanguageFilter(entries, "english").size() == 2);
    EXPECT(LanguageFilter(entries, "zzz").empty());
    EXPECT(LanguageFold("T\xC3\x9C" "RK\xC3\x87" "E") == "turkce");
    if (g_failures == 0) std::printf("language_menu_test: ok\n");
    return g_failures ? 1 : 0;
}
