// JSON reader / writer, the dictionary schema, cell <-> Unicode, edits as overrides, the user's file.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include "game/json_mini.h"
#include "game/typing_catalogue.h"
#include "game/typing_dictionary.h"
#include "game/typing_names.h"
#include "game/typing_language.h"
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
        const std::string head = "{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":";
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
        // a bank name of 100 KB is quoted in a message cut to a few hundred bytes
        {
            Dictionary d;
            std::vector<std::string> problems;
            const std::string big(100000, 'B');
            CHECK(DictionaryFromJson(head + "{\"" + big + "\":[\"a\"]}}", d, problems));
            CHECK(DictionaryApply(d, false, problems));
            CHECK(problems.size() == 1);
            CHECK(problems[0].size() < 260 && problems[0].rfind("warning", 0) == 0);
            problems.clear();
            CHECK(!DictionaryFromJson(head + "{\"Z000L010\":[{\"text\":\"a\",\"" + big + "\":1}]}}", d, problems));
            CHECK(!problems.empty() && problems[0].size() < 260);
            // a cut never splits a UTF-8 character
            problems.clear();
            std::string wide;
            for (int i = 0; i < 200; ++i) wide += "\xC3\xA4";
            CHECK(!DictionaryFromJson(head + "{\"Z000L010\":[{\"text\":\"a\",\"" + wide + "\":1}]}}", d, problems));
            CHECK(!problems.empty() && ValidUtf8Text(problems[0]));
        }
        // a million bad entries make at most 50 messages
        {
            Dictionary d;
            std::vector<std::string> problems;
            std::string list = "[";
            for (int i = 0; i < 150000; ++i) list += i ? ",{}" : "{}";
            list += "]";
            t0 = std::chrono::steady_clock::now();
            CHECK(!DictionaryFromJson(head + "{\"Z000L010\":" + list + "}}", d, problems));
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
    // ---- English (built-in): export, schema, an edit
    CHECK(TypingLanguageSet("", dir));
    const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "dict-test";
    std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryInstallHook();
    std::filesystem::remove(DictionaryUserFile(""));
    const Dictionary full = DictionaryExport(false);
    CHECK(full.language == "en-GB" && full.banks.size() >= 491);
    {
        std::vector<std::string> problems;
        Dictionary back;
        CHECK(DictionaryFromJson(DictionaryToJson(full), back, problems));
        CHECK(back.banks.size() == full.banks.size() && back.banks.at("Z000L010").size() == 395);
        CHECK(DictionaryApply(back, false, problems));                // identical: nothing becomes an edit
        CHECK(DictionaryExport(true).banks.empty());
    }
    {
        // edit: change one word, add one (inserted at its measure position), reject a fixed bank with a wrong count
        Dictionary edit;
        edit.language = "en-GB";
        edit.banks["Z000L010"] = full.banks.at("Z000L010");
        edit.banks["Z000L010"][3].text = "zzz";
        edit.banks["Z000L010"].push_back({-1, -1, "A"});    // measure computed (small) -> sorted to the front
        std::vector<std::string> problems;
        CHECK(DictionaryApply(edit, false, problems));
        const auto* bank = FindTypingWordBank("Z000L010");
        const auto words = TypingWords(*bank);
        CHECK(words.size() == 396 && words[0].text == "A" && words[0].measure == DictionaryMeasure("A"));
        bool found = false;
        for (const auto& w : words) found = found || w.text == "zzz";
        CHECK(found);
        for (size_t i = 1; i < words.size(); ++i) CHECK(words[i - 1].measure <= words[i].measure);
        CHECK(TypingLanguageHasOverride("", "Z000L010"));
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
            { std::vector<std::string> pr; CHECK(DictionaryApply(edit, false, pr) && DictionarySaveUser()); }
            DictionaryResetAll();
            CHECK(DictionaryLoadUser("") && DictionaryLoadProblem("").empty());
            std::filesystem::remove(path + ".bad");
            DictionaryReset("Z000L010");
            CHECK(DictionarySaveUser() && !std::filesystem::exists(path));
        }
        // no save path: edits cannot be written, and the caller is told
        {
            DictionarySetUserPrefix("");
            CHECK(DictionarySaveUser());   // nothing edited, nothing lost
            std::vector<std::string> pr;
            CHECK(DictionaryApply(edit, false, pr) && !DictionarySaveUser());
            DictionaryResetAll();
            DictionarySetUserPrefix((tmp / "save").string());
        }
    }
    {
        Dictionary bad;
        bad.language = "en-GB";
        bad.banks["ZE04L101"] = {{-1, -1, "only one"}};            // story banks have exactly 4
        bad.banks["Z000L020"] = {{-1, -1, "caf\xC3\xA9"}};         // not available in English
        bad.banks["NOPE"] = {{-1, -1, "x"}};
        std::vector<std::string> problems;
        CHECK(!DictionaryApply(bad, false, problems));
        CHECK(problems.size() >= 3);
        CHECK(!TypingLanguageHasOverride("", "Z000L020") && !TypingLanguageHasOverride("", "ZE04L101"));
        Dictionary other = full;
        other.language = "de";
        problems.clear();
        CHECK(!DictionaryApply(other, false, problems));
        Dictionary d;
        CHECK(!DictionaryFromJson("{\"format\":\"x\",\"version\":1}", d, problems));
        CHECK(!DictionaryFromJson("{\"format\":\"todi18n-dictionary\",\"version\":2,\"language\":\"de\",\"banks\":{}}", d, problems));
    }
    // ---- explicit roles in the file
    {
        const std::string quiz = DictCategoryGroups(DictCategory::Quiz)[0].bank, survey = DictCategoryGroups(DictCategory::Survey)[0].bank;
        const std::string text = DictionaryToJson(full);
        CHECK(text.find("\"correct\"") != std::string::npos && text.find("\"wrong\"") != std::string::npos);
        CHECK(text.find("\"weight\"") != std::string::npos && text.find("\"flags\"") == std::string::npos);
        std::vector<std::string> problems;
        Dictionary back;
        CHECK(DictionaryFromJson(text, back, problems));
        CHECK(back.banks.at(quiz).size() == 19 && back.banks.at(survey).size() == 4);
        for (size_t i = 1; i < 4; ++i) CHECK(back.banks.at(survey)[i].flags == full.banks.at(survey)[i].flags);
        auto parse = [&](const std::string& banks) {
            std::vector<std::string> p; Dictionary d;
            const bool ok = DictionaryFromJson("{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":{" + banks + "}}", d, p);
            return std::make_pair(ok, p);
        };
        auto answers = [](int n, const char* prefix) { std::string out; for (int i = 0; i < n; ++i) out += std::string(i ? "," : "") + "\"" + prefix + char('a' + i) + "\""; return out; };
        const std::string q = "\"" + quiz + "\":{\"question\":\"Q?\",\"correct\":[" + answers(8, "c") + "],\"wrong\":[" + answers(10, "w") + "]}";
        CHECK(parse(q).first);
        CHECK(!parse("\"" + quiz + "\":{\"question\":\"Q?\",\"correct\":[" + answers(7, "c") + "],\"wrong\":[" + answers(10, "w") + "]}").first);   // 7 correct
        CHECK(!parse("\"" + quiz + "\":{\"question\":\"Q?\",\"correct\":[" + answers(8, "c") + "]}").first);                                        // no wrong list
        CHECK(!parse("\"" + quiz + "\":[\"a\"]").first);                                                                                          // a plain list
        CHECK(!parse("\"" + quiz + "\":{\"question\":\"Q?\",\"extra\":1,\"correct\":[" + answers(8, "c") + "],\"wrong\":[\"x\"]}").first);
        CHECK(!parse("\"Z000L010\":[{\"text\":\"a\",\"flags\":1}]").first);                                                                    // flags are gone
        CHECK(!parse("\"Z000L010\":[{\"text\":\"a\",\"weight\":1}]").first);                                                                   // weight only on survey answers
        const std::string sv = "\"" + survey + "\":{\"question\":\"Q\",\"answers\":[";
        CHECK(parse(sv + "{\"text\":\"a\",\"weight\":0},{\"text\":\"b\",\"weight\":1},{\"text\":\"c\",\"weight\":2}]}").first);
        CHECK(!parse(sv + "{\"text\":\"a\",\"weight\":0},{\"text\":\"b\",\"weight\":1},{\"text\":\"c\",\"weight\":3}]}").first);        // weight 3
        CHECK(!parse(sv + "{\"text\":\"a\",\"weight\":0},{\"text\":\"b\"},{\"text\":\"c\",\"weight\":2}]}").first);                       // no weight
        CHECK(!parse(sv + "{\"text\":\"a\",\"weight\":0},{\"text\":\"b\",\"weight\":1}]}").first);                                            // 2 answers
        // the first-letter rule is a warning on import, not an error
        Dictionary same;
        std::vector<std::string> p2;
        CHECK(DictionaryFromJson("{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":{" +
            std::string("\"") + quiz + "\":{\"question\":\"Q?\",\"correct\":[" + answers(8, "c") + "],\"wrong\":[" + answers(10, "c") + "]}}}", same, p2));
        p2.clear();
        CHECK(DictionaryApply(same, false, p2));
        CHECK(!p2.empty() && p2[0].rfind("warning:", 0) == 0);
        DictionaryResetAll();
    }
    // ---- symbols (reference-line languages) survive the file, in any kind of bank
    {
        Dictionary d;
        d.language = "ja";
        DictRecord r;
        r.text = "no";
        r.symbols = {{0x306E, 0, 2}};
        d.banks["Z000L010"] = {r};
        std::string json = DictionaryToJson(d);
        CHECK(json.find("\"symbols\"") != std::string::npos);
        if (const char* keep = std::getenv("TODI18N_KEEP_SYMBOLS")) { std::ofstream out(keep, std::ios::binary | std::ios::trunc); out << json; }
        Dictionary back;
        std::vector<std::string> problems;
        CHECK(DictionaryFromJson(json, back, problems) && back.banks.at("Z000L010")[0].symbols.size() == 1);
        CHECK(back.banks.at("Z000L010")[0].symbols[0].cp == 0x306E && back.banks.at("Z000L010")[0].symbols[0].end == 2);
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
    // ---- origin of entries: added vs edited (s34)
    {
        CHECK(TypingLanguageSet("", dir));
        DictionaryResetAll();
        std::string problem;
        const std::string bank = "Z000L030";
        const size_t shipped = DictionaryBankSize(bank);
        const int added = DictionaryAddEntry(bank, "zzorigin", problem);
        CHECK(added >= 0 && DictionaryDeletable(bank, size_t(added)));
        // edit a SHIPPED entry while additions exist: must not become deletable (was the bug)
        DictRecord r;
        int victim = -1;
        for (size_t i = 0; i < DictionaryBankSize(bank) && victim < 0; ++i) if (!DictionaryDeletable(bank, i)) victim = int(i);
        CHECK(victim >= 0 && DictionaryEntry(bank, size_t(victim), r));
        const int moved = DictionaryEditEntry(bank, size_t(victim), "yyedited", problem);
        CHECK(moved >= 0 && DictionaryEntry(bank, size_t(moved), r) && r.text == "yyedited");
        CHECK(!DictionaryDeletable(bank, size_t(moved)));
        CHECK(!DictionaryDeleteEntry(bank, size_t(moved), problem));
        size_t deletable = 0;
        int addedNow = -1;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) if (DictionaryDeletable(bank, i)) { ++deletable; addedNow = int(i); }
        CHECK(deletable == 1 && DictionaryEntry(bank, size_t(addedNow), r) && r.text == "zzorigin");
        // editing the added entry keeps it added; an unrelated reset of another bank keeps the flags of this one
        const int again = DictionaryEditEntry(bank, size_t(addedNow), "zzorigin2", problem);
        CHECK(again >= 0 && DictionaryDeletable(bank, size_t(again)));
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
        const std::string json = DictionaryToJson(DictionaryExport(true));
        CHECK(json.find("\"added\": true") != std::string::npos || json.find("\"added\":true") != std::string::npos);
        Dictionary back;
        std::vector<std::string> problems;
        CHECK(DictionaryFromJson(json, back, problems));
        size_t marked = 0;
        for (const auto& rec : back.banks.at(bank)) marked += rec.added == 1;
        CHECK(marked == 2);
        DictionaryResetAll();
        CHECK(DictionaryApply(back, false, problems));
        size_t del = 0;
        for (size_t i = 0; i < DictionaryBankSize(bank); ++i) del += DictionaryDeletable(bank, i);
        CHECK(del == 2 && DictionaryToJson(DictionaryExport(true)) == json);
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
        // Reset restores the shipped bank; nothing is deletable afterwards
        DictionaryReset(bank);
        CHECK(!DictionaryEdited(bank) && DictionaryBankSize(bank) == shipped && !DictionaryDeletable(bank, 0));
        // an old file (no "added" keys) is read by the old rule
        {
            Dictionary old;
            old.language = "en-GB";
            auto& list = old.banks[bank];
            for (const auto& w : TypingShippedWords(bank)) list.push_back({-1, -1, DictionaryCellsToText(w.text), {}, -1});
            list.push_back({-1, -1, "zzlegacy", {}, -1});
            list[3].text = "xxlegacyedit";
            std::vector<std::string> pr;
            CHECK(DictionaryApply(old, false, pr));
            size_t cnt = 0;
            for (size_t i = 0; i < DictionaryBankSize(bank); ++i) if (DictionaryDeletable(bank, i)) { ++cnt; }
            CHECK(cnt == 2);   // old rule: the edited text counts as an addition too (ambiguous in old files)
            DictionaryReset(bank);
        }
        // "added" in a bank with a fixed size is refused; a non-boolean is a parse error
        {
            const char* fixed = "{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":{\"ZE04L101\":[{\"text\":\"a\",\"added\":true},\"b\",\"c\",\"d\"]}}";
            Dictionary f;
            std::vector<std::string> pr;
            CHECK(DictionaryFromJson(fixed, f, pr) && !DictionaryApply(f, false, pr));
            const char* bad = "{\"format\":\"todi18n-dictionary\",\"version\":1,\"language\":\"en-GB\",\"banks\":{\"Z000L030\":[{\"text\":\"a\",\"added\":1}]}}";
            pr.clear();
            CHECK(!DictionaryFromJson(bad, f, pr));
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
        if (const char* keep = std::getenv("TODI18N_KEEP_EXPORT")) std::filesystem::copy_file(file, keep, std::filesystem::copy_options::overwrite_existing);   // for tools/make_dictionary_schema.py --check
        std::vector<std::string> problems;
        int banks = 0;
        CHECK(DictionaryImportFile(file, problems, &banks) && banks >= 491 && DictionaryExport(true).banks.empty());   // unchanged: no edits
        std::string text;
        { std::ifstream in(file, std::ios::binary); std::ostringstream o; o << in.rdbuf(); text = o.str(); }
        const size_t at = text.find("\"text\": \"Ay\"");
        CHECK(at != std::string::npos);
        text.replace(at, 12, "\"text\": \"Qx\"");
        { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << text; }
        const bool imported = DictionaryImportFile(file, problems, &banks);
        for (const auto& p : problems) std::fprintf(stderr, "problem: %s\n", p.c_str());
        CHECK(imported && DictionaryEdited("Z000L010"));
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
        const Dictionary ru = DictionaryExport(false);
        CHECK(std::find(ru.fallback.begin(), ru.fallback.end(), bank) != ru.fallback.end());
        CHECK(ru.banks.at(bank).at(0).text == "Which is a type of fish?");
    }
    // ---- German: letters the language took over are real Unicode in the file, and come back
    CHECK(TypingLanguageSet("de", dir));
    {
        const Dictionary de = DictionaryExport(false);
        CHECK(de.language == "de");
        bool umlaut = false;
        for (const auto& r : de.banks.at("Z000L010")) umlaut = umlaut || r.text.find("\xC3\xA4") != std::string::npos || r.text.find("\xC3\xB6") != std::string::npos || r.text.find("\xC3\xBC") != std::string::npos;
        CHECK(umlaut);
        std::string cells, problem;
        CHECK(DictionaryTextToCells("B\xC3\xA4r", cells, problem) && cells.size() == 3);
        CHECK(DictionaryCellsToText(cells) == "B\xC3\xA4r");
        CHECK(!DictionaryTextToCells("B#r", cells, problem));        // '#' is the a-umlaut's cell, not typable as itself
        CHECK(!DictionaryTextToCells("\xE6\x97\xA5", cells, problem));
    }
    // ---- every installed language: export -> JSON -> import changes nothing (the cell mapping is lossless)
    for (const auto& info : TypingLanguagesInstalled(dir)) {
        CHECK(TypingLanguageSet(info.code, dir));
        std::filesystem::remove(DictionaryUserFile(info.code));
        DictionaryResetAll();
        const Dictionary d = DictionaryExport(false);
        std::vector<std::string> problems;
        Dictionary back;
        const std::string json = DictionaryToJson(d);
        if (const char* keep = std::getenv("TODI18N_KEEP_DIR")) { std::ofstream out(std::string(keep) + "/todi18n-" + info.code + ".json", std::ios::binary | std::ios::trunc); out << json; }   // for tools/make_dictionary_schema.py --check
        CHECK(DictionaryFromJson(json, back, problems));
        const bool ok = DictionaryApply(back, false, problems);
        if (!ok) { std::fprintf(stderr, "%s:", info.code.c_str()); for (const auto& p : problems) std::fprintf(stderr, " [%s]", p.c_str()); std::fprintf(stderr, "\n"); }
        CHECK(ok);
        if (!DictionaryExport(true).banks.empty()) {
            std::fprintf(stderr, "%s: round trip left edits in:", info.code.c_str());
            for (const auto& [name, _] : DictionaryExport(true).banks) std::fprintf(stderr, " %s", name.c_str());
            std::fprintf(stderr, "\n");
        }
        CHECK(DictionaryExport(true).banks.empty());
        CHECK(DictionaryToJson(DictionaryExport(false)) == json);      // export -> import -> export is byte-identical
        {   // the menu's file path: export file -> import file (size cap, language check), as Configuration Mode does it
            const std::string file = (tmp / DictionaryFileName()).string();
            std::string problem;
            std::vector<std::string> pr;
            int banks = 0;
            CHECK(DictionaryFileName() == "todi18n-" + info.code + ".json");
            CHECK(DictionaryExportFile(file, problem));
            CHECK(std::filesystem::file_size(file) < kDictionaryMaxFileBytes);
            CHECK(DictionaryImportFile(file, pr, &banks));
            CHECK(banks == int(d.banks.size()));
            CHECK(DictionaryExport(true).banks.empty());
            const std::string other = info.code == "de" ? "fr" : "de";   // a file for another language must be refused, nothing changes
            std::string text = json;
            const size_t at = text.find("\"language\"");
            const size_t q1 = text.find('"', text.find(':', at) + 1), q2 = text.find('"', q1 + 1);
            text.replace(q1 + 1, q2 - q1 - 1, other);
            std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
            pr.clear();
            CHECK(!DictionaryImportFile(file, pr, &banks) && !pr.empty());
            CHECK(DictionaryExport(true).banks.empty());
            std::filesystem::remove(file);
        }
        // an edited bank survives the same trip: edit, export, reset, import, export; and the user file (save, reset, load)
        std::string editedBank;
        Dictionary e = DictionaryExport(false);
        for (auto& [name, recs] : e.banks) {
            if (name.compare(0, 4, "Z000") != 0 || recs.size() < 2 || recs[0].symbols.empty() != recs[1].symbols.empty()) continue;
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
            CHECK(DictionaryApply(e, false, pr));
            CHECK(DictionaryEdited(editedBank));
            const std::string json2 = DictionaryToJson(DictionaryExport(false));
            CHECK(json2 != json);
            CHECK(DictionarySaveUser());
            DictionaryResetAll();
            CHECK(DictionaryToJson(DictionaryExport(false)) == json);
            Dictionary again;
            CHECK(DictionaryFromJson(json2, again, pr));
            CHECK(DictionaryApply(again, false, pr));
            CHECK(DictionaryToJson(DictionaryExport(false)) == json2);
            DictionaryResetAll();
            CHECK(DictionaryLoadUser(info.code));
            CHECK(DictionaryToJson(DictionaryExport(false)) == json2);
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
            const Dictionary full0 = DictionaryExport(false);
            CHECK(full0.banks.size() >= 497);                                          // all banks of the game, for every language
            size_t shipped = 0, fallback = 0;
            for (const auto& [name, recs] : full0.banks) {
                CHECK(!recs.empty());
                const bool s = DictionaryShipped(name), f = DictionaryFallback(name);
                CHECK(s != f);                                                         // unedited: shipped XOR fallback
                shipped += s; fallback += f;
                const auto progress = DictionaryBankProgress(name);
                CHECK(progress.entries == int(recs.size()) && progress.translated == s && progress.translatedEntries == (s ? progress.entries : 0));
                CHECK(DictionaryEntryUntranslated(name, 0) == f);
            }
            CHECK(full0.fallback.size() == fallback);
            fewestShipped = std::min(fewestShipped, shipped);
            const std::string json0 = DictionaryToJson(full0);
            CHECK((json0.find("\"fallback\"") != std::string::npos) == (fallback > 0));
            CHECK(json0.size() < kDictionaryMaxFileBytes / 2);                         // memory / file size stay far below the import cap
            if (fallback == 0) { const auto all = DictOverallProgress(); CHECK(all.banks == int(full0.banks.size()) && all.translatedBanks == all.banks && DictPercent(all.translatedBanks, all.banks) == 100); }
            // an export of an untouched file, imported, is no edit and leaves no user file; an old export without the marker the same
            {
                Dictionary back, old;
                std::vector<std::string> pr;
                CHECK(DictionaryFromJson(json0, back, pr) && back.fallback == full0.fallback);
                CHECK(DictionaryApply(back, false, pr) && DictionaryExport(true).banks.empty() && DictionarySaveUser() && !std::filesystem::exists(DictionaryUserFile(code)));
                old = back;   // an export of the version before the fallback marker: the script's letters, no marker, no "english" flags
                for (const auto& name : old.fallback) for (auto& r : old.banks.at(name)) r.text = DictionaryCellsToText(r.text);
                old.fallback.clear();
                std::string oldJson = DictionaryToJson(old);
                CHECK(oldJson.find("\"fallback\"") == std::string::npos);
                CHECK(DictionaryFromJson(oldJson, old, pr) && DictionaryApply(old, false, pr) && DictionaryExport(true).banks.empty());
                CHECK(DictionaryToJson(DictionaryExport(false)) == json0);
                CHECK(!DictionaryFromJson(json0.substr(0, json0.find("\"banks\"")) + "\"fallback\": 5, \"banks\": {}}", old, pr));
            }
            if (fallback == 0) continue;
            // pick a fallback bank with a fixed size (a quiz) and one that grows (a pool or special list), if the language has them
            std::string fixedBank, growBank;
            for (const auto& name : full0.fallback) {
                if (full0.banks.at(name).size() < 2) continue;
                if (DictionaryBankGrows(name)) { if (growBank.empty()) growBank = name; }
                else if (fixedBank.empty()) fixedBank = name;
            }
            CHECK(!fixedBank.empty());
            // the translation: entry 1's text (a text valid in this language) into entry 0, plus, for the symbol languages, symbols from a pool word
            std::string problem;
            DictRecord source;                                                        // a word of the language (with its symbols)
            for (const auto& [name, recs] : full0.banks) if (name.compare(0, 4, "Z000") == 0 && DictionaryShipped(name) && recs[0].text != full0.banks.at(fixedBank)[0].text) { source = recs[0]; break; }
            if (source.text.empty()) source = full0.banks.at(fixedBank)[1];
            const int at = DictionaryEditEntry(fixedBank, 0, source.text, source.symbols, problem);
            if (at < 0) std::fprintf(stderr, "%s: edit of %s refused: %s\n", where.c_str(), fixedBank.c_str(), problem.c_str());
            CHECK(at == 0);
            CHECK(DictionaryEdited(fixedBank) && !DictionaryFallback(fixedBank) && !DictionaryShipped(fixedBank));
            CHECK(!DictionaryEntryUntranslated(fixedBank, 0) && DictionaryEntryUntranslated(fixedBank, 1));
            CHECK(DictionaryBankProgress(fixedBank).translated && DictionaryBankProgress(fixedBank).translatedEntries == 1);
            const Dictionary now = DictionaryExport(false);
            CHECK(now.fallback.size() + 1 == fallback && now.banks.at(fixedBank)[0].text == source.text);
            // the untranslated entries are exported as their English source (readable for the translator), flagged inside an edited bank
            CHECK(now.banks.at(fixedBank)[0].english == -1 && now.banks.at(fixedBank)[1].english == 1);
            CHECK(now.banks.at(fixedBank)[1].text == TypingEnglishWords(fixedBank)[1].text && full0.banks.at(fixedBank)[1].text == TypingEnglishWords(fixedBank)[1].text);
            CHECK(full0.banks.at(fixedBank)[0].english == -1);   // in a fallback bank every entry is English: the "fallback" list says so, no flag per entry
            // the user file holds exactly this bank; the game reads the edit where it read the English fallback
            CHECK(DictionarySaveUser());
            const Dictionary mine = DictionaryExport(true);
            CHECK(mine.banks.size() == 1 && mine.banks.count(fixedBank) && mine.fallback.empty());
            {
                const auto words = TypingLanguageBank(fixedBank);
                CHECK(!words.empty() && DictionaryCellsToText(words[0].text) == source.text);
                const auto* wb = FindTypingWordBank(fixedBank);
                CHECK(wb && TypingWords(*wb)[0].text == words[0].text);
            }
            // export -> import -> export is byte identical with the translated bank in it
            const std::string json1 = DictionaryToJson(now);
            CHECK(json1 != json0 && json1.find(fixedBank) != std::string::npos);
            {
                Dictionary back; std::vector<std::string> pr;
                CHECK(DictionaryFromJson(json1, back, pr) && DictionaryApply(back, false, pr));
                CHECK(DictionaryToJson(DictionaryExport(false)) == json1);
                DictionaryResetAll();
                CHECK(DictionaryFromJson(json1, back, pr) && DictionaryApply(back, false, pr));   // from a clean state: only the translated bank is an edit
                const Dictionary e = DictionaryExport(true);
                CHECK(e.banks.size() == 1 && e.banks.count(fixedBank));
                CHECK(DictionaryToJson(DictionaryExport(false)) == json1);
            }
            // load from the user file after a restart
            CHECK(DictionarySaveUser());
            DictionaryResetAll();
            CHECK(DictionaryFallback(fixedBank));
            CHECK(DictionaryLoadUser(code));
            {   // the worst user file: every bank edited (what a full translation leaves). Loading it must stay cheap, also on a Pi.
                Dictionary everything = DictionaryExport(false);
                // (the "fallback" list stays: the swapped English texts are read as English; the content decides that these banks are edits)
                for (auto& [name, recs] : everything.banks) if (DictionaryFallback(name) && recs.size() > 1) std::swap(recs[0].text, recs[1].text);   // a real change in each fallback bank
                const std::string big = DictionaryToJson(everything);
                const auto t0 = std::chrono::steady_clock::now();
                Dictionary parsed; std::vector<std::string> pr;
                CHECK(DictionaryFromJson(big, parsed, pr));
                const bool applied = DictionaryApply(parsed, false, pr);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                if (!applied) for (const auto& m : pr) std::fprintf(stderr, "%s: %s\n", where.c_str(), m.c_str());
                worstLoadMs = std::max(worstLoadMs, ms);
                worstBytes = std::max(worstBytes, big.size());
                CHECK(applied && ms < 3000);
                DictionaryResetAll();
                CHECK(DictionaryLoadUser(code));
            }
            CHECK(DictionaryToJson(DictionaryExport(false)) == json1);
            // a marker that lies: the bank is listed as fallback but its text changed - the content decides; and an edit back to the English text is no edit
            {
                Dictionary lie = DictionaryExport(false);
                lie.fallback.push_back(fixedBank);
                std::vector<std::string> pr;
                CHECK(DictionaryApply(lie, false, pr) && DictionaryEdited(fixedBank));
                // editing the entry back to the English text: by letters the bank is the English text again (untranslated, 0 %), even if the
                // entry keeps the measure of the translated text (then the bank still is a user edit that Reset removes)
                CHECK(DictionaryEditEntry(fixedBank, 0, DictionaryCellsToText(TypingEnglishWords(fixedBank)[0].text), {}, problem) == 0);
                CHECK(DictionaryEntryUntranslated(fixedBank, 0) && (!DictionaryBankProgress(fixedBank).translated || DictionaryHasSymbols()));
            }
            // symbol languages: the English letters with symbols over them are a translation (Same() used to see "no change" because the pack has no symbols for English text)
            if (DictionaryHasSymbols() && !source.symbols.empty() && TypingEnglishWords(fixedBank).size() >= 4) {
                DictionaryReset(fixedBank);
                const std::string english = DictionaryCellsToText(TypingEnglishWords(fixedBank)[2].text);
                std::string cells2, prob2;
                CHECK(DictionaryTextToCells(english, cells2, prob2));
                std::vector<DictSymbol> over = {{source.symbols[0].cp, 0, int(cells2.size())}};
                CHECK(DictionaryEditEntry(fixedBank, 2, english, over, problem) == 2);
                CHECK(DictionaryEdited(fixedBank) && !DictionaryEntryUntranslated(fixedBank, 2) && DictionaryBankProgress(fixedBank).translated);
                const Dictionary sym = DictionaryExport(true);
                CHECK(sym.banks.at(fixedBank)[2].symbols.size() == 1 && sym.banks.at(fixedBank)[2].english == -1 && sym.banks.at(fixedBank)[3].english == 1);
            }
            // Reset returns to the English fallback and the file goes away
            DictionaryReset(fixedBank);
            CHECK(DictionaryFallback(fixedBank) && !DictionaryEdited(fixedBank) && DictionaryEntryUntranslated(fixedBank, 0));
            CHECK(DictionarySaveUser() && !std::filesystem::exists(DictionaryUserFile(code)));
            CHECK(DictionaryToJson(DictionaryExport(false)) == json0);
            // a growing fallback bank: add an entry, delete it again
            if (!growBank.empty() && !DictionaryHasSymbols() && full0.banks.at(growBank)[0].text.size() <= 10) {
                const std::string word = DictionaryCellsToText(full0.banks.at(growBank)[0].text);   // (an untranslated entry is exported as its English source)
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
