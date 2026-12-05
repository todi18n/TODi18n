// Configuration Mode's editor draws the keyboard of the language being edited and reads the keys by position (key_layout.h
// EditorKeyboardLayout / EditorKeyCodepoint). Usage: editor_keyboard_test [lang-dir]; with a directory every lang/*.lang is checked
// against the table (33 files + the built-in English = the 34 language entries).
#include "game/key_layout.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>

namespace {
int g_failures = 0;
void Require(bool condition, const std::string& message) {
    if (!condition) { std::fprintf(stderr, "FAIL: %s\n", message.c_str()); ++g_failures; }
}
}  // namespace

int main(int argc, char** argv) {
    using game::KeyLayout;
    // language code -> layout drawn in the editor (the tutorial's table; zh yue wuu vi ha jv en have no layout of their own: US art)
    const std::map<std::string, KeyLayout> table = {
        {"", KeyLayout::US}, {"en-GB", KeyLayout::US}, {"en-US", KeyLayout::US}, {"de", KeyLayout::DE}, {"fr", KeyLayout::FR},
        {"it", KeyLayout::IT}, {"es", KeyLayout::ES}, {"es-MX", KeyLayout::LATAM}, {"pt", KeyLayout::PT}, {"pt-BR", KeyLayout::PTBR},
        {"ro", KeyLayout::RO}, {"tr", KeyLayout::TR}, {"ru", KeyLayout::RU}, {"ka", KeyLayout::GE}, {"ar", KeyLayout::AR},
        {"arz", KeyLayout::AR}, {"apc", KeyLayout::AR}, {"fa", KeyLayout::FA}, {"ur", KeyLayout::URDU}, {"pa", KeyLayout::URDU},
        {"hi", KeyLayout::DEVA}, {"mr", KeyLayout::DEVA}, {"bn", KeyLayout::BN}, {"ta", KeyLayout::TAMIL}, {"te", KeyLayout::TE_INSCRIPT},
        {"ko", KeyLayout::KO}, {"ja", KeyLayout::JIS}, {"zh", KeyLayout::US}, {"yue", KeyLayout::US}, {"wuu", KeyLayout::US},
        {"vi", KeyLayout::US}, {"ha", KeyLayout::US}, {"jv", KeyLayout::US}, {"yo", KeyLayout::NG_YORUBA},
    };
    Require(table.size() == 34, "34 language entries in the table");
    for (const auto& [code, layout] : table)
        Require(game::EditorKeyboardLayout(code) == layout, "layout of '" + code + "'");
    if (argc > 1) {
        int files = 0;
        for (const auto& e : std::filesystem::directory_iterator(argv[1])) {
            if (e.path().extension() != ".lang") continue;
            ++files;
            Require(table.count(e.path().stem().string()) != 0, "lang file without a table entry: " + e.path().filename().string());
        }
        Require(files == 33, "33 lang files, found " + std::to_string(files));
    }
    constexpr uint16_t A = 4, B = 5, M = 16, Q = 20, W = 26, Y = 28, Z = 29, K1 = 30, LBRACKET = 47, ISO = 100, SPACE = 44, NUMPAD1 = 89;
    // German QWERTZ: Y and Z swap, ü on the [ key, the ISO key is < / >
    Require(game::EditorKeyCodepoint("de", Y, false, false) == 'z' && game::EditorKeyCodepoint("de", Z, false, false) == 'y', "de Y/Z");
    Require(game::EditorKeyCodepoint("de", Y, true, false) == 'Z', "de Shift-Y");
    Require(game::EditorKeyCodepoint("de", LBRACKET, false, false) == 0xFC && game::EditorKeyCodepoint("de", LBRACKET, true, false) == 0xDC, "de ü Ü");
    Require(game::EditorKeyCodepoint("de", ISO, false, false) == '<' && game::EditorKeyCodepoint("de", ISO, true, false) == '>', "de ISO key");
    Require(game::EditorKeyCodepoint("de", A, false, true) == 0, "de AltGr falls back to the OS text");
    // French AZERTY: A/Q, W/Z swap, M is the comma position's neighbour, digits need Shift
    Require(game::EditorKeyCodepoint("fr", A, false, false) == 'q' && game::EditorKeyCodepoint("fr", Q, false, false) == 'a', "fr A/Q");
    Require(game::EditorKeyCodepoint("fr", W, false, false) == 'z' && game::EditorKeyCodepoint("fr", Z, false, false) == 'w', "fr W/Z");
    Require(game::EditorKeyCodepoint("fr", K1, false, false) == '&' && game::EditorKeyCodepoint("fr", K1, true, false) == '1', "fr digit row");
    Require(game::EditorKeyCodepoint("fr", M, false, false) == ',', "fr M position");
    // dead keys: ^ on the French [ key, acute and grave on the Spanish ones, plain on the US layout
    Require(game::EditorKeyCodepoint("fr", LBRACKET, false, false) == '^' && game::EditorKeyIsDead("fr", '^'), "fr dead ^");
    Require(game::EditorKeyIsDead("es", 0xB4) && game::EditorKeyIsDead("es", '`') && game::EditorKeyIsDead("pt-BR", '~') && game::EditorKeyIsDead("de", 0xB4), "es/pt/de dead keys");
    Require(!game::EditorKeyIsDead("en-GB", '^') && !game::EditorKeyIsDead("en-GB", '~') && !game::EditorKeyIsDead("ru", '^') && !game::EditorKeyIsDead("fr", 'a'), "no dead keys elsewhere");
    // scripts
    Require(game::EditorKeyCodepoint("ru", Q, false, false) == 0x439 && game::EditorKeyCodepoint("ru", Q, true, false) == 0x419, "ru й Й");
    Require(game::EditorKeyCodepoint("ar", Q, false, false) == 0x636, "ar ض");
    Require(game::EditorKeyCodepoint("hi", K1, false, false) != 0 && game::EditorKeyCodepoint("hi", K1, false, false) >= 0x900, "hi digit row types Devanagari");
    // US-position languages type the US characters (also on a foreign OS keyboard)
    Require(game::EditorKeyCodepoint("en-GB", Y, false, false) == 'y' && game::EditorKeyCodepoint("en-GB", K1, true, false) == '!', "en US positions");
    Require(game::EditorKeyCodepoint("en-GB", ISO, false, false) == 0, "no ISO key on the US art: OS text");
    // Hausa: AltGr hook letters
    Require(game::EditorKeyCodepoint("ha", B, false, true) == 0x253 && game::EditorKeyCodepoint("ha", B, true, true) == 0x181, "ha AltGr hook letters");
    // input-method languages keep the OS text
    for (const char* code : {"zh", "yue", "wuu", "ja", "ko", "vi"}) {
        Require(!game::EditorTypesByPosition(code) && game::EditorKeyCodepoint(code, A, false, false) == 0, std::string("IME language ") + code);
    }
    for (const auto& [code, layout] : table) {
        (void)layout;
        Require(game::EditorKeyCodepoint(code, SPACE, false, false) == 0, "Space is OS text in " + code);
        Require(game::EditorKeyCodepoint(code, NUMPAD1, false, false) == 0, "numpad is OS text in " + code);
    }
    // every positional language: the 26 letter positions + the digit row give something except where the layout leaves a key empty
    for (const auto& [code, layout] : table) {
        if (!game::EditorTypesByPosition(code)) continue;
        int typed = 0;
        for (uint16_t sc = 4; sc <= 39; ++sc) if (game::EditorKeyCodepoint(code, sc, false, false)) ++typed;
        Require(typed >= 26, "letter + digit positions of " + code + " type characters (" + std::to_string(typed) + ")");
        (void)layout;
    }
    if (g_failures) { std::fprintf(stderr, "%d failure(s)\n", g_failures); return 1; }
    std::puts("editor_keyboard_test ok");
    return 0;
}
