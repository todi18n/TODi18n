// Every text of the Configuration Mode editor must fit its panel, measured with the real ui atlas and the real layout code
// (game::ui::Plan*): the confirm screen (also with the "Same letters as entry N" note and the split line), the notice line
// ("Not saved: this list already has ...") and the film-strip status line (import rejection texts), in every installed language
// (zh yue wuu ja with symbols, right-to-left and shaped scripts included) plus synthetic worst cases.
// Usage: config_ui_fit_test LANGDIR [CODE ...]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include "game/config_editor.h"
#include "game/config_ui_text.h"
#include "game/tutorial_text.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_translations.h"
#include "game/typing_names.h"
#include "game/typing_words.h"

using namespace game;
namespace fs = std::filesystem;
static int g_failures = 0, g_checks = 0;
#define EXPECT(c, what) do { ++g_checks; if (!(c)) { ++g_failures; std::fprintf(stderr, "FAILED [%s] %s:%d: %s -- %s\n", g_where.c_str(), __FILE__, __LINE__, #c, std::string(what).c_str()); } } while (0)
static std::string g_where;

static void TypeUtf8(ConfigEditor& e, const std::string& s) {
    for (size_t at = 0, n; at < s.size(); at += n) { char32_t cp = 0; n = NameDecode(s, at, cp); if (!n) break; e.Text(cp); }
}
static std::string Utf8(char32_t cp) {
    std::string s;
    if (cp < 0x80) s += char(cp);
    else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    return s;
}

// The confirm plan must stay above the buttons, inside the panel, and not overlap itself.
static void CheckConfirm(const EditorView& v, float minSize, bool allowCut) {
    const auto plan = ui::PlanConfirm(v);
    EXPECT(!plan.empty(), "no lines");
    float prev = -1e9;
    for (const auto& l : plan) {
        EXPECT(l.baseline <= ui::kConfirmLastBaseline, "line '" + l.text + "' runs into the buttons (baseline " + std::to_string(l.baseline) + ")");
        EXPECT(ui::TextWidth(l.text, l.size, l.bold) <= ui::kPanelRight - ui::kPanelLeft, "line '" + l.text + "' is wider than the panel");
        EXPECT(l.baseline - prev >= l.size * 1.05f, "line '" + l.text + "' overlaps the previous one");
        EXPECT(l.size >= minSize, "line '" + l.text + "' had to shrink to " + std::to_string(l.size));
        EXPECT(allowCut || l.text.size() < 3 || l.text.compare(l.text.size() - 3, 3, "...") != 0, "line '" + l.text + "' was cut");
        prev = l.baseline;
    }
}
static void CheckRows(const std::vector<ui::PlacedLine>& rows, float width, float lowest, size_t maxRows, bool allowCut) {
    EXPECT(!rows.empty() && rows.size() <= maxRows, "row count " + std::to_string(rows.size()));
    for (const auto& l : rows) {
        EXPECT(ui::TextWidth(l.text, l.size, l.bold) <= width, "row '" + l.text + "' is " + std::to_string(ui::TextWidth(l.text, l.size, l.bold)) + " px wide");
        EXPECT(l.baseline <= lowest, "row '" + l.text + "' too low: " + std::to_string(l.baseline));
        EXPECT(allowCut || l.text.size() < 3 || l.text.compare(l.text.size() - 3, 3, "...") != 0, "row '" + l.text + "' was cut");
    }
}

static std::string Symbols(const std::vector<DictSymbol>& s) { std::string o; for (const auto& x : s) o += Utf8(x.cp); return o; }

