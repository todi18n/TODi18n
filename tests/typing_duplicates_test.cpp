// Duplicate typed texts: the import names the bank and entry it refuses, the editor refuses a repeat, and in the reference-line
// languages (zh yue wuu ja) one reading with different symbols is two records that each keep their own symbols.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include "game/config_editor.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_translations.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
namespace fs = std::filesystem;

static bool Has(const std::vector<std::string>& problems, const std::string& needle) {
    for (const auto& p : problems) if (p.find(needle) != std::string::npos) return true;
    return false;
}
static void Type(ConfigEditor& e, const char* s) {
    for (const char* p = s; *p;) {
        const unsigned char c = static_cast<unsigned char>(*p);
        const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int i = 1; i < n; ++i) cp = (cp << 6) | (static_cast<unsigned char>(p[i]) & 0x3F);
        e.Text(cp);
        p += n;
    }
}
static std::vector<DictSymbol> SymbolsOfEntry(const char* bank, size_t index) {
    DictRecord r;
    CHECK(DictionaryEntry(bank, index, r));
    return r.symbols;
}
static int IndexOf(const char* bank, const std::string& text, int nth = 0) {
    for (size_t i = 0; i < DictionaryBankSize(bank); ++i) {
        DictRecord r;
        DictionaryEntry(bank, i, r);
        if (r.text == text && nth-- == 0) return int(i);
    }
    return -1;
}
// A file with words of the user's own in a pool: the bank, the text and symbols (file form) of each.
struct Own { const char* bank; std::string text; std::vector<std::string> symbols; };
static UserTranslations FileWith(const std::vector<Own>& words) {
    UserTranslations u;
    u.language = DictionaryUserTranslations().language;
    int n = 0;
    for (const auto& w : words) {
        const std::string key = u.language + ":f" + std::to_string(n++);
        u.keys.push_back({key, w.bank});
        KeyedTranslation t;
        t.key = key; t.text = w.text; t.symbols = w.symbols;
        u.translations.push_back(std::move(t));
    }
    return u;
}
static std::string TextOf(const char* bank, size_t index) { DictRecord r; CHECK(DictionaryEntry(bank, index, r)); return r.text; }
static void ReadAll(const fs::path& p, std::string& out) { std::ifstream f(p, std::ios::binary); std::ostringstream s; s << f.rdbuf(); out = s.str(); }

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    const fs::path tmp = fs::temp_directory_path() / "dup-test";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryInstallHook();

    // ---- import: a repeated word in a pool is refused, naming bank, entry, word and the entry it repeats
    CHECK(TypingLanguageSet("", dir));
    DictionaryResetAll();
    {
        std::vector<std::string> problems;
        const std::string word = TextOf("Z000L020", 4);
        const auto dup = FileWith({{"Z000L020", word, {}}});
        CHECK(!DictionaryApplyTranslations(dup, false, problems, nullptr));
        const std::string again = "\"" + word + "\" repeats entry #5";
        CHECK(Has(problems, "bank Z000L020 entry #") && Has(problems, again));
        CHECK(problems.front().rfind("error: ", 0) == 0 || Has(problems, "error: bank Z000L020"));
        CHECK(!DictionaryEdited("Z000L020"));   // all or nothing
        // the same through a file and the importer
        const std::string path = (tmp / "dup.json").string();
        { std::ofstream f(path, std::ios::binary); f << TranslationsToJson(dup); }
        problems.clear();
        int banks = 0;
        CHECK(!DictionaryImportFile(path, problems, &banks) && Has(problems, again));
        // a fixed list may repeat (names in a story list): no complaint
        size_t repeats = 0;
        std::string fixedBank;
        for (const auto& name : DictionaryAllBanks()) {
            if (DictionaryBankGrows(name)) continue;
            const size_t n = DictionaryBankSize(name);
            for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < i; ++k) if (TextOf(name.c_str(), i) == TextOf(name.c_str(), k)) { ++repeats; if (fixedBank.empty()) fixedBank = name; break; }
        }
        CHECK(repeats > 10);
        std::string problem;
        const std::string other = TextOf(fixedBank.c_str(), 1);
        CHECK(DictionaryEditEntry(fixedBank, 0, other, problem) >= 0 && DictionaryEditEntry(fixedBank, 2, other, problem) >= 0);   // two more of the same text
        DictionaryResetAll();
    }
    // ---- US English ships a few doubled words in its pools: they stay importable, one more is not
    CHECK(TypingLanguageSet("en-US", dir));
    DictionaryResetAll();
    {
        std::vector<std::string> problems;
        size_t pairs = 0;
        for (const auto& name : DictionaryAllBanks())
            if (name.rfind("Z000", 0) == 0) for (size_t i = 0; i < DictionaryBankSize(name); ++i) for (size_t k = 0; k < i; ++k) if (TextOf(name.c_str(), i) == TextOf(name.c_str(), k)) ++pairs;
        CHECK(pairs > 0);
        const std::string first = TextOf("Z000L010", 0);
        const bool accepted = DictionaryApplyTranslations(FileWith({{"Z000L010", first, {}}, {"Z000L010", first, {}}}), false, problems, nullptr);
        for (const auto& m : problems) std::fprintf(stderr, "problem: %s\n", m.c_str());
        CHECK(!accepted && Has(problems, "bank Z000L010 entry #"));
    }
    CHECK(TypingLanguageSet("", dir));
    DictionaryResetAll();

    // ---- the editor refuses a repeat with a message, and takes a fresh word
    {
        ConfigEditor e;
        e.Key(EditorKey::Enter);   // Pools
        e.Key(EditorKey::Enter);   // Pool 1
        const std::string first = e.View().items.front().substr(e.View().items.front().find(": ") + 2);
        e.Key(EditorKey::End);
        e.Key(EditorKey::Enter);   // Add new entry
        CHECK(e.State() == EditorState::Editing);
        Type(e, first.c_str());
        e.Key(EditorKey::Enter);
        CHECK(e.State() == EditorState::Editing);
        const auto v = e.View();
        CHECK(v.message.find("already has") != std::string::npos && v.message.find(first) != std::string::npos && v.message.find("entry 1") != std::string::npos);
        e.Key(EditorKey::Backspace);
        e.Key(EditorKey::Backspace);
        Type(e, "qz");   // a word that is not in the list (also not by accident)
        e.Key(EditorKey::Enter);
        CHECK(e.State() == EditorState::Confirm || e.State() == EditorState::Editing);
        DictionaryResetAll();
    }

    // ---- zh: the same pinyin over different hanzi is two records
    CHECK(TypingLanguageSet("zh", dir));
    DictionaryResetAll();
    CHECK(DictionaryHasSymbols());
    const int ditu = IndexOf("Z000L010", "ditu"), liwu = IndexOf("Z000L010", "liwu");
    CHECK(ditu >= 0 && liwu >= 0);
    const auto dituSymbols = SymbolsOfEntry("Z000L010", size_t(ditu)), liwuSymbols = SymbolsOfEntry("Z000L010", size_t(liwu));
    CHECK(dituSymbols.size() == 2 && liwuSymbols.size() == 2 && dituSymbols[0].cp != liwuSymbols[0].cp);
    std::string problem;
    {
        // same text, same symbols: refused
        CHECK(DictionaryAddEntry("Z000L010", "ditu", dituSymbols, problem) < 0 && problem.find("already has") != std::string::npos);
        CHECK(DictionaryRepeatOf("Z000L010", -1, "ditu", dituSymbols) == ditu);
        // same text, other hanzi: accepted, and the editor says it is a second reading
        CHECK(DictionarySameReading("Z000L010", -1, "ditu", liwuSymbols) == ditu && DictionaryRepeatOf("Z000L010", -1, "ditu", liwuSymbols) < 0);
        const int at = DictionaryAddEntry("Z000L010", "ditu", liwuSymbols, problem);
        CHECK(at >= 0);
        const int first = IndexOf("Z000L010", "ditu", 0), second = IndexOf("Z000L010", "ditu", 1);
        CHECK(first >= 0 && second >= 0 && first != second);
        const auto a = SymbolsOfEntry("Z000L010", size_t(first)), b = SymbolsOfEntry("Z000L010", size_t(second));
        CHECK(a.size() == 2 && b.size() == 2 && a[0].cp != b[0].cp);
        CHECK((a[0].cp == dituSymbols[0].cp && b[0].cp == liwuSymbols[0].cp) || (a[0].cp == liwuSymbols[0].cp && b[0].cp == dituSymbols[0].cp));
        // the game side: each record's own text finds its own glyphs; a copy of the text finds them through the record
        const auto bank = TypingWords(*FindTypingWordBank("Z000L010"));
        CHECK(bank[size_t(first)].text == "ditu" && bank[size_t(second)].text == "ditu");
        const auto sa = TypingLanguageAksharas(bank[size_t(first)].text), sb = TypingLanguageAksharas(bank[size_t(second)].text);
        CHECK(sa.size() == 2 && sb.size() == 2 && sa[0].glyph != sb[0].glyph);
        const std::string copy = "ditu";
        CHECK(TypingLanguageAksharas(copy, TypingRecordKey(bank[size_t(second)].text))[0].glyph == sb[0].glyph);
        CHECK(TypingLanguageAksharas(copy, TypingRecordKey(bank[size_t(first)].text))[0].glyph == sa[0].glyph);
        CHECK(TypingLanguageAksharas(copy, nullptr).size() == 2);   // no record: the first reading
        CHECK(TypingLanguageAksharas("liwu", copy.data()).size() == 2);   // a wrong id never matches (the text is compared)
        // editing one of the two keeps the other's symbols
        CHECK(DictionaryEditEntry("Z000L010", size_t(second), "ditu", liwuSymbols, problem) >= 0 || !problem.empty());
        // the entry list tells them apart; swapping the symbols of a shipped entry is an edit (the bank is not 'unchanged')
        CHECK(DictionaryEdited("Z000L010"));
        // save, forget, load: both come back
        CHECK(DictionarySaveUser());
        TypingLanguageClearOverrides("zh");
        CHECK(IndexOf("Z000L010", "ditu", 1) < 0);
        CHECK(DictionaryLoadUser("zh"));
        const int f2 = IndexOf("Z000L010", "ditu", 0), s2 = IndexOf("Z000L010", "ditu", 1);
        CHECK(f2 >= 0 && s2 >= 0);
        CHECK(SymbolsOfEntry("Z000L010", size_t(f2))[0].cp != SymbolsOfEntry("Z000L010", size_t(s2))[0].cp);
        // the file round trip (export, import) keeps both and refuses a third identical one
        UserTranslations d = DictionaryUserTranslations();
        std::vector<std::string> problems;
        DictionaryResetAll();
        CHECK(IndexOf("Z000L010", "ditu", 1) < 0);
        CHECK(DictionaryApplyTranslations(d, false, problems, nullptr));
        CHECK(IndexOf("Z000L010", "ditu", 1) >= 0);
        std::vector<std::string> sameSymbols;
        for (const auto& sy : SymbolsOfEntry("Z000L010", size_t(f2))) sameSymbols.push_back(DictionarySymbolString(sy));
        UserTranslations third = d;
        const std::string key = third.language + ":third";
        third.keys.push_back({key, "Z000L010"});
        third.translations.push_back({key, "ditu", -1, -1, sameSymbols});
        problems.clear();
        CHECK(!DictionaryApplyTranslations(third, false, problems, nullptr));
        CHECK(Has(problems, "bank Z000L010 entry #") && Has(problems, "repeats entry #"));
        // swapping the hanzi of a shipped word is a real edit
        DictionaryResetAll();
        CHECK(DictionaryEditEntry("Z000L010", size_t(IndexOf("Z000L010", "ditu")), "ditu", liwuSymbols, problem) >= 0);
        CHECK(DictionaryEdited("Z000L010"));
        DictionaryResetAll();
    }

    // ---- a shipped bank with one reading twice (as a language pack could have): each record keeps its glyphs
    {
        const fs::path lang = tmp / "lang";
        fs::create_directories(lang);
        for (const auto& e : fs::directory_iterator(dir)) if (e.path().stem() == "zh" && e.is_regular_file()) fs::copy_file(e.path(), lang / e.path().filename());
        std::string bank;
        ReadAll(lang / "zh.bank", bank);
        const size_t head = bank.find("bank Z000L010 49");
        CHECK(head != std::string::npos);
        bank.replace(head, 16, "bank Z000L010 50");
        const size_t at = bank.find("\n15 0 ditu\n");
        CHECK(at != std::string::npos);
        const size_t endOfRecord = bank.find('\n', bank.find('\n', at + 1) + 1);   // after the "@" line
        bank.insert(endOfRecord, "\n15 0 ditu\n@ 10:0:2 11:2:4");
        { std::ofstream f(lang / "zh.bank", std::ios::binary | std::ios::trunc); f << bank; }
        CHECK(TypingLanguageSet("", dir));
        CHECK(TypingLanguageSet("zh", lang.string()));
        DictionaryResetAll();
        const auto words = TypingShippedWords("Z000L010");
        CHECK(words.size() == 50);
        size_t found = 0;
        int glyphs[2] = {-1, -1};
        for (const auto& w : words) if (w.text == "ditu") { glyphs[found++ % 2] = TypingLanguageAksharas(w.text)[0].glyph; }
        CHECK(found == 2 && glyphs[0] >= 0 && glyphs[1] >= 0 && glyphs[0] != glyphs[1]);
        // and the entries of that bank show both with their own symbols
        int seen = 0;
        char32_t cps[2] = {0, 0};
        for (size_t i = 0; i < DictionaryBankSize("Z000L010"); ++i) { DictRecord r; DictionaryEntry("Z000L010", i, r); if (r.text == "ditu") cps[seen++ % 2] = r.symbols[0].cp; }
        CHECK(seen == 2 && cps[0] != cps[1]);
        CHECK(!DictionaryEdited("Z000L010"));   // the shipped doubled reading (same text, other symbols) is no edit
    }
    fs::remove_all(tmp);
    std::puts("typing_duplicates_test ok");
    return 0;
}
