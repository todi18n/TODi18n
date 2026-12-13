// Reference-line languages (ja, vi): symbol splitting over the reading, the editor's symbol steps, the JSON round trip.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include "game/config_editor.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_translations.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static void Type(ConfigEditor& e, const char* s) {
    for (const char* p = s; *p;) {
        char32_t cp = 0;
        const unsigned char c = static_cast<unsigned char>(*p);
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int i = 1; i < n; ++i) cp = (cp << 6) | (static_cast<unsigned char>(p[i]) & 0x3F);
        e.Text(cp);
        p += n;
    }
}
static size_t Count(const std::string& s) { size_t n = 0; for (const unsigned char c : s) if ((c & 0xC0) != 0x80) ++n; return n; }
static std::string Ends(const std::vector<DictSymbol>& v) { std::string s; for (const auto& x : v) s += std::to_string(x.end) + ","; return s; }


// The symbol picker (arrow keys over the atlas), for players without an IME
static void PickerTest(const std::string& dir, const char* lang, const char* reading) {
    CHECK(TypingLanguageSet(lang, dir));
    DictionaryResetAll();
    const auto list = TypingLanguageSymbolList();
    CHECK(list.size() > 100);
    for (size_t i = 1; i < list.size(); ++i) CHECK(list[i - 1] < list[i]);
    for (const char32_t cp : list) CHECK(TypingLanguageSymbolGlyph(cp) >= 0 && DictionarySymbolAvailable(cp));
    ConfigEditor e;
    e.Key(EditorKey::Enter); e.Key(EditorKey::Enter); e.Key(EditorKey::End); e.Key(EditorKey::Enter);   // pools, pool 1, Add new entry
    CHECK(e.State() == EditorState::Symbols);
    auto v = e.View();
    CHECK(v.grid.cols == ConfigEditor::kGridCols && int(v.grid.cells.size()) == ConfigEditor::kGridCols * ConfigEditor::kGridRows);
    CHECK(v.grid.cells[0] == "OK" && v.grid.cursor == 0 && v.grid.firstRow == 0);
    e.Key(EditorKey::Enter);                                   // OK with nothing picked: refused with a message
    CHECK(e.State() == EditorState::Symbols && !e.View().message.empty());
    e.Key(EditorKey::Left);                                    // stays on OK
    CHECK(e.View().grid.cursor == 0);
    e.Key(EditorKey::Right);                                   // the first symbol
    v = e.View();
    CHECK(v.grid.cursor == 1);
    e.Key(EditorKey::Enter);                                   // picked
    e.Key(EditorKey::Right); e.Key(EditorKey::Enter);          // and the second
    v = e.View();
    CHECK(v.typed.size() > 0 && v.typed.compare(0, 3, v.grid.cells[1]) == 0);   // first picked symbol is cell 1 (every symbol here is 3 bytes of UTF-8)
    e.Key(EditorKey::Backspace);                               // removes the last picked symbol
    CHECK(e.View().typed == v.grid.cells[1]);
    e.Key(EditorKey::Down);                                    // one row down
    CHECK(e.View().grid.cursor == 2 + ConfigEditor::kGridCols);
    e.Key(EditorKey::Up); e.Key(EditorKey::Up);                // back to the first row, then to OK
    CHECK(e.View().grid.cursor == 0);
    e.Key(EditorKey::Right); e.Key(EditorKey::Right); e.Key(EditorKey::Down);
    for (int i = 0; i < 400; ++i) e.Key(EditorKey::Down);      // scrolls to the end and stops there
    v = e.View();
    CHECK(v.grid.firstRow + ConfigEditor::kGridRows == v.grid.totalRows || v.grid.totalRows <= ConfigEditor::kGridRows || v.grid.firstRow + v.grid.cursor / v.grid.cols + 1 == v.grid.totalRows);
    e.Key(EditorKey::Home);                                    // Home = the OK cell, End = the last symbol
    CHECK(e.View().grid.cursor == 0 && e.View().grid.firstRow == 0);
    e.Key(EditorKey::PageDown);                                // three rows down (a grid page)
    v = e.View();
    CHECK(v.grid.firstRow + v.grid.cursor / v.grid.cols == std::min(ConfigEditor::kGridRows, v.grid.totalRows - 1));   // three rows down, or the last row
    e.Key(EditorKey::PageUp);
    CHECK(e.View().grid.cursor == 0);
    e.Key(EditorKey::End);
    v = e.View();
    CHECK(v.grid.firstRow + v.grid.cursor / v.grid.cols + 1 == v.grid.totalRows || v.grid.cursor == int(v.grid.cells.size()) - 1);
    e.Key(EditorKey::PageDown);
    CHECK(e.View().grid.cursor == v.grid.cursor && e.View().grid.firstRow == v.grid.firstRow);   // clamped at the end
    e.Key(EditorKey::Enter);
    CHECK(Count(e.View().typed) == 2);
    e.Key(EditorKey::Backspace); e.Key(EditorKey::Backspace); e.Key(EditorKey::Backspace);
    CHECK(e.View().typed.empty());                             // Backspace on nothing typed does nothing
    e.Key(EditorKey::Home);
    e.Key(EditorKey::Right);
    e.Key(EditorKey::Enter);
    e.Key(EditorKey::Home);
    e.Key(EditorKey::Enter);                                   // OK
    CHECK(e.State() == EditorState::Editing);
    CHECK(e.View().lines.back().find("Symbols: ") == 0);
    Type(e, reading);
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Confirm || e.State() == EditorState::Split);
    e.Key(EditorKey::Escape);                                  // back out of everything
    CHECK(e.State() == EditorState::Entries);
    // sixteen picked symbols is the limit
    e.Key(EditorKey::Enter);
    e.Key(EditorKey::Right);
    for (int i = 0; i < 20; ++i) e.Key(EditorKey::Enter);
    CHECK(Count(e.View().typed) == 16 && e.TextRejected());
    e.ClearRejected();
    // an IME still works next to the picker
    Type(e, "\xE6\x96\x87");
    CHECK(Count(e.View().typed) == 16 || e.TextRejected());
    e.Key(EditorKey::Escape);
}