// Edit entry 1 of Pool 1 of `code` so that it reads like entry 2 but with other symbols (or other text in languages without symbols).
static void Language(const std::string& dir, const std::string& code) {
    g_where = code.empty() ? "en" : code;
    if (!TypingLanguageSet(code, dir)) { std::fprintf(stderr, "cannot load %s\n", g_where.c_str()); ++g_failures; return; }
    const auto tmp = fs::temp_directory_path() / ("config-ui-fit-" + g_where);
    fs::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryResetAll();
    ConfigEditor e;
    e.Key(EditorKey::Enter); e.Key(EditorKey::Enter);   // Word pools -> Pool 1
    if (e.State() != EditorState::Groups && e.State() != EditorState::Entries) return;
    e.Key(EditorKey::Down);                              // the editor starts with entry 1; Down + Up keeps the cursor on it
    e.Key(EditorKey::Up);
    EXPECT(e.State() == EditorState::Entries, "not in the entry list");
    // look at entries 1 and 2 through the data
    std::string bank;
    {   // the bank behind Pool 1
        const auto groups = DictCategoryGroups(DictCategory(0));
        bank = groups.front().bank;
    }
    DictRecord r1, r2;
    if (!DictionaryEntry(bank, 0, r1) || !DictionaryEntry(bank, 1, r2)) return;
    const bool symbols = DictionaryHasSymbols();

    // A: the same-reading confirm (symbol languages): entry 1 edited into entry 2's letters under other symbols
    // (not Telex: there the letters follow from the symbols, so other symbols never have the same letters)
    if (symbols && !TypingLanguageTelex() && !r2.symbols.empty()) {
        e.Key(EditorKey::Enter);                         // entry view
        e.Key(EditorKey::Enter);                         // edit -> Symbols
        EXPECT(e.State() == EditorState::Symbols, "edit did not open the symbol step");
        std::string others;
        size_t want = r2.symbols.size(), got = 0;
        for (const char32_t cp : TypingLanguageSymbolList()) {
            bool same = false;
            for (const auto& s : r2.symbols) same = same || s.cp == cp;
            if (same) continue;
            others += Utf8(cp);
            if (++got == want) break;
        }
        TypeUtf8(e, others);
        e.Key(EditorKey::Enter);                         // symbols accepted -> text
        TypeUtf8(e, r2.text);
        e.Key(EditorKey::Enter);
        if (e.State() == EditorState::Split) e.Key(EditorKey::Enter);
        EXPECT(e.State() == EditorState::Confirm, "no confirm screen for the same-reading edit");
        if (e.State() == EditorState::Confirm) {
            const auto v = e.View();
            bool note = false;
            for (const auto& l : v.lines) note = note || l.rfind("Same letters as entry", 0) == 0;
            EXPECT(note, "the same-reading note is missing");
            CheckConfirm(v, 19, false);                  // the normal case keeps the 19 px layout
            if (const char* dump = std::getenv("CONFIG_UI_FIT_DUMP"))
                for (const auto& l : ui::PlanConfirm(v)) std::printf("%s: %.0f/%.0f %s\n", g_where.c_str(), l.baseline, l.size, l.text.c_str());
        }
        e.Key(EditorKey::Escape); e.Key(EditorKey::Escape);
        // B: the refusal: entry 2's own symbols and letters under entry 1 (repeat)
        e.Key(EditorKey::Enter);
        e.Key(EditorKey::Enter);
        TypeUtf8(e, Symbols(r2.symbols));
        e.Key(EditorKey::Enter);
        TypeUtf8(e, r2.text);
        e.Key(EditorKey::Enter);
        while (e.State() == EditorState::Split) {        // cut it like entry 2 is cut: walk the boundary until it is refused
            e.Key(EditorKey::Enter);
            if (e.State() == EditorState::Confirm) { e.Key(EditorKey::Escape); break; }
            break;
        }
        const auto v = e.View();
        if (!v.message.empty()) CheckRows(ui::PlanNotice(v.message), 344, ui::kNoticeBaseline, 2, false);
        e.Key(EditorKey::Escape); e.Key(EditorKey::Escape);
    }
    // C: an ordinary edit with a long new text (entry 1 + entry 2 typed one after the other)
    {
        if (e.State() == EditorState::Entries) { e.Key(EditorKey::Enter); }
        if (e.State() == EditorState::EntryView) e.Key(EditorKey::Enter);
        if (e.State() == EditorState::Symbols) { TypeUtf8(e, Symbols(r1.symbols)); e.Key(EditorKey::Enter); }
        TypeUtf8(e, r1.text + r2.text);
        e.Key(EditorKey::Enter);
        if (e.State() == EditorState::Split) e.Key(EditorKey::Enter);
        if (e.State() == EditorState::Confirm) CheckConfirm(e.View(), 17, false);
    }
}

