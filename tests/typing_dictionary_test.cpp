// JSON reader / writer, cell <-> Unicode, edits as records by key and the overrides they make, the user's file and shared files.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include "dictionary_support.h"
#include "game/json_mini.h"
#include "game/typing_catalogue.h"
#include "game/typing_dictionary.h"
#include "game/typing_names.h"
#include "game/typing_language.h"
#include "game/typing_keys.h"
#include "game/typing_translations.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static bool ValidUtf8Text(const std::string& s) {
    for (size_t i = 0; i < s.size();) { char32_t cp; const size_t n = NameDecode(s, i, cp); if (!n) return false; i += n; }
    return true;
}
static bool Parses(const char* text) { Json j; std::string e; return JsonParse(text, j, e); }

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    // ---- JSON
    CHECK(Parses("{\"a\": [1, -2, \"x\", true, null, {\"b\": []}]}"));
    CHECK(!Parses("{\"a\": 1.5}") && !Parses("{\"a\": 1e3}") && !Parses("[1,]") && !Parses("{\"a\":1,\"a\":2}") && !Parses("{} x"));
    CHECK(!Parses("\"\\ud800\"") && !Parses("\"\\x\"") && !Parses("\"a\nb\"") && !Parses("01") && !Parses(""));
    {
        std::string deep(40, '['); deep += std::string(40, ']');
        CHECK(!Parses(deep.c_str()));
        Json j; std::string e;
        CHECK(JsonParse("\"\\u00e4\\ud83d\\ude00\\n\"", j, e) && j.string == "\xC3\xA4\xF0\x9F\x98\x80\n");
        Json again;
        CHECK(JsonParse(JsonWrite(j), again, e) && again.string == j.string);
    }
    // ---- hostile files (security review 2026-11-12): hangs and memory bills a small file must not cause
    {
        const auto since = [](std::chrono::steady_clock::time_point t) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); };
        const std::string head = "{\"format\":\"todi18n-translations\",\"version\":1,\"language\":\"en-GB\",\"translations\":";
        // many distinct keys: the duplicate check was quadratic (80000 keys took 15 s, 300000 minutes)
        std::string keys = "{";
        for (int i = 0; i < 200000; ++i) keys += (i ? ",\"k" : "\"k") + std::to_string(i) + "\":0";
        keys += "}";
        auto t0 = std::chrono::steady_clock::now();
        CHECK(Parses(keys.c_str()));
        CHECK(!Parses(("{\"a\":1," + keys.substr(1, keys.size() - 2) + ",\"k77\":1}").c_str()));   // a duplicate is still found
        CHECK(since(t0) < 5.0);
        // too many values
        std::string flood = "[";
        for (size_t i = 0; i < kJsonMaxValues + 10; ++i) flood += i ? ",0" : "0";
        flood += "]";
        CHECK(!Parses(flood.c_str()));
        // a key of 100 KB is quoted in a message cut to a few hundred bytes
        {
            UserTranslations d;
            std::vector<std::string> problems;
            const std::string big(100000, 'B');
            CHECK(!TranslationsFromJson(head + "[{\"key\":\"" + big + "\",\"text\":\"a\"}]}", d, problems));
            CHECK(!problems.empty() && problems[0].size() < 260 && ValidUtf8Text(problems[0]));
            problems.clear();
            DictionaryApplyTranslations(UserTranslations{"en-GB", {}, {{big + ".0001", "a", -1, -1, {}}}}, false, problems, nullptr);
            for (const auto& m : problems) CHECK(m.size() < 260);
            problems.clear();
            CHECK(!TranslationsFromJson(head + "[{\"key\":\"Z000L010.0001\",\"text\":\"a\",\"" + big + "\":1}]}", d, problems));
            CHECK(!problems.empty() && problems[0].size() < 260);
            // a cut never splits a UTF-8 character
            problems.clear();
            std::string wide;
            for (int i = 0; i < 200; ++i) wide += "\xC3\xA4";
            CHECK(!TranslationsFromJson(head + "[{\"key\":\"Z000L010.0001\",\"text\":\"a\",\"" + wide + "\":1}]}", d, problems));
            CHECK(!problems.empty() && ValidUtf8Text(problems[0]));
        }
        // a million bad entries make at most 50 messages
        {
            UserTranslations d;
            std::vector<std::string> problems;
            std::string list = "[";
            for (int i = 0; i < 150000; ++i) list += i ? ",{}" : "{}";
            list += "]";
            t0 = std::chrono::steady_clock::now();
            CHECK(!TranslationsFromJson(head + list + "}", d, problems));
            CHECK(problems.size() <= 51);
            CHECK(since(t0) < 5.0);
        }
    }
    // ---- catalogue: every bank of the built-in English is in exactly one of the nine categories, with the planned counts
    CHECK(TypingLanguageSet("", dir));
    {
        static const size_t kExpected[kDictCategoryCount] = {20, 9, 187, 88, 98, 75, 4, 12, 4};
        size_t total = 0;
        for (int c = 0; c < kDictCategoryCount; ++c) {
            const auto groups = DictCategoryGroups(DictCategory(c));
            CHECK(groups.size() == kExpected[c]);
            total += groups.size();
            for (const auto& g : groups) { DictCategory of; CHECK(DictCategoryOf(g.bank, of) && int(of) == c); }
        }
        CHECK(total == 488 + 9 - 0);
        const auto pools = DictCategoryGroups(DictCategory::Pools);
        CHECK(pools[0].title == "Pool 1" && pools[19].title == "Pool 20" && pools[0].grows);
        const auto quizzes = DictCategoryGroups(DictCategory::Quiz);
        CHECK(quizzes[0].title == "Quiz 1" && !quizzes[0].grows && !quizzes[0].hint.empty());
        CHECK(DictEntryRole(quizzes[0].bank, 0) == "Question" && DictEntryRole(quizzes[0].bank, 2) == "Correct answer 2" && DictEntryRole(quizzes[0].bank, 9) == "Wrong answer 1");
        const auto surveys = DictCategoryGroups(DictCategory::Survey);
        CHECK(DictEntryRole(surveys[0].bank, 0, 0) == "Question");
        CHECK(DictEntryRole(surveys[0].bank, 3, 2) == "Answer 3 (ending weight 2)");
        CHECK(DictEntryRole(surveys[0].bank, 3) == "Answer 3");
        // every other language lists every bank too: what its pack does not ship is the English fallback
        CHECK(TypingLanguageSet("de", dir));
        size_t german = 0;
        for (int c = 0; c < kDictCategoryCount; ++c) german += DictCategoryGroups(DictCategory(c)).size();
        CHECK(german == total);
        CHECK(TypingLanguageSet("", dir));
    }
    // ---- English (built-in): nothing is an edit until the user changes a word
    CHECK(TypingLanguageSet("", dir));
    const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "dict-test";
    std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryInstallHook();
    std::filesystem::remove(DictionaryUserFile(""));
    DictionaryResetAll();
    const TestBanks full = ExportAll();
    CHECK(DictionaryUserTranslations().language == "en-GB" && full.banks.size() >= 491 && full.banks.at("Z000L010").size() == 395);
    CHECK(DictionaryEntryKey("Z000L010", 0) == "Z000L010.0001" && DictionaryEntryKey("SHORT", 2) == "SHORT.0003" && DictionaryEntryKey("Z000L010", 395).empty());
    {
        std::vector<std::string> problems;
        UserTranslations none = DictionaryUserTranslations();
        CHECK(none.translations.empty() && none.keys.empty());
        CHECK(DictionaryApplyTranslations(none, false, problems, nullptr) && !DictionaryEdited("Z000L010"));   // nothing to apply: nothing becomes an edit
        // a record that says what the game says is a translation in English too (the shipped words are all translated, so it is dropped)
        std::string problem;
        DictRecord first;
        CHECK(DictionaryEntry("Z000L010", 0, first) && DictionaryEditEntry("Z000L010", 0, first.text, problem) == 0 && !DictionaryEdited("Z000L010"));
    }
    // edit: change one word, add one (inserted at its measure position), refuse what cannot be stored
    auto makeEdit = [&]() {
        std::string problem;
        CHECK(DictionaryEditEntry("Z000L010", 3, "zzz", problem) >= 0);
        CHECK(DictionaryAddEntry("Z000L010", "A", problem) == 0);     // measure computed (small) -> sorted to the front
    };
    {
        makeEdit();
        const auto* bank = FindTypingWordBank("Z000L010");
        const auto words = TypingWords(*bank);
        CHECK(words.size() == 396 && words[0].text == "A" && words[0].measure == DictionaryMeasure("A"));
        bool found = false;
        for (const auto& w : words) found = found || w.text == "zzz";
        CHECK(found);
        for (size_t i = 1; i < words.size(); ++i) CHECK(words[i - 1].measure <= words[i].measure);
        CHECK(TypingLanguageHasOverride("", "Z000L010"));
        // the records: the edited word by its key, the added one by a key of the user's own
        {
            const UserTranslations mine = DictionaryUserTranslations();
            CHECK(mine.translations.size() == 2 && mine.keys.size() == 1 && mine.keys[0].bank == "Z000L010" && mine.keys[0].name.rfind("en-GB:", 0) == 0);
            bool edited = false, own = false;
            for (const auto& r : mine.translations) { edited |= r.text == "zzz" && r.key.rfind("Z000L010.", 0) == 0; own |= r.text == "A" && r.key == mine.keys[0].name; }
            CHECK(edited && own);
        }
        // save, drop, load again
        CHECK(DictionarySaveUser());
        CHECK(std::filesystem::exists(DictionaryUserFile("")));
        DictionaryResetAll();
        CHECK(TypingWords(*bank).size() == 395);
        CHECK(DictionaryLoadUser(""));
        CHECK(TypingWords(*bank).size() == 396);
        // reset one bank removes the file on the next save
        DictionaryReset("Z000L010");
        CHECK(TypingWords(*bank).size() == 395 && DictionarySaveUser() && !std::filesystem::exists(DictionaryUserFile("")));
        // a corrupt user file: shipped text, false + message, file kept as .bad and not overwritten by the next save
        {
            const std::string path = DictionaryUserFile("");
            { std::ofstream out(path, std::ios::binary); out << "{ not json"; }
            CHECK(!DictionaryLoadUser("") && !DictionaryLoadProblem("").empty());
            CHECK(DictionaryLoadUser("") && !DictionaryLoadProblem("").empty() && DictionaryLoadProblem("de").empty());   // a repeat load (file already moved) keeps the report, other languages see none
            CHECK(!std::filesystem::exists(path) && std::filesystem::exists(path + ".bad"));
            CHECK(TypingWords(*bank).size() == 395);
            makeEdit();
            CHECK(DictionarySaveUser());
            DictionaryResetAll();
            CHECK(DictionaryLoadUser("") && DictionaryLoadProblem("").empty());
            std::filesystem::remove(path + ".bad");
            DictionaryReset("Z000L010");
            CHECK(DictionarySaveUser() && !std::filesystem::exists(path));
            // a file of another language, and an old whole-bank file: not usable, kept aside
            { std::ofstream out(path, std::ios::binary); out << "{\"format\":\"todi18n-translations\",\"version\":1,\"language\":\"de\",\"translations\":[]}"; }
            CHECK(!DictionaryLoadUser("") && std::filesystem::exists(path + ".bad"));
            std::filesystem::remove(path + ".bad");
            { std::ofstream out(path, std::ios::binary); out << "{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":{}}"; }
            CHECK(!DictionaryLoadUser("") && std::filesystem::exists(path + ".bad"));
            std::filesystem::remove(path + ".bad");
        }
        // no save path: edits cannot be written, and the caller is told
        {
            DictionarySetUserPrefix("");
            CHECK(DictionarySaveUser());   // nothing edited, nothing lost
            makeEdit();
            CHECK(!DictionarySaveUser());
            DictionaryResetAll();
            DictionarySetUserPrefix((tmp / "save").string());
        }
    }
    {
        // a file the language cannot take: nothing of it is installed (all or nothing)
        std::vector<std::string> problems;
        UserTranslations bad;
        bad.language = "en-GB";
        bad.translations.push_back({"Z000L020.0001", "caf\xC3\xA9", -1, -1, {}});     // not available in English
        bad.translations.push_back({"ZE04L101.0001", "fine", -1, -1, {}});
        bad.translations.push_back({"NOPE.0001", "x", -1, -1, {}});                  // no such bank: skipped with a warning
        CHECK(!DictionaryApplyTranslations(bad, false, problems, nullptr));
        CHECK(problems.size() >= 2);
        CHECK(!TypingLanguageHasOverride("", "Z000L020") && !TypingLanguageHasOverride("", "ZE04L101"));
        bad.translations.erase(bad.translations.begin());
        problems.clear();
        CHECK(DictionaryApplyTranslations(bad, false, problems, nullptr) && TypingLanguageHasOverride("", "ZE04L101") && !problems.empty() && problems[0].rfind("warning:", 0) == 0);
        DictionaryResetAll();
        // a local key in a bank of a fixed size, a key of a retired name, a file for another language
        UserTranslations fixed;
        fixed.language = "en-GB";
        fixed.keys.push_back({"en-GB:aaaa", "ZE04L101"});
        fixed.translations.push_back({"en-GB:aaaa", "a", -1, -1, {}});
        problems.clear();
        CHECK(!DictionaryApplyTranslations(fixed, false, problems, nullptr));
        UserTranslations other = DictionaryUserTranslations();
        other.language = "de";
        problems.clear();
        CHECK(!DictionaryApplyTranslations(other, false, problems, nullptr));
        UserTranslations d;
        CHECK(!TranslationsFromJson("{\"format\":\"x\",\"version\":1}", d, problems));
        CHECK(!TranslationsFromJson("{\"format\":\"todi18n-translations\",\"version\":2,\"language\":\"de\",\"translations\":[]}", d, problems));
    }
    // ---- the first-letter rule of a quiz is a warning on import, not an error
    {
        const std::string quiz = DictCategoryGroups(DictCategory::Quiz)[0].bank;
        UserTranslations same;
        same.language = "en-GB";
        for (size_t i = 9; i < DictionaryBankSize(quiz); ++i) same.translations.push_back({DictionaryEntryKey(quiz, i), "Zed " + std::to_string(i), -1, -1, {}});
        std::vector<std::string> p2;
        CHECK(DictionaryApplyTranslations(same, false, p2, nullptr));
        CHECK(!p2.empty() && p2[0].rfind("warning:", 0) == 0);
        DictionaryResetAll();
    }
    // ---- symbols (reference-line languages) are in the file, in any kind of bank
    {
        UserTranslations u;
        u.language = "ja";
        u.translations.push_back({"Z000L010.0001", "no", -1, -1, {DictionarySymbolString({0x306E, 0, 2})}});
        const std::string json = TranslationsToJson(u);
        CHECK(json.find("\"symbols\"") != std::string::npos);
        if (const char* keep = std::getenv("TODI18N_KEEP_SYMBOLS")) { std::ofstream out(keep, std::ios::binary | std::ios::trunc); out << json; }
        UserTranslations back;
        std::vector<std::string> problems;
        DictSymbol sy;
        CHECK(TranslationsFromJson(json, back, problems) && back.translations[0].symbols.size() == 1 && DictionaryParseSymbol(back.translations[0].symbols[0], sy) && sy.cp == 0x306E && sy.end == 2);
    }
    // ---- single edits
    {
        std::string problem;
        const size_t before = DictionaryBankSize("Z000L020");
        const int at = DictionaryAddEntry("Z000L020", "qq", problem);
        CHECK(at >= 0 && DictionaryBankSize("Z000L020") == before + 1 && DictionaryEdited("Z000L020"));
        DictRecord r;
        CHECK(DictionaryEntry("Z000L020", size_t(at), r) && r.text == "qq" && r.measure == DictionaryMeasure("qq"));
        const int moved = DictionaryEditEntry("Z000L020", size_t(at), "qqqqqqqq", problem);
        CHECK(moved > at && DictionaryEntry("Z000L020", size_t(moved), r) && r.text == "qqqqqqqq");   // a longer word sorts later
        CHECK(DictionaryEditEntry("Z000L020", size_t(moved), "", problem) < 0 && !problem.empty());
        CHECK(DictionaryAddEntry("ZE04L101", "x", problem) < 0);                                    // fixed bank
        CHECK(DictionaryEditEntry("ZE04L101", 0, "Edited line", problem) == 0 && DictionaryBankSize("ZE04L101") == 4);
        CHECK(DictionaryEntry("ZE04L101", 0, r) && r.text == "Edited line");
        CHECK(DictionaryEditEntry("ZE04L101", 5, "x", problem) < 0);
        // quiz warning: the shipped quizzes are fine; wrong answers that all start with one letter are not
        {
            const std::string quiz = DictCategoryGroups(DictCategory::Quiz)[0].bank;
            CHECK(DictQuizWarning(quiz).empty() && DictQuizWarning("ZE04L101").empty());
            for (size_t i = 9; i < DictionaryBankSize(quiz); ++i) CHECK(DictionaryEditEntry(quiz, i, "Zed " + std::to_string(i), problem) == int(i));
            CHECK(!DictQuizWarning(quiz).empty());
            DictionaryReset(quiz);
            CHECK(DictQuizWarning(quiz).empty());
        }
        DictionaryResetAll();
        CHECK(!DictionaryEdited("Z000L020") && DictionaryBankSize("Z000L020") == before);
    }
    // ---- origin of entries: the user's own words (local keys) vs edited shipped ones
    {
        CHECK(TypingLanguageSet("", dir));
        DictionaryResetAll();
        std::string problem;
        const std::string bank = "Z000L030";
        const size_t shipped = DictionaryBankSize(bank);
        const int added = DictionaryAddEntry(bank, "zzorigin", problem);
        CHECK(added >= 0 && DictionaryDeletable(bank, size_t(added)) && TypingKeyParse(DictionaryEntryKey(bank, size_t(added))).kind == TypingKeyKind::Local);
        // edit a SHIPPED entry while additions exist: must not become deletable
        DictRecord r;
        int victim = -1;
        for (size_t i = 0; i < DictionaryBankSize(bank) && victim < 0; ++i) if (!DictionaryDeletable(bank, i)) victim = int(i);
        CHECK(victim >= 0 && DictionaryEntry(bank, size_t(victim), r));
        const std::string victimKey = DictionaryEntryKey(bank, size_t(victim));
        const int moved = DictionaryEditEntry(bank, size_t(victim), "yyedited", problem);
        CHECK(moved >= 0 && DictionaryEntry(bank, size_t(moved), r) && r.text == "yyedited" && DictionaryEntryKey(bank, size_t(moved)) == victimKey);   // the key stays
        CHECK(!DictionaryDeletable(bank, size_t(moved)));
        CHECK(!DictionaryDeleteEntry(bank, size_t(moved), problem));
        size_t deletable = 0;
        int addedNow = -1;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) if (DictionaryDeletable(bank, i)) { ++deletable; addedNow = int(i); }
        CHECK(deletable == 1 && DictionaryEntry(bank, size_t(addedNow), r) && r.text == "zzorigin");
        // editing the added entry keeps it added and keeps its key; an unrelated reset of another bank keeps this one
        const std::string ownKey = DictionaryEntryKey(bank, size_t(addedNow));
        const int again = DictionaryEditEntry(bank, size_t(addedNow), "zzorigin2", problem);
        CHECK(again >= 0 && DictionaryDeletable(bank, size_t(again)) && DictionaryEntryKey(bank, size_t(again)) == ownKey);
        CHECK(DictionaryAddEntry("Z000L040", "zzother", problem) >= 0);
        DictionaryReset("Z000L040");
        CHECK(DictionaryDeletable(bank, size_t(again)) && !DictionaryDeletable(bank, size_t(moved)));
        // a shipped word cannot be added a second time (duplicates are refused), so an addition never shares a text with a shipped entry
        {
            DictRecord w;
            CHECK(DictionaryEntry(bank, 0, w));
            CHECK(DictionaryAddEntry(bank, w.text, problem) < 0 && DictionaryBankSize(bank) == shipped + 1);
            // a second addition, so the round trips below carry two
            CHECK(DictionaryAddEntry(bank, "zzsecond", problem) >= 0 && DictionaryBankSize(bank) == shipped + 2);
            size_t n = 0;
            for (size_t i = 0; i < DictionaryBankSize(bank); ++i) n += DictionaryDeletable(bank, i);
            CHECK(n == 2);
        }
        // file round trip keeps the distinction (the user's file and an export -> import)
        const std::string json = TranslationsToJson(DictionaryUserTranslations());
        CHECK(json.find("\"keys\"") != std::string::npos);
        UserTranslations back;
        std::vector<std::string> problems;
        CHECK(TranslationsFromJson(json, back, problems) && back.keys.size() == 2 && back.translations.size() == 3);
        DictionaryResetAll();
        CHECK(DictionaryApplyTranslations(back, false, problems, nullptr));
        size_t del = 0;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) del += DictionaryDeletable(bank, i);
        CHECK(del == 2 && TranslationsToJson(DictionaryUserTranslations()) == json);
        // the same through a full export file
        const std::string file = (tmp / "origin.json").string();
        CHECK(DictionaryExportFile(file, problem));
        DictionaryResetAll();
        CHECK(DictionaryImportFile(file, problems, nullptr));
        del = 0;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) del += DictionaryDeletable(bank, i);
        CHECK(del == 2);
        // the user's file reloads with the origin
        CHECK(DictionarySaveUser());
        TypingLanguageClearOverrides("");
        CHECK(DictionaryLoadUser(""));
        del = 0;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) del += DictionaryDeletable(bank, i);
        CHECK(del == 2);
        // deleting a word of your own removes its key and its record; Reset restores the shipped bank, nothing is deletable afterwards
        {
            size_t first = 0;
            while (!DictionaryDeletable(bank, first)) ++first;
            CHECK(DictionaryDeleteEntry(bank, first, problem) && DictionaryBankSize(bank) == shipped + 1 && DictionaryUserTranslations().keys.size() == 1);
        }
        DictionaryReset(bank);
        CHECK(!DictionaryEdited(bank) && DictionaryBankSize(bank) == shipped && !DictionaryDeletable(bank, 0) && DictionaryUserTranslations().translations.empty());
        // a record for a bank that is not a pool: a local key there is refused; a local key nobody defined is a parse error
        {
            UserTranslations f;
            std::vector<std::string> pr;
            CHECK(!TranslationsFromJson("{\"format\":\"todi18n-translations\",\"version\":1,\"language\":\"en-GB\",\"translations\":[{\"key\":\"en-GB:zz\",\"text\":\"a\"}]}", f, pr));
        }
        DictionaryResetAll();
        CHECK(DictionarySaveUser());   // no edits left: removes the file
        CHECK(!std::filesystem::exists(DictionaryUserFile("")));
    }
    // ---- shared files: export, change a word in the file, import
    {
        CHECK(TypingLanguageSet("", dir));
        const std::string file = (tmp / DictionaryFileName()).string();
        std::string problem;
        CHECK(DictionaryFileName() == "todi18n-en-GB.json" && DictionaryExportFile(file, problem));
        std::vector<std::string> problems;
        int banks = 0;
        CHECK(DictionaryImportFile(file, problems, &banks) && banks == 0 && !DictionaryEdited("Z000L010"));   // an export of nothing: no edits
        UserTranslations one;
        one.language = "en-GB";
        one.translations.push_back({"Z000L010.0002", "Qx", -1, -1, {}});          // the second word of pool 1 ("Ay")
        { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << TranslationsToJson(one); }
        const bool imported = DictionaryImportFile(file, problems, &banks);
        for (const auto& p : problems) std::fprintf(stderr, "problem: %s\n", p.c_str());
        CHECK(imported && banks == 1 && DictionaryEdited("Z000L010"));
        bool found = false;
        for (const auto& w : TypingWords(*FindTypingWordBank("Z000L010"))) found = found || w.text == "Qx";
        CHECK(found);
        { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << "{ not json"; }
        problems.clear();
        CHECK(!DictionaryImportFile(file, problems, &banks) && !problems.empty());
        DictionaryResetAll();
    }
    // ---- Placeholder banks (tools/make_placeholder_banks.py): played, but listed as not translated, from the English source
    CHECK(TypingLanguageSet("ru", dir));
    {
        const char* bank = "ZE01L110";
        CHECK(TypingLanguageBankPlaceholder(bank) && !TypingLanguageBank(bank).empty());   // the game plays the pack's stand-in words
        CHECK(!DictionaryShipped(bank) && DictionaryFallback(bank) && DictionaryEntryUntranslated(bank, 0));
        CHECK(DictionaryEntryEnglish(bank, 0) == "Which is a type of fish?");
        CHECK(DictionaryBankProgress(bank).translatedEntries == 0);
        CHECK(!TypingLanguageBankPlaceholder("Z000L010") && DictionaryShipped("Z000L010"));
        CHECK(DictionaryEntryEnglish(bank, 1) == std::string(TypingEnglishWords(bank)[1].text));   // the editor shows the source readable
        std::string problem;
        CHECK(DictionaryEditEntry(bank, 0, DictionaryCellsToText(TypingEnglishWords(bank)[1].text), problem) == 0 && !DictionaryEntryUntranslated(bank, 0) && DictionaryEntryUntranslated(bank, 1));
        DictionaryResetAll();
    }
    // ---- German: letters the language took over are real Unicode, and come back
    CHECK(TypingLanguageSet("de", dir));
    {
        bool umlaut = false;
        for (size_t i = 0; i < DictionaryBankSize("Z000L010"); ++i) {
            DictRecord r;
            CHECK(DictionaryEntry("Z000L010", i, r));
            umlaut = umlaut || r.text.find("\xC3\xA4") != std::string::npos || r.text.find("\xC3\xB6") != std::string::npos || r.text.find("\xC3\xBC") != std::string::npos;
        }
        CHECK(umlaut);
        CHECK(DictionaryUserTranslations().language == "de");
        std::string cells, problem;
        CHECK(DictionaryTextToCells("B\xC3\xA4r", cells, problem) && cells.size() == 3);
        CHECK(DictionaryCellsToText(cells) == "B\xC3\xA4r");
        // '#' is the a-umlaut's cell: typed as itself it is the cell with bit 7 set, drawn as the plain character
        CHECK(DictionaryTextToCells("B#r", cells, problem) && cells.size() == 3 && static_cast<unsigned char>(cells[1]) == ('#' | 0x80));
        CHECK(DictionaryCellsToText(cells) == "B#r" && cells != "B#r");
        CHECK(DictionaryTextToCells("B\xC3\xA4r#1", cells, problem) && DictionaryCellsToText(cells) == "B\xC3\xA4r#1");
        CHECK(!DictionaryTextToCells("\xE6\x97\xA5", cells, problem));
    }
    // ---- every installed language: the cell mapping is lossless, and an edit survives export -> import and the user's file
    for (const auto& info : TypingLanguagesInstalled(dir)) {
        CHECK(TypingLanguageSet(info.code, dir));
        std::filesystem::remove(DictionaryUserFile(info.code));
        DictionaryResetAll();
        CHECK(DictionaryUserTranslations().translations.empty());
        for (const auto& name : DictionaryAllBanks()) {   // shipped text -> Unicode -> cells -> Unicode is the same text
            if (!DictionaryShipped(name)) continue;
            for (size_t i = 0; i < DictionaryBankSize(name); ++i) {
                DictRecord r;
                CHECK(DictionaryEntry(name, i, r));
                std::string cells, problem;
                if (DictionaryTextToCells(r.text, cells, problem)) CHECK(DictionaryCellsToText(cells) == r.text);
            }
        }
        {   // the menu's file path: export file -> import file (size cap, language check), as Configuration Mode does it
            const std::string file = (tmp / DictionaryFileName()).string();
            std::string problem;
            std::vector<std::string> pr;
            int banks = 0;
            CHECK(DictionaryFileName() == "todi18n-" + info.code + ".json");
            CHECK(DictionaryExportFile(file, problem));
            CHECK(std::filesystem::file_size(file) < kDictionaryMaxFileBytes);
            CHECK(DictionaryImportFile(file, pr, &banks) && banks == 0 && !DictionaryEdited("Z000L010"));
            const std::string other = info.code == "de" ? "fr" : "de";   // a file for another language must be refused, nothing changes
            UserTranslations foreign;
            foreign.language = other;
            std::ofstream(file, std::ios::binary | std::ios::trunc) << TranslationsToJson(foreign);
            pr.clear();
            CHECK(!DictionaryImportFile(file, pr, &banks) && !pr.empty());
            CHECK(DictionaryUserTranslations().translations.empty());
            std::filesystem::remove(file);
        }
        // an edited bank survives the same trip: edit, export, reset, import; and the user file (save, reset, load)
        std::string editedBank;
        TestBanks e = ExportAll();
        for (auto& [name, recs] : e.banks) {
            if (name.compare(0, 4, "Z000") != 0 || recs.size() < 2 || recs[0].symbols.empty() != recs[1].symbols.empty() || !DictionaryShipped(name)) continue;
            std::string c0, c1, prob;
            if (!DictionaryTextToCells(recs[0].text, c0, prob) || !DictionaryTextToCells(recs[1].text, c1, prob)) continue;
            DictRecord m;
            m.text = recs[0].text + recs[1].text;                          // two valid words in a row: valid in every script
            for (const auto& sy : recs[0].symbols) m.symbols.push_back(sy);
            for (auto sy : recs[1].symbols) { sy.start += int(c0.size()); sy.end += int(c0.size()); m.symbols.push_back(sy); }
            recs[0] = m;
            editedBank = name;
            break;
        }
        if (!editedBank.empty()) {
            std::vector<std::string> pr;
            TestBanks onlyOne;
            onlyOne.banks[editedBank] = e.banks[editedBank];
            CHECK(ApplyBanks(onlyOne, pr));
            CHECK(DictionaryEdited(editedBank));
            const std::string json2 = TranslationsToJson(DictionaryUserTranslations());
            CHECK(DictionaryUserTranslations().translations.size() == 1);
            CHECK(DictionarySaveUser());
            DictionaryResetAll();
            CHECK(DictionaryUserTranslations().translations.empty() && !DictionaryEdited(editedBank));
            UserTranslations again;
            CHECK(TranslationsFromJson(json2, again, pr));
            CHECK(DictionaryApplyTranslations(again, false, pr, nullptr));
            CHECK(TranslationsToJson(DictionaryUserTranslations()) == json2);
            DictionaryResetAll();
            CHECK(DictionaryLoadUser(info.code));
            CHECK(TranslationsToJson(DictionaryUserTranslations()) == json2);
            DictionaryResetAll();
            std::filesystem::remove(DictionaryUserFile(info.code));
        } else std::fprintf(stderr, "%s: no plain Z000 bank to edit\n", info.code.c_str());
    }
    // ---- English fallback banks (s45): every language lists all banks; a bank its pack does not ship is the English text until edited
    {
        std::vector<std::string> codes = {""};
        for (const auto& info : TypingLanguagesInstalled(dir)) codes.push_back(info.code);
        size_t fewestShipped = 1000, worstBytes = 0;
        double worstLoadMs = 0;
        for (const auto& code : codes) {
            CHECK(TypingLanguageSet(code, dir));
            const std::string where = code.empty() ? "en" : code;
            std::filesystem::remove(DictionaryUserFile(code));
            DictionaryResetAll();
            const TestBanks full0 = ExportAll();
            CHECK(full0.banks.size() >= 497);                                          // all banks of the game, for every language
            size_t shipped = 0, fallback = 0;
            std::vector<std::string> fallbackBanks;
            for (const auto& [name, recs] : full0.banks) {
                CHECK(!recs.empty());
                const bool s = DictionaryShipped(name), f = DictionaryFallback(name);
                CHECK(s != f);                                                         // unedited: shipped XOR fallback
                shipped += s; fallback += f;
                if (f) fallbackBanks.push_back(name);
                const auto progress = DictionaryBankProgress(name);
                CHECK(progress.entries == int(recs.size()) && progress.translated == s && progress.translatedEntries == (s ? progress.entries : 0));
                CHECK(DictionaryEntryUntranslated(name, 0) == f);
                CHECK(DictionaryEntryKey(name, recs.size() - 1).size() > 0 && DictionaryEntryKey(name, recs.size()).empty());
            }
            fewestShipped = std::min(fewestShipped, shipped);
            if (fallback == 0) { const auto all = DictOverallProgress(); CHECK(all.banks == int(full0.banks.size()) && all.translatedBanks == all.banks && DictPercent(all.translatedBanks, all.banks) == 100); }
            if (fallback == 0) continue;
            // pick a fallback bank with a fixed size (a quiz) and one that grows (a pool or special list), if the language has them
            std::string fixedBank, growBank;
            for (const auto& name : fallbackBanks) {
                if (full0.banks.at(name).size() < 2) continue;
                if (DictionaryBankGrows(name)) { if (growBank.empty()) growBank = name; }
                else if (fixedBank.empty()) fixedBank = name;
            }
            CHECK(!fixedBank.empty());
            // the translation: a word of the language (with its symbols) into entry 0
            std::string problem;
            DictRecord source;
            for (const auto& [name, recs] : full0.banks) if (name.compare(0, 4, "Z000") == 0 && DictionaryShipped(name) && recs[0].text != full0.banks.at(fixedBank)[0].text) { source = recs[0]; break; }
            if (source.text.empty()) source = full0.banks.at(fixedBank)[1];
            const int at = DictionaryEditEntry(fixedBank, 0, source.text, source.symbols, problem);
            if (at < 0) std::fprintf(stderr, "%s: edit of %s refused: %s\n", where.c_str(), fixedBank.c_str(), problem.c_str());
            CHECK(at == 0);
            CHECK(DictionaryEdited(fixedBank) && !DictionaryFallback(fixedBank) && !DictionaryShipped(fixedBank));
            CHECK(!DictionaryEntryUntranslated(fixedBank, 0) && DictionaryEntryUntranslated(fixedBank, 1));
            CHECK(DictionaryBankProgress(fixedBank).translated && DictionaryBankProgress(fixedBank).translatedEntries == 1);
            // the untranslated entries are still the English source, readable for the translator
            CHECK(DictionaryEntryEnglish(fixedBank, 1) == TypingEnglishWords(fixedBank)[1].text && DictionaryEntryEnglish(fixedBank, 0).empty());
            // the user's file holds exactly this one record; the game reads the edit where it read the English fallback
            CHECK(DictionarySaveUser());
            {
                const UserTranslations mine = DictionaryUserTranslations();
                CHECK(mine.translations.size() == 1 && mine.translations[0].key == DictionaryEntryKey(fixedBank, 0) && mine.keys.empty());
                const auto words = TypingLanguageBank(fixedBank);
                CHECK(!words.empty() && DictionaryCellsToText(words[0].text) == source.text);
                const auto* wb = FindTypingWordBank(fixedBank);
                CHECK(wb && TypingWords(*wb)[0].text == words[0].text);
            }
            const std::string json1 = TranslationsToJson(DictionaryUserTranslations());
            // export -> import -> export is byte identical with the translated bank in it
            {
                UserTranslations back; std::vector<std::string> pr;
                CHECK(TranslationsFromJson(json1, back, pr) && DictionaryApplyTranslations(back, false, pr, nullptr));
                CHECK(TranslationsToJson(DictionaryUserTranslations()) == json1);
                DictionaryResetAll();
                CHECK(DictionaryApplyTranslations(back, false, pr, nullptr));   // from a clean state: only the translated bank is an edit
                CHECK(TranslationsToJson(DictionaryUserTranslations()) == json1);
            }
            // load from the user file after a restart
            CHECK(DictionarySaveUser());
            DictionaryResetAll();
            CHECK(DictionaryFallback(fixedBank));
            CHECK(DictionaryLoadUser(code));
            CHECK(TranslationsToJson(DictionaryUserTranslations()) == json1);
            {   // the worst user file: every bank edited (what a full translation leaves). Loading it must stay cheap, also on a Pi.
                UserTranslations everything;
                everything.language = DictionaryUserTranslations().language;
                for (const auto& name : fallbackBanks) {   // a real change in each fallback bank: entry 0 takes entry 1's text, plus a word of the language for entry 1
                    DictRecord a, b;
                    if (!DictionaryEntry(name, 0, a) || !DictionaryEntry(name, 1, b)) continue;
                    std::string c, prob;
                    if (!DictionaryTextToCells(a.text, c, prob) || !DictionaryTextToCells(b.text, c, prob)) continue;   // English the script cannot type stays English
                    everything.translations.push_back({DictionaryEntryKey(name, 0), b.text, -1, -1, {}});
                    everything.translations.push_back({DictionaryEntryKey(name, 1), a.text, -1, -1, {}});
                }
                const std::string big = TranslationsToJson(everything);
                const auto t0 = std::chrono::steady_clock::now();
                UserTranslations parsed; std::vector<std::string> pr;
                CHECK(TranslationsFromJson(big, parsed, pr));
                DictionaryResetAll();
                const bool applied = DictionaryApplyTranslations(parsed, true, pr, nullptr);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                if (!applied) for (const auto& m : pr) std::fprintf(stderr, "%s: %s\n", where.c_str(), m.c_str());
                worstLoadMs = std::max(worstLoadMs, ms);
                worstBytes = std::max(worstBytes, big.size());
                CHECK(applied && ms < 3000);
                CHECK(everything.translations.empty() || DictionaryEdited(TypingKeyParse(everything.translations[0].key).bank));
                DictionaryResetAll();
                CHECK(DictionaryLoadUser(code));
            }
            CHECK(TranslationsToJson(DictionaryUserTranslations()) == json1);
            // a record that says what the English says is a translation: the record is what counts, not the letters
            {
                const std::string english = DictionaryCellsToText(TypingEnglishWords(fixedBank)[0].text);
                if (DictionaryEditEntry(fixedBank, 0, english, {}, problem) == 0) {
                    CHECK(!DictionaryEntryUntranslated(fixedBank, 0) && DictionaryBankProgress(fixedBank).translated);
                } else std::fprintf(stderr, "%s: the English text of %s is not typable here: %s\n", where.c_str(), fixedBank.c_str(), problem.c_str());
            }
            // symbol languages: the English letters with symbols over them are a translation
            if (DictionaryHasSymbols() && !source.symbols.empty() && TypingEnglishWords(fixedBank).size() >= 4) {
                DictionaryReset(fixedBank);
                const std::string english = DictionaryCellsToText(TypingEnglishWords(fixedBank)[2].text);
                std::string cells2, prob2;
                CHECK(DictionaryTextToCells(english, cells2, prob2));
                std::vector<DictSymbol> over = {{source.symbols[0].cp, 0, int(cells2.size())}};
                CHECK(DictionaryEditEntry(fixedBank, 2, english, over, problem) == 2);
                CHECK(DictionaryEdited(fixedBank) && !DictionaryEntryUntranslated(fixedBank, 2) && DictionaryBankProgress(fixedBank).translated && DictionaryEntryUntranslated(fixedBank, 3));
                const auto mine = DictionaryUserTranslations();
                CHECK(mine.translations.size() == 1 && mine.translations[0].symbols.size() == 1);
            }
            // Reset returns to the English fallback and the file goes away
            DictionaryReset(fixedBank);
            CHECK(DictionaryFallback(fixedBank) && !DictionaryEdited(fixedBank) && DictionaryEntryUntranslated(fixedBank, 0));
            CHECK(DictionarySaveUser() && !std::filesystem::exists(DictionaryUserFile(code)));
            CHECK(DictionaryUserTranslations().translations.empty());
            // a growing fallback bank: add an entry, delete it again
            if (!growBank.empty() && !DictionaryHasSymbols() && full0.banks.at(growBank)[0].text.size() <= 10) {
                const std::string word = DictionaryCellsToText(TypingEnglishWords(growBank)[0].text);
                std::string cells;
                CHECK(DictionaryTextToCells(word, cells, problem));
                const std::string added = word + word;   // a new text of the same alphabet (valid in every script)
                const int idx = DictionaryAddEntry(growBank, added, problem);
                if (idx < 0) std::fprintf(stderr, "%s: add to %s refused: %s\n", where.c_str(), growBank.c_str(), problem.c_str());
                CHECK(idx >= 0 && DictionaryEdited(growBank) && DictionaryDeletable(growBank, size_t(idx)));
                CHECK(!DictionaryEntryUntranslated(growBank, size_t(idx)) && DictionaryBankProgress(growBank).translated);
                CHECK(DictionaryDeleteEntry(growBank, size_t(idx), problem));
                CHECK(!DictionaryEdited(growBank) && DictionaryFallback(growBank));
            }
            DictionaryResetAll();
        }
        std::fprintf(stderr, "fallback: largest full user file %zu bytes, slowest parse + apply %.0f ms\n", worstBytes, worstLoadMs);
        CHECK(fewestShipped < 497);   // some pack ships only a few banks
    }
    std::filesystem::remove_all(tmp);
    std::puts("typing_dictionary_test ok");
    return 0;
}