// Vietnamese: the symbols are the letters, the text is their Telex (the tone key ends the syllable and belongs to no symbol)
static void VietnameseTest(const std::string& dir) {
    CHECK(TypingLanguageSet("vi", dir));
    DictionaryResetAll();
    CHECK(DictionaryHasSymbols() && TypingLanguageTelex());
    std::string typed, problem;
    std::vector<DictSymbol> sy;
    CHECK(DictionaryTelex(U"mặt", typed, sy, problem) && typed == "mawtj" && Ends(sy) == "1,3,4," && sy[1].start == 1);
    CHECK(DictionaryTelex(U"Đường", typed, sy, problem) && typed == "DDuwowngf" && Ends(sy) == "2,4,6,7,8,");
    CHECK(DictionaryTelex(U"ÁO", typed, sy, problem) && typed == "AOS");
    CHECK(DictionaryTelex(U"trà sữa", typed, sy, problem) && typed == "traf suwax" && sy.size() == 6 && sy[3].start == 5 && Ends(sy) == "1,2,3,6,8,9,");
    CHECK(!DictionaryTelex(U"áà", typed, sy, problem));         // two tones in one syllable
    CHECK(!DictionaryTelex(U"ç", typed, sy, problem));
    CHECK(DictionaryComposeSymbol(U'a', 0x0306) == U'ă' && DictionaryComposeSymbol(U'ạ', 0x0306) == U'ặ' && DictionaryComposeSymbol(U'ư', 0x0303) == U'ữ');
    CHECK(DictionaryComposeSymbol(U'b', 0x0301) == 0 && DictionaryComposeSymbol(U'á', 0x0300) == 0);
    bool sure = false;
    auto s = DictionarySplitSymbols(U"mặt", "mawtj", sure);
    CHECK(sure && Ends(s) == "1,3,4,");
    s = DictionarySplitSymbols(U"mặt", "matwj", sure);          // not the Telex of mặt
    CHECK(!sure && s.empty());

    // the shipped words have their letters (the tone keys and spaces are gaps); saying what the pack says is no edit
    std::vector<std::string> problems;
    {
        bool found = false;
        size_t at = 0;
        for (size_t i = 0; i < DictionaryBankSize("Z000L020"); ++i) {
            DictRecord r;
            CHECK(DictionaryEntry("Z000L020", i, r));
            if (r.text == "xe mays") { found = r.symbols.size() == 5 && r.symbols[3].cp == U'á' && r.symbols[2].start == 3 && r.symbols[4].end == 6; at = i; break; }
        }
        CHECK(found);
        DictRecord r;
        CHECK(DictionaryEntry("Z000L020", at, r));
        std::string problem;
        CHECK(DictionaryEditEntry("Z000L020", at, r.text, r.symbols, problem) >= 0 && DictionaryUserTranslations().translations.empty() && !DictionaryEdited("Z000L020"));
    }

    // the editor: letters first (a combining mark joins the letter before it), the Telex is offered, a different one is refused
    ConfigEditor e;
    e.Key(EditorKey::Enter); e.Key(EditorKey::Enter); e.Key(EditorKey::End); e.Key(EditorKey::Enter);   // pools, pool 1, Add new entry
    CHECK(e.State() == EditorState::Symbols);
    Type(e, "tra\xCC\x80 su\xCC\x9B\xCC\x83" "a");             // tra + grave, space, su + horn + tilde, a
    CHECK(!e.TextRejected() && e.View().typed == "trà sữa");
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Editing && e.View().typed == "traf suwax");
    for (int i = 0; i < 10; ++i) e.Key(EditorKey::Backspace);
    Type(e, "trf suwxa");
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Editing && e.View().message.find("is typed traf suwax") != std::string::npos);
    for (int i = 0; i < 9; ++i) e.Key(EditorKey::Backspace);
    Type(e, "traf suwax");
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Confirm);
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::EntryView && TypingLanguageAksharas("traf suwax").size() == 6);

    // the file: the letters with their spans; a decomposed letter is composed; symbols that are not the Telex are refused
    const std::string json = TranslationsToJson(DictionaryUserTranslations());
    CHECK(json.find("\"\xE1\xBB\xAF:6:8\"") != std::string::npos);       // ữ:6:8
    DictionaryResetAll();
    UserTranslations file;
    std::string decomposed = json;
    decomposed.replace(decomposed.find("\xE1\xBB\xAF:6:8"), 3, "u\xCC\x9B\xCC\x83");
    CHECK(TranslationsFromJson(decomposed, file, problems));
    CHECK(DictionaryApplyTranslations(file, false, problems, nullptr));
    CHECK(TypingLanguageAksharas("traf suwax").size() == 6);
    DictionaryResetAll();
    std::string wrong = json;
    wrong.replace(wrong.find("\xE1\xBB\xAF:6:8"), 7, "\xE1\xBB\xAF:6:9");
    wrong.replace(wrong.find("a:8:9"), 5, "a:9:10");
    CHECK(TranslationsFromJson(wrong, file, problems));
    problems.clear();
    CHECK(!DictionaryApplyTranslations(file, false, problems, nullptr));
    DictionaryResetAll();
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    CHECK(TypingLanguageSet("ja", dir));
    const auto tmp = std::filesystem::temp_directory_path() / "symbols-test";
    std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryResetAll();
    CHECK(DictionaryHasSymbols());

    bool sure = false;
    auto s = DictionarySplitSymbols(U"あい", "ai", sure);                 // あい
    CHECK(sure && Ends(s) == "1,2,");
    s = DictionarySplitSymbols(U"きゃく", "kyaku", sure);             // きゃく: ky | a | ku
    CHECK(sure && Ends(s) == "2,3,5,");
    s = DictionarySplitSymbols(U"がっこう", "gakkou", sure);      // がっこう: ga | k | ko | u
    CHECK(sure && Ends(s) == "2,3,5,6,");
    s = DictionarySplitSymbols(U"ラーメン", "raamen", sure);      // ラーメン
    CHECK(sure && Ends(s) == "2,3,5,6,");
    s = DictionarySplitSymbols(U"異常", "ijou", sure);                    // 異常: not a kana, the split is a guess
    CHECK(!sure && s.size() == 2 && s[1].end == 4);

    ConfigEditor e;
    e.Key(EditorKey::Enter);                                  // pools
    e.Key(EditorKey::Enter);                                  // pool 1
    e.Key(EditorKey::End);
    e.Key(EditorKey::Enter);                                  // Add new entry
    CHECK(e.State() == EditorState::Symbols);
    Type(e, "q");                                             // not in the atlas
    CHECK(e.TextRejected());
    e.ClearRejected();
    Type(e, "\xE3\x81\x9F\xE3\x81\xAC\xE3\x81\x8D");          // たぬき
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Editing);
    Type(e, "tanuki");
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Confirm);                  // sure: straight to the confirm screen
    auto v = e.View();
    CHECK(v.lines.size() == 3 && v.lines[2].find("=ta") != std::string::npos);
    e.Key(EditorKey::Enter);                                  // Save
    CHECK(e.State() == EditorState::EntryView && DictionaryEdited("Z000L010"));
    CHECK(TypingLanguageAksharas("tanuki").size() == 3);
    UserTranslations mine = DictionaryUserTranslations();
    bool found = false;
    for (const auto& r : mine.translations) {
        DictSymbol first, last;
        if (r.text == "tanuki" && r.symbols.size() == 3 && DictionaryParseSymbol(r.symbols[0], first) && DictionaryParseSymbol(r.symbols[2], last)) found = first.cp == 0x305F && last.end == 6;
    }
    CHECK(found);
    // the user's file round-trips symbols
    UserTranslations back;
    std::vector<std::string> problems;
    CHECK(TranslationsFromJson(TranslationsToJson(mine), back, problems));
    DictionaryResetAll();
    CHECK(TypingLanguageAksharas("tanuki").empty());
    CHECK(DictionaryApplyTranslations(back, false, problems, nullptr));
    CHECK(TypingLanguageAksharas("tanuki").size() == 3);
    // a symbol outside the atlas is refused on import
    for (auto& r : back.translations) if (r.text == "tanuki") r.symbols.back() = "\xF0\x9F\x98\x80:4:6";
    DictionaryResetAll();
    CHECK(!DictionaryApplyTranslations(back, false, problems, nullptr));
    DictionaryResetAll();
    PickerTest(dir, "ja", "tanuki");
    PickerTest(dir, "zh", "wen");
    PickerTest(dir, "yue", "man");
    PickerTest(dir, "wuu", "ke");
    VietnameseTest(dir);
    std::filesystem::remove_all(tmp);
    std::puts("config_symbols_test ok");
    return 0;
}