static void Synthetic() {
    g_where = "synthetic";
    const std::string many = "\xE5\xBC\x9F\xE5\x85\x94\xE5\x9C\xB0\xE5\x9B\xBE\xE5\xBC\x9F\xE5\x85\x94\xE5\x9C\xB0\xE5\x9B\xBE\xE5\xBC\x9F\xE5\x85\x94\xE5\x9C\xB0\xE5\x9B\xBE\xE5\xBC\x9F\xE5\x85\x94\xE5\x9C\xB0\xE5\x9B\xBE";   // 16 hanzi
    const std::string letters = "wuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuyawuya";
    EditorView v;
    v.state = EditorState::Confirm;
    v.lines = {"Old: " + many + " " + letters, "New: " + many + " " + letters, many + "=wuya wuyawuya wuyawuya " + many + "=wuya wuyawuya wuya", "Same letters as entry 999; both stay"};
    v.buttons = {"Save", "Cancel"};
    CheckConfirm(v, 13, true);                                      // the worst case still stays above the buttons (cut if need be)
    v.lines = {"Old: \xE9\xA5\xA5 \xE9\xA5\xBF jie", "New: \xE6\x81\xB6 \xE9\xAD\x94 emo", "\xE6\x81\xB6=em \xE9\xAD\x94=o", "Same letters as entry 2; both stay"};
    CheckConfirm(v, 19, false);                                     // the case seen on screen in s40: all four lines at full size
    v.lines = {"Delete this entry?", "emo"};
    CheckConfirm(v, 19, false);
    v.lines = {"Reset this group to the shipped words?", "Your changes to it are lost."};
    CheckConfirm(v, 19, false);
    // notice: a refusal naming 16 symbols and a long word
    const std::string refusal = "Not saved: this list already has " + many + " " + letters.substr(0, 40) + " as entry 999";
    CheckRows(ui::PlanNotice(refusal), 344, ui::kNoticeBaseline, 2, true);
    CheckRows(ui::PlanNotice("Not saved: this list already has \xE6\x81\xB6 \xE9\xAD\x94 emo as entry 2"), 344, ui::kNoticeBaseline, 1, false);
    // strip status: the import rejection text of s35, and a 400 character worst case
    const std::string reject = "error: bank Z000L010 entry #50 \"" + many + " ditu\" repeats entry #4 (a word may stand only once in this list) (+2 more)";
    CheckRows(ui::PlanStripMessage(reject), 420, ui::kStripLastBaseline, 3, false);
    CheckRows(ui::PlanStripMessage(reject + reject + reject + reject), 420, ui::kStripLastBaseline, 5, true);
    CheckRows(ui::PlanStripMessage("Saved todi18n-zh.json (no file dialog here: /home/someone/a/very/long/path/to/the/game/save/directory/todi18n-zh.json)"), 420, ui::kStripLastBaseline, 3, true);
}

// The real import rejection texts: a file in which a bank repeats a word.
static void ImportRejection(const std::string& dir, const std::string& code) {
    g_where = "import " + (code.empty() ? std::string("en") : code);
    if (!TypingLanguageSet(code, dir)) return;
    const auto tmp = fs::temp_directory_path() / ("config-ui-fit-import-" + (code.empty() ? std::string("en") : code));
    fs::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryResetAll();
    UserTranslations dup;   // a file in which three pools list a word twice: a word of the user's own with the text of entry 5
    dup.language = DictionaryUserTranslations().language;
    int made = 0;
    for (const char* bank : {"Z000L010", "Z000L020", "Z000L030"}) {
        DictRecord five;
        if (DictionaryBankSize(bank) < 6 || !DictionaryEntry(bank, 4, five) || made >= 3) continue;
        const std::string key = dup.language + ":d" + std::to_string(made++);
        dup.keys.push_back({key, bank});
        KeyedTranslation t;
        t.key = key;
        t.text = five.text;
        for (const auto& sy : five.symbols) t.symbols.push_back(DictionarySymbolString(sy));
        dup.translations.push_back(std::move(t));
    }
    const fs::path file = tmp / "dup.json";
    std::ofstream(file, std::ios::binary | std::ios::trunc) << TranslationsToJson(dup);
    std::vector<std::string> problems;
    int banks = 0;
    if (DictionaryImportFile(file.string(), problems, &banks)) return;   // accepted (a language whose pools tolerate doubles)
    std::string message = problems.empty() ? std::string("Import failed") : problems.front();
    if (problems.size() > 1) message += " (+" + std::to_string(problems.size() - 1) + " more)";
    CheckRows(ui::PlanStripMessage(message), 420, ui::kStripLastBaseline, 3, false);
}


