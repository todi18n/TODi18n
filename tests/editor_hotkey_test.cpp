// Configuration Mode's entry view hot keys (Delete, Reset): every language has a pair of letters that are typeable on its drawn editor
// keyboard (lang/*.lang editor_delete / editor_reset, d / r when absent). Usage: editor_hotkey_test <lang-dir>
#include "game/key_layout.h"
#include "game/typing_language.h"
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace {
int g_failures = 0;
void Require(bool condition, const std::string& message) {
    if (!condition) { std::fprintf(stderr, "FAIL: %s\n", message.c_str()); ++g_failures; }
}
std::string Hex(uint32_t cp) { char b[16]; std::snprintf(b, sizeof b, "U+%04X", cp); return b; }
}  // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    // Languages whose keyboard has no d / r: they must set their own letters (the first letters of their words for Delete and Reset)
    const std::set<std::string> own = {"ru", "ka", "ar", "arz", "apc", "fa", "ur", "pa", "hi", "mr", "bn", "te", "ta", "jv", "ko"};
    // keys that are not character keys: Enter 40, Esc 41, Backspace 42, Tab 43, Space 44, Home 74, PgUp 75, End 77, PgDn 78, arrows 79..82
    const std::set<int> reserved = {40, 41, 42, 43, 44, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82};
    std::vector<std::string> codes = {""};
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (e.path().extension() == ".lang") codes.push_back(e.path().stem().string());
    Require(codes.size() == 34, "34 language entries (33 lang files + English), found " + std::to_string(codes.size()));
    for (const auto& code : codes) {
        const std::string name = code.empty() ? "en" : code;
        Require(game::TypingLanguageSet(code, dir), "load " + name);
        char32_t del = 0, reset = 0;
        game::TypingLanguageEditorKeys(del, reset);
        Require(del > ' ' && reset > ' ', name + ": both keys set");
        Require(game::EditorHotKeyFold(del) != game::EditorHotKeyFold(reset), name + ": the two keys differ");
        if (own.count(code)) Require(del > 0x7F && reset > 0x7F, name + ": a non-Latin keyboard sets its own letters");
        else Require(del == 'd' && reset == 'r', name + ": Latin keyboards keep d and r");
        int delScan = 0, resetScan = 0;
        for (int sc = 4; sc <= 100; ++sc) {
            const uint32_t d = game::EditorHotKeyPress(code, uint16_t(sc), del, reset);
            if (!d) continue;
            Require(!reserved.count(sc), name + ": hot key on a reserved key " + std::to_string(sc));
            if (d == del) { Require(!delScan, name + ": Delete letter on two keys"); delScan = sc; }
            else if (d == reset) { Require(!resetScan, name + ": Reset letter on two keys"); resetScan = sc; }
            else Require(false, name + ": unexpected result");
        }
        Require(delScan && resetScan, name + ": Delete " + Hex(del) + " and Reset " + Hex(reset) + " are typeable (" + std::to_string(delScan) + ", " + std::to_string(resetScan) + ")");
        Require(delScan != resetScan, name + ": the keys sit on different positions");
        // the key help draws the upper-case form; folding it back finds the key again
        Require(game::EditorHotKeyFold(game::EditorHotKeyUpper(del)) == game::EditorHotKeyFold(del), name + ": case round trip");
        // positional languages: the character the key types (EditorKeyCodepoint, either level) is the letter itself
        if (game::EditorTypesByPosition(code)) {
            bool seenDel = false, seenReset = false;
            for (const bool shift : {false, true}) {
                if (game::EditorKeyCodepoint(code, uint16_t(delScan), shift, false) && game::EditorHotKeyFold(game::EditorKeyCodepoint(code, uint16_t(delScan), shift, false)) == game::EditorHotKeyFold(del)) seenDel = true;
                if (game::EditorKeyCodepoint(code, uint16_t(resetScan), shift, false) && game::EditorHotKeyFold(game::EditorKeyCodepoint(code, uint16_t(resetScan), shift, false)) == game::EditorHotKeyFold(reset)) seenReset = true;
            }
            Require(seenDel && seenReset, name + ": EditorKeyCodepoint agrees with the hot key lookup");
        }
        // no collision with another hot key of the editor: none of them is a character key, and neither letter is Space
        Require(del != ' ' && reset != ' ', name + ": no space");
    }
    // the input-method languages are looked up by position too: the Latin D / R (zh yue wuu ja vi) and the jamo of ko
    constexpr uint16_t D = 7, R = 21;
    for (const char* code : {"zh", "yue", "wuu", "ja", "vi"}) {
        Require(game::EditorHotKeyPress(code, D, 'd', 'r') == 'd' && game::EditorHotKeyPress(code, R, 'd', 'r') == 'r', std::string("IME language ") + code);
        Require(game::EditorHotKeyPress(code, D, 'D', 'R') == 'D', std::string("case-less compare ") + code);
    }
    Require(game::EditorHotKeyPress("ko", 23, 0x3145, 0x314A) == 0x3145 && game::EditorHotKeyPress("ko", 6, 0x3145, 0x314A) == 0x314A, "ko: t key = ㅅ, c key = ㅊ");
    Require(game::EditorHotKeyPress("ru", 8, 0x443, 0x441) == 0x443 && game::EditorHotKeyPress("ru", 6, 0x443, 0x441) == 0x441, "ru: у and с");
    Require(game::EditorHotKeyPress("ru", D, 'd', 'r') == 0, "ru: the D key types в, not d");
    // AltGr characters of the Latin layouts (src/game/key_altgr.inc), for English words typed on those keyboards
    using game::KeyAltGrAsciiFor;
    using game::KeyLayout;
    Require(KeyAltGrAsciiFor(KeyLayout::DE, 20, false) == '@' && KeyAltGrAsciiFor(KeyLayout::DE, 36, false) == '{' && KeyAltGrAsciiFor(KeyLayout::DE, 45, false) == '\\', "de: AltGr Q @, 7 {, ß backslash");
    Require(KeyAltGrAsciiFor(KeyLayout::FR, 39, false) == '@' && KeyAltGrAsciiFor(KeyLayout::FR, 32, false) == '#', "fr: AltGr 0 @, 3 #");
    Require(KeyAltGrAsciiFor(KeyLayout::IT, 51, false) == '@' && KeyAltGrAsciiFor(KeyLayout::ES, 31, false) == '@', "it / es: AltGr");
    Require(KeyAltGrAsciiFor(KeyLayout::DE, 4, false) == 0 && KeyAltGrAsciiFor(KeyLayout::US, 20, false) == 0, "no AltGr character: 0");
    if (g_failures) { std::fprintf(stderr, "%d failure(s)\n", g_failures); return 1; }
    std::puts("editor_hotkey_test ok");
    return 0;
}
