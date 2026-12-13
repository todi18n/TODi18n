// ConfigEditor: navigation through the levels, an edit with confirm / cancel, adding, refused characters.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <string>
#include "game/config_editor.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static void TypeUtf8(ConfigEditor& e, const std::string& s) {
    for (size_t at = 0; at < s.size();) {
        const auto b = static_cast<unsigned char>(s[at]);
        const size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        char32_t cp = n == 1 ? b : b & (0xFF >> (n + 1));
        for (size_t k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[at + k]) & 0x3F);
        e.Text(cp);
        at += n;
    }
}
static std::string SymbolsOfRecord(const DictRecord& r) {
    std::string out;
    for (const auto& sy : r.symbols) {
        const char32_t cp = sy.cp;
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
        else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    }
    return out;
}
static int CategoryIndex(const EditorView& v, const std::string& title) {
    for (size_t i = 0; i < v.items.size(); ++i) if (v.items[i] == title) return int(i);
    return -1;
}

static void Type(ConfigEditor& e, const char* s) { for (; *s; ++s) e.Text(static_cast<unsigned char>(*s)); }

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    CHECK(TypingLanguageSet("", dir));
    const auto tmp = std::filesystem::temp_directory_path() / "editor-test";
    std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryResetAll();

    ConfigEditor e;
    auto v = e.View();
    CHECK(v.state == EditorState::Categories && v.items.size() == 9 && v.items[0] == "Word pools" && v.title == "Dictionary Configuration");
    e.Key(EditorKey::Enter);                                    // -> pools
    v = e.View();
    CHECK(v.state == EditorState::Groups && v.items.size() == 20 && v.items[0] == "Pool 1");
    e.Key(EditorKey::Enter);                                    // -> entries of pool 1
    v = e.View();
    CHECK(v.state == EditorState::Entries && v.items.size() == 396 && v.items.back() == "Add new entry");
    e.Key(EditorKey::Enter);                                    // entry 1
    v = e.View();
    CHECK(v.state == EditorState::EntryView && v.lines.size() == 1 && v.lines[0] == "I");
    // edit it
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Editing);
    e.Key(EditorKey::Enter);                                    // empty: refused
    CHECK(e.State() == EditorState::Editing && !e.View().message.empty());
    Type(e, "Hi\xC3\xA9");                                      // the e-acute is not available in English: refused
    CHECK(e.TextRejected() && e.View().typed == "Hi");
    e.ClearRejected();
    e.Key(EditorKey::Backspace);
    CHECK(e.View().typed == "H");
    Type(e, "i");
    e.Key(EditorKey::Enter);
    v = e.View();
    CHECK(e.State() == EditorState::Confirm && v.lines[0] == "Old: I" && v.lines[1] == "New: Hi" && v.buttons.size() == 2 && v.button == 0);
    e.Key(EditorKey::Down); e.Key(EditorKey::Enter);            // Cancel
    CHECK(e.State() == EditorState::EntryView && !DictionaryEdited("Z000L010"));
    e.Key(EditorKey::Enter); Type(e, "Hi"); e.Key(EditorKey::Enter);
    e.Key(EditorKey::Enter);                                    // Save
    CHECK(e.State() == EditorState::EntryView && e.View().message == "Saved" && DictionaryEdited("Z000L010"));
    CHECK(std::filesystem::exists(DictionaryUserFile("")));
    // add an entry
    e.Key(EditorKey::Escape);                                   // -> entries
    e.Key(EditorKey::End);
    CHECK(e.View().items[size_t(e.View().list.cursor)] == "Add new entry");
    e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Editing);
    Type(e, "zebra"); e.Key(EditorKey::Enter); e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::EntryView && DictionaryBankSize("Z000L010") == 396 && e.View().lines[0] == "zebra");
    // delete the added entry (default button is Cancel), then reset the group
    Type(e, "d");
    CHECK(e.State() == EditorState::Confirm && e.View().buttons[0] == "Delete" && e.View().button == 1);
    e.Key(EditorKey::Enter);                                    // Cancel
    CHECK(e.State() == EditorState::EntryView && DictionaryBankSize("Z000L010") == 396);
    Type(e, "d"); e.Key(EditorKey::Up); e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Entries && e.View().message == "Entry deleted" && DictionaryBankSize("Z000L010") == 395);
    // Home / End / Page Up / Page Down on the entry list (395 words + "Add new entry")
    {
        e.Key(EditorKey::Home);
        auto l = e.View().list;
        CHECK(l.cursor == 0 && l.offset == 0 && l.visible >= 3);
        const int page = l.visible;
        e.Key(EditorKey::PageDown);
        l = e.View().list;
        CHECK(l.cursor == page && l.cursor >= l.offset && l.cursor < l.offset + page);   // one page down, still visible
        e.Key(EditorKey::PageUp); e.Key(EditorKey::PageUp);
        CHECK(e.View().list.cursor == 0);                          // clamped at the top
        e.Key(EditorKey::End);
        l = e.View().list;
        CHECK(l.cursor == 395 && l.cursor == l.count - 1 && l.offset + l.visible == l.count && e.View().items[size_t(l.cursor)] == "Add new entry");
        e.Key(EditorKey::PageDown);
        CHECK(e.View().list.cursor == 395);                        // clamped at the bottom
        e.Key(EditorKey::PageUp);
        CHECK(e.View().list.cursor == 395 - page);
        e.Key(EditorKey::Home);
        e.Key(EditorKey::Enter); e.Key(EditorKey::Enter);          // an entry's text field has no caret: Home / End / pages are ignored
        CHECK(e.State() == EditorState::Editing);
        Type(e, "ab");
        e.Key(EditorKey::Home); e.Key(EditorKey::End); e.Key(EditorKey::PageUp); e.Key(EditorKey::PageDown);
        CHECK(e.State() == EditorState::Editing && e.View().typed == "ab");
        e.Key(EditorKey::Escape); e.Key(EditorKey::Escape);
        CHECK(e.State() == EditorState::Entries);
    }
    {   // typing a number in a list jumps to that row (rows are numbered from 1); any key ends the number
        e.Text('1'); e.Text('2');
        CHECK(e.View().list.cursor == 11 && e.View().message == "Go to 12");
        e.Text('9');
        CHECK(e.View().list.cursor == 128 && e.View().list.cursor >= e.View().list.offset && e.View().list.cursor < e.View().list.offset + e.View().list.visible);
        e.Text('9');                                              // 1299 is past the last row: starts again with this digit
        CHECK(e.View().list.cursor == 8);
        e.Text('0'); CHECK(e.View().list.cursor == 89);          // 90
        e.Key(EditorKey::Up);                                     // a key ends the number
        e.Text('7'); CHECK(e.View().list.cursor == 6);
        e.Key(EditorKey::Down); e.Text('0'); CHECK(e.TextRejected() && e.View().list.cursor == 7); e.ClearRejected();   // row 0 does not exist
        e.Key(EditorKey::Home);
        CHECK(e.State() == EditorState::Entries && e.View().list.cursor == 0);
    }
    e.Key(EditorKey::Home); e.Key(EditorKey::Enter);            // "Hi": an edit, nothing is left to delete
    Type(e, "d");
    CHECK(e.State() == EditorState::EntryView && !e.View().message.empty());
    // s34: while an addition exists, an EDITED shipped entry must still refuse Delete
    e.Key(EditorKey::Escape); e.Key(EditorKey::End); e.Key(EditorKey::Enter);
    Type(e, "zebra"); e.Key(EditorKey::Enter); e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::EntryView && e.View().lines[0] == "zebra" && DictionaryBankSize("Z000L010") == 396);
    e.Key(EditorKey::Escape); e.Key(EditorKey::Home);
    {
        size_t hi = 0;
        for (DictRecord r; DictionaryEntry("Z000L010", hi, r) && r.text != "Hi"; ++hi) {}
        for (size_t i = 0; i < hi; ++i) e.Key(EditorKey::Down);
        e.Key(EditorKey::Enter);
        CHECK(hi < 395);   // an edited word sorts among the words of its measure by its key, here still first
    }
    CHECK(e.State() == EditorState::EntryView && e.View().lines[0] == "Hi" && !DictionaryDeletable("Z000L010", 0));
    Type(e, "d");
    CHECK(e.State() == EditorState::EntryView && !e.View().message.empty() && DictionaryBankSize("Z000L010") == 396);
    size_t deletable = 0;
    for (size_t i = 0; i < DictionaryBankSize("Z000L010"); ++i) deletable += DictionaryDeletable("Z000L010", i);
    CHECK(deletable == 1);
    Type(e, "r"); e.Key(EditorKey::Up); e.Key(EditorKey::Enter);
    CHECK(e.State() == EditorState::Entries && !DictionaryEdited("Z000L010") && DictionaryBankSize("Z000L010") == 395 && e.View().items[0] == "1: I");
    e.Key(EditorKey::Enter); Type(e, "r");
    CHECK(e.State() == EditorState::EntryView && !e.View().message.empty());   // nothing to reset
    e.Key(EditorKey::Escape);
    // back to the top, into a fixed group: no "Add new entry"
    e.Key(EditorKey::Escape); e.Key(EditorKey::Escape);
    CHECK(e.State() == EditorState::Categories);
    for (int i = 0; i < 2; ++i) e.Key(EditorKey::Down);
    CHECK(e.View().items[size_t(e.View().list.cursor)] == "Story banks");
    e.Key(EditorKey::Enter);
    v = e.View();
    CHECK(v.items.size() == 187 && v.items[0].rfind("Story 1: ", 0) == 0);
    e.Key(EditorKey::Enter);
    v = e.View();
    CHECK(v.items.size() == 4 && v.items[0].rfind("Line 1: ", 0) == 0);
    e.Key(EditorKey::Escape); e.Key(EditorKey::Escape);
    CHECK(!e.Done());
    e.Key(EditorKey::Escape);
    CHECK(e.Done());
    DictionaryResetAll();
    // ---- English fallback banks and translation progress (s45)
    {
        // the built-in English and en-GB are all translated: no tags that mean "English", 100 % everywhere
        for (const char* code : {"", "en-GB"}) {
            CHECK(TypingLanguageSet(code, dir));
            DictionaryResetAll();
            ConfigEditor en;
            const auto cv = en.View();
            for (size_t i = 0; i < cv.items.size(); ++i) CHECK(!cv.untranslated[i] && cv.tags[i].size() > 6 && cv.tags[i].compare(cv.tags[i].size() - 5, 5, "100 %") == 0);
            CHECK(cv.info.empty());
        }
        for (const char* code : {"de", "hi", "ko", "zh", "ar"}) {
            CHECK(TypingLanguageSet(code, dir));
            std::filesystem::remove(DictionaryUserFile(code));
            DictionaryResetAll();
            const auto t0 = std::chrono::steady_clock::now();
            ConfigEditor ed;
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::fprintf(stderr, "%s: editor ready in %.1f ms\n", code, ms);
            CHECK(ms < 500);
            auto cv = ed.View();
            CHECK(cv.items.size() == 9 && cv.tags.size() == 9 && cv.untranslated.size() == 9);
            // the first category (not the pools) in which the pack leaves banks out
            DictCategory cat = DictCategory::Quiz;
            std::vector<DictGroup> quizzes;
            for (const auto c : {DictCategory::Quiz, DictCategory::Story, DictCategory::Genre, DictCategory::Survey, DictCategory::Letters, DictCategory::Boss, DictCategory::Symbols, DictCategory::Special}) {
                quizzes = DictCategoryGroups(c);
                bool any = false;
                for (const auto& g : quizzes) any = any || !g.translated;
                if (any) { cat = c; break; }
            }
            const std::string catTitle = DictCategoryTitle(cat);
            const int quizRow = CategoryIndex(cv, catTitle);
            CHECK(quizRow >= 0);
            const int total = int(quizzes.size());
            int shipped = 0;
            for (const auto& g : quizzes) shipped += g.translated ? 1 : 0;
            CHECK(shipped < total);
            const std::string expect = std::to_string(shipped) + "/" + std::to_string(total) + " " + std::to_string(shipped * 100 / total) + " %";
            CHECK(cv.tags[size_t(quizRow)] == expect);
            const auto before = DictOverallProgress();
            CHECK(before.banks >= 497 && before.translatedBanks < before.banks);
            CHECK(!cv.info.empty() && cv.info[0] == std::to_string(DictPercent(before.translatedBanks, before.banks)) + " % translated");
            // open the first untranslated quiz, change its question, see the counters move
            size_t target = 0;
            while (target < quizzes.size() && quizzes[target].translated) ++target;
            CHECK(target < quizzes.size());
            for (int i = 0; i < quizRow; ++i) ed.Key(EditorKey::Down);
            ed.Key(EditorKey::Enter);
            auto gv = ed.View();
            CHECK(ed.State() == EditorState::Groups && int(gv.items.size()) == total && gv.tags[target] == "EN" && gv.untranslated[target]);
            for (size_t i = 0; i < target; ++i) ed.Key(EditorKey::Down);
            ed.Key(EditorKey::Enter);
            auto ev = ed.View();
            const size_t nEntries = DictionaryBankSize(quizzes[target].bank);
            CHECK(ed.State() == EditorState::Entries && ev.items.size() == nEntries + (quizzes[target].grows ? 1 : 0));
            for (size_t i = 0; i < nEntries; ++i) {
                CHECK(ev.untranslated[i] && ev.tags[i] == "EN");
                const std::string english = DictionaryEntryEnglish(quizzes[target].bank, i);   // the readable English source, not the script's letters
                CHECK(!english.empty() && ev.items[i].size() >= english.size() && ev.items[i].compare(ev.items[i].size() - english.size(), english.size(), english) == 0);
                for (const char ch : english) CHECK(static_cast<unsigned char>(ch) >= 32 && static_cast<unsigned char>(ch) < 127);
            }
            ed.Key(EditorKey::Enter);                                                // entry 1 (the question)
            CHECK(ed.State() == EditorState::EntryView);
            auto xv = ed.View();
            bool noted = false;
            for (const auto& l : xv.lines) noted = noted || l.find("not translated yet") != std::string::npos;
            CHECK(noted);
            ed.Key(EditorKey::Enter);                                                // edit
            DictRecord pool;                                                         // symbols for the reference languages: from a word of the pack
            for (const auto& g : DictCategoryGroups(DictCategory::Pools)) if (g.translated && DictionaryEntry(g.bank, 3, pool)) break;
            if (ed.State() == EditorState::Symbols) { CHECK(DictionaryHasSymbols()); TypeUtf8(ed, SymbolsOfRecord(pool)); ed.Key(EditorKey::Enter); }
            CHECK(ed.State() == EditorState::Editing);
            TypeUtf8(ed, pool.text);
            ed.Key(EditorKey::Enter);
            if (ed.State() == EditorState::Split) ed.Key(EditorKey::Enter);
            CHECK(ed.State() == EditorState::Confirm);
            ed.Key(EditorKey::Enter);                                                // Save
            CHECK(ed.State() == EditorState::EntryView && ed.View().message == "Saved");
            CHECK(!DictionaryFallback(quizzes[target].bank) && DictionaryBankProgress(quizzes[target].bank).translated);
            ed.Key(EditorKey::Escape);
            ev = ed.View();
            CHECK(!ev.untranslated[0] && ev.tags[0].empty() && ev.untranslated[2] && ev.tags[2] == "EN");   // only the edited entry is translated
            ed.Key(EditorKey::Escape);
            gv = ed.View();
            CHECK(!gv.untranslated[target] && gv.tags[target] == "1/" + std::to_string(nEntries));   // partly translated
            ed.Key(EditorKey::Escape);
            cv = ed.View();
            CHECK(cv.tags[size_t(quizRow)] == std::to_string(shipped + 1) + "/" + std::to_string(total) + " " + std::to_string((shipped + 1) * 100 / total) + " %");
            CHECK(cv.info[0] == std::to_string(DictPercent(before.translatedBanks + 1, before.banks)) + " % translated");
            // Reset on that bank: back to the English text and the counters
            ed.Key(EditorKey::Enter);
            for (size_t i = 0; i < target; ++i) ed.Key(EditorKey::Down);
            ed.Key(EditorKey::Enter);
            ed.Key(EditorKey::Enter);
            { char32_t del, reset; TypingLanguageEditorKeys(del, reset); ed.Text(reset); }   // the language's own Reset letter
            CHECK(ed.State() == EditorState::Confirm && ed.View().lines[0].find("English text") != std::string::npos);
            ed.Key(EditorKey::Up); ed.Key(EditorKey::Enter);
            CHECK(ed.State() == EditorState::Entries && ed.View().message == "Group reset to the English text");
            CHECK(DictionaryFallback(quizzes[target].bank) && !std::filesystem::exists(DictionaryUserFile(code)));
            ed.Key(EditorKey::Escape); ed.Key(EditorKey::Escape);
            cv = ed.View();
            CHECK(cv.tags[size_t(quizRow)] == expect);
            DictionaryResetAll();
        }
        CHECK(TypingLanguageSet("", dir));
    }
    // s47: in a language without Latin letters the entry view's hot keys are the language's own (ru: У = Удалить, С = Сброс); d / r do nothing there
    {
        CHECK(TypingLanguageSet("ru", dir));
        DictionaryResetAll();
        ConfigEditor ed;
        ed.Key(EditorKey::Enter); ed.Key(EditorKey::Enter); ed.Key(EditorKey::End); ed.Key(EditorKey::Enter);   // pool 1, "Add new entry"
        CHECK(ed.State() == EditorState::Editing);
        TypeUtf8(ed, "\xD1\x82\xD0\xB5\xD1\x81\xD1\x82");                                              // "тест"
        ed.Key(EditorKey::Enter); ed.Key(EditorKey::Enter);
        CHECK(ed.State() == EditorState::EntryView);
        auto hv = ed.View();
        CHECK(hv.help.size() == 4 && hv.help[1].action == "DELETE:" && hv.help[1].keys[0] == "\xD0\xA3" && hv.help[2].action == "RESET:" && hv.help[2].keys[0] == "\xD0\xA1");
        Type(ed, "d"); Type(ed, "D"); Type(ed, "r"); Type(ed, "R");
        CHECK(ed.State() == EditorState::EntryView);                                  // the Latin letters are not hot keys in ru
        TypeUtf8(ed, "\xD1\x83");                                                     // у
        CHECK(ed.State() == EditorState::Confirm && ed.View().buttons[0] == "Delete");
        ed.Key(EditorKey::Enter);                                                     // Cancel
        CHECK(ed.State() == EditorState::EntryView);
        TypeUtf8(ed, "\xD0\xA3");                                                     // У (Shift)
        CHECK(ed.State() == EditorState::Confirm);
        ed.Key(EditorKey::Up); ed.Key(EditorKey::Enter);
        CHECK(ed.State() == EditorState::Entries && ed.View().message == "Entry deleted");
        ed.Key(EditorKey::End); ed.Key(EditorKey::Enter);                             // add again, then reset the group with С
        TypeUtf8(ed, "\xD1\x82\xD0\xB5\xD1\x81\xD1\x82"); ed.Key(EditorKey::Enter); ed.Key(EditorKey::Enter);
        CHECK(ed.State() == EditorState::EntryView);
        TypeUtf8(ed, "\xD1\x81");                                                     // с
        CHECK(ed.State() == EditorState::Confirm && ed.View().buttons[0] == "Reset");
        ed.Key(EditorKey::Up); ed.Key(EditorKey::Enter);
        CHECK(ed.State() == EditorState::Entries && !DictionaryEdited("Z000L010"));
        DictionaryResetAll();
        CHECK(TypingLanguageSet("", dir));
    }
    std::filesystem::remove_all(tmp);
    std::puts("config_editor_test ok");
    return 0;
}