// Every row of the editor's lists (categories with their progress tag, banks and entries with the "EN" tag, partly translated "n/m") in this
// language, with the real atlas metrics: the title never overlaps the tag, category titles are not cut, and nothing shrinks below 11 px
// where a tag is shown. Worst cases are synthesised too (the longest category title with 3-digit counters).
static void ProgressRows(const std::string& dir, const std::string& code) {
    g_where = (code.empty() ? "en" : code) + " progress rows";
    if (!TypingLanguageSet(code, dir)) return;
    DictionaryResetAll();
    auto check = [&](const std::string& item, const std::string& tag, bool mustNotCut) {
        const auto row = ui::PlanListRow(item, tag, 100);
        EXPECT(row.title.x >= ui::kRowLeft + 3.f, "title starts left of the row: '" + item + "'");
        const float right = row.title.x + ui::TextWidth(row.title.text, row.title.size, true);
        EXPECT(right <= ui::kRowRight - 3.f, "title runs out of the row: '" + item + "'");
        if (!tag.empty()) {
            EXPECT(row.hasTag && row.tag.x + ui::TextWidth(row.tag.text, row.tag.size, true) <= ui::kRowRight - 3.f, "tag runs out of the row: '" + tag + "'");
            EXPECT(right <= row.tag.x - 3.f, "title '" + item + "' touches its tag '" + tag + "'");
            EXPECT(row.title.size >= 11.f - 0.01f, "title '" + item + "' shrank to " + std::to_string(row.title.size));
        }
        EXPECT(!mustNotCut || row.title.text == item, "title '" + item + "' was cut to '" + row.title.text + "'");
    };
    ConfigEditor e;
    const auto cv = e.View();
    for (size_t i = 0; i < cv.items.size(); ++i) check(cv.items[i], cv.tags[i], true);
    for (int c = 0; c < kDictCategoryCount; ++c) {
        const auto groups = DictCategoryGroups(DictCategory(c));
        for (const auto& g : groups) {
            const std::string item = g.hint.empty() ? g.title : g.title + ": " + g.hint;
            for (const char* tag : {"EN", "12/40"}) {
                check(item, tag, false);
                const auto row = ui::PlanListRow(item, tag, 100);
                EXPECT(row.title.text.compare(0, g.title.size(), g.title) == 0, "the group's number is cut off in '" + item + "'");
            }
            if (g.bank.size() && DictionaryBankSize(g.bank) > 0) {   // entries: role / number + text + EN
                DictRecord r;
                for (size_t i = 0; i < std::min<size_t>(DictionaryBankSize(g.bank), 12); ++i) {
                    DictionaryEntry(g.bank, i, r);
                    check(std::to_string(i + 1) + ": " + r.text, "EN", false);
                }
            }
        }
    }
    check("Genre dictionaries", "100/100 100 %", true);
    check("Genre dictionaries", "188/188 100 %", true);
    check("Boss names", "0/4 0 %", true);
}


// The tutorial's translated menu texts (lang/CODE.menu, tutorial_text.h) are shrunk to the sprite's box by world_tutorial.cpp (bars: 15 px less
// 12 px of room; plain text 20 / 22 px; title bar 19 px in 220 px); they must stay readable (>= 10 px) there.
static void MenuTexts(const std::string& dir, const std::string& code) {
    std::ifstream in(fs::path(dir) / (code + ".menu"), std::ios::binary);
    if (code.empty() || !in) return;
    g_where = "menu " + code;
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto table = ParseTutorialText(all);
    EXPECT(!table.empty(), "no rows parsed");
    for (const auto& [id, t] : table) {
        const std::string what = "sprite " + std::to_string(id) + " '" + t.text + "'";
        EXPECT(t.width > 0, what + " has no width");
        if (id >= 0x1001 && id <= 0x1005) {   // key-help labels of the left panel (ui::KeyHelp): at most two lines of 60 px at 10 px
            const auto lines = ui::HelpWrap(t.text, 10.f, 60.f);
            float widest = 0;
            for (const auto& l : lines) widest = std::max(widest, ui::TextWidth(l, 10.f, true));
            EXPECT(lines.size() <= 2 && widest <= 60.f, what + " does not fit the key help at 10 px");
            continue;
        }
        if (t.kind == TutorialTextKind::kParagraph) {   // ui::Paragraph shrinks it (20 px down to 10) into width x 120 px
            const auto lines = ui::LayoutParagraph(t.text, 10.f, t.width);
            float widest = 0;
            for (const auto& l : lines) widest = std::max(widest, l.width);
            EXPECT(float(lines.size()) * 10.f * 1.45f <= 120.f && widest <= t.width, what + " does not fit the slide box at 10 px (" + std::to_string(lines.size()) + " lines)");
            continue;
        }
        const float start = t.kind == TutorialTextKind::kBar ? 15.f : t.kind == TutorialTextKind::kTitle ? 19.f : t.large ? 22.f : 20.f;
        const float room = t.kind == TutorialTextKind::kBar ? t.width - 12.f : t.kind == TutorialTextKind::kTitle ? 220.f : t.width;
        const float natural = ui::TextWidth(t.text, start, true);
        EXPECT(natural * 10.f / start <= room, what + " would shrink below 10 px (needs " + std::to_string(natural) + " px at " + std::to_string(start) + ", room " + std::to_string(room) + ")");
    }
}
static void MenuParse() {
    g_where = "menu parse";
    const auto t = ParseTutorialText("# comment\nC27\tentry\t1\t209\tHallo\nbad line\nDDC\tbox\t-1\t256\tStart\n\nZZ\tentry\t0\t9\tx\nC30\tnonsense\t0\t9\tx\n");
    EXPECT(t.size() == 4, "rows: " + std::to_string(t.size()));
    EXPECT(t.count(0xC27) && t.at(0xC27).selected && t.at(0xC27).text == "Hallo" && t.at(0xC27).width == 209.f, "selected C27");
    EXPECT(t.count(0xC28) && !t.at(0xC28).selected && t.at(0xC28).text == "Hallo", "plain C28 = C27 + 1");
    EXPECT(t.count(0xDDB) && !t.at(0xDDB).selected, "plain DDB = DDC - 1");
    EXPECT(!t.count(0xC30), "unknown kind skipped");
    const auto slide = ParseTutorialText("C34\tslidec\t0\t350\tEins\\nZwei [F] und [J]\n");
    EXPECT(slide.count(0xC34) && slide.at(0xC34).kind == TutorialTextKind::kParagraph && slide.at(0xC34).centered && slide.at(0xC34).text == "Eins\nZwei [F] und [J]", "slide row with a line break");
    const auto lines = ui::LayoutParagraph("Eins\nZwei [F] und [J]", 20.f, 350.f);
    const auto help = ui::HelpWrap("Zeichen\xC2\xAD" "l\xC3\xB6" "schen und Hin-und-her wechseln", 12.f, 60.f);
    EXPECT(help.size() >= 3 && help[0].back() == '-' && help[0].find("\xC2\xAD") == std::string::npos, "help wrap: soft hyphen breaks show a hyphen");
    EXPECT(lines.size() == 2 && lines[1].parts.size() == 4 && lines[1].parts[1].cap && lines[1].parts[1].text == "F", "paragraph layout: break and keycap");
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    std::vector<std::string> codes;
    for (int i = 2; i < argc; ++i) codes.push_back(argv[i]);
    if (codes.empty()) {
        codes.push_back("");
        std::vector<std::string> found;
        for (const auto& f : fs::directory_iterator(dir))
            if (f.path().extension() == ".bank") found.push_back(f.path().stem().string());
        std::sort(found.begin(), found.end());
        for (const auto& c : found) codes.push_back(c);
    }
    TypingLanguageSet("", dir);
    EXPECT(ui::TextWidth("Save", 19) > 10, "the ui atlas did not load");
    Synthetic();
    MenuParse();
    for (const auto& c : codes) { Language(dir, c == "en" ? "" : c); ImportRejection(dir, c == "en" ? "" : c); ProgressRows(dir, c == "en" ? "" : c); MenuTexts(dir, c); }
    std::printf("config_ui_fit_test: %d checks, %d failures, %zu languages\n", g_checks, g_failures, codes.size());
    return g_failures ? 1 : 0;
}
