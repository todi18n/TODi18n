// The user's translations by key: the file, and resolving a bank of the active language from the pack's words and the records.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "game/typing_keys.h"
#include "game/typing_translations.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static bool Parses(const std::string& json) { UserTranslations t; std::vector<std::string> p; return TranslationsFromJson(json, t, p); }
static const char* kHead = "{\"format\":\"todi18n-translations\",\"version\":1,\"language\":\"de\",";

static size_t IndexOf(const ResolvedBank& r, const std::string& key) {
    for (size_t i = 0; i < r.keys.size(); ++i) if (r.keys[i] == key) return i;
    return size_t(-1);
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";

    // ---- the file
    UserTranslations t;
    t.language = "de";
    t.keys.push_back({"de:7f3a", "SHORT"});
    t.translations.push_back({"SHORT.0014", "F1", 13, -1, {}});
    t.translations.push_back({"de.Z000L010.0003", "Ja", -1, 2, {}});
    t.translations.push_back({"de:7f3a", "Glotze", 24, -1, {"G:0:1", "l:1:2"}});
    const std::string json = TranslationsToJson(t);
    UserTranslations back;
    std::vector<std::string> problems;
    CHECK(TranslationsFromJson(json, back, problems) && back.language == "de" && back.keys.size() == 1 && back.translations.size() == 3);
    CHECK(back.translations[0].key == "SHORT.0014" && back.translations[0].measure == 13 && back.translations[1].flags == 2 && back.translations[2].symbols.size() == 2);
    CHECK(TranslationsToJson(back) == json);
    const std::string head = kHead;
    CHECK(Parses(head + "\"translations\":[]}"));
    CHECK(!Parses("{}") && !Parses(head + "\"translations\":{}}") && !Parses(head + "\"translations\":[],\"extra\":1}"));
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"SHORT.0001\",\"text\":\"\"}]}"));                                              // empty text
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"short\",\"text\":\"a\"}]}"));                                                 // not a key name
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"SHORT.0001\",\"text\":\"a\"},{\"key\":\"SHORT.0001\",\"text\":\"b\"}]}"));        // key twice
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"fr.Z000L010.0001\",\"text\":\"a\"}]}"));                                       // another language's pack key
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"de:aa\",\"text\":\"a\"}]}"));                                                 // local key not defined
    CHECK(!Parses(head + "\"keys\":[{\"name\":\"fr:aa\",\"bank\":\"SHORT\"}],\"translations\":[{\"key\":\"fr:aa\",\"text\":\"a\"}]}")); // local key of another language
    CHECK(!Parses(head + "\"keys\":[{\"name\":\"de:aa\",\"bank\":\"SHORT\"}],\"translations\":[]}"));                                 // defined, never used
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"SHORT.0001\",\"text\":\"a\",\"symbols\":[\"x\"]}]}"));                          // bad symbol
    CHECK(!Parses(head + "\"translations\":[{\"key\":\"SHORT.0001\",\"text\":\"a\",\"measure\":-1}]}"));

    TypingKeys keys;
    std::string problem;
    CHECK(keys.LoadRegistry(dir, problem));

    // ---- built-in English: every word is the game's own
    {
        CHECK(TypingLanguageSet("en", dir));
        ResolvedBank r;
        problems.clear();
        CHECK(ResolveBank("SHORT", {}, keys, r, problems) && r.records.size() == 41 && r.keys[0] == "SHORT.0001" && r.translated[0] && r.translated[40]);
        UserTranslations u;
        u.language = "en-GB";
        u.translations.push_back({"SHORT.0002", "Yo", -1, -1, {}});
        CHECK(ResolveBank("SHORT", u, keys, r, problems) && r.records.size() == 41 && r.records[1].text == "Yo");
        CHECK(!ResolveBank("NO_SUCH", {}, keys, r, problems));
    }

    // ---- German: a pack that ships the bank, fixed and pool
    CHECK(TypingLanguageSet("de", dir) && keys.LoadPack(dir, "de", problem));
    {
        ResolvedBank r;
        problems.clear();
        CHECK(ResolveBank("ZE01L101", {}, keys, r, problems));
        const auto shipped = TypingShippedWords("ZE01L101");
        CHECK(r.records.size() == shipped.size() && r.keys[0] == "ZE01L101.0001" && r.translated[0] && r.records[3].text == shipped[3].text);
        UserTranslations u;
        u.language = "de";
        u.translations.push_back({"ZE01L101.0004", "Fertig", -1, -1, {}});
        CHECK(ResolveBank("ZE01L101", u, keys, r, problems) && r.records.size() == shipped.size() && r.records[3].text == "Fertig" && r.records[3].flags == shipped[3].flags);
        CHECK(r.records[2].text == shipped[2].text);

        // a pool: the pack's words with the pack's keys, an edit by key moves the word by its measure, a local key adds one
        const auto words = TypingShippedWords("Z000L010");
        CHECK(ResolveBank("Z000L010", {}, keys, r, problems) && r.records.size() == words.size() && r.keys[0] == "de.Z000L010.0001");
        u.translations = {{"de.Z000L010.0001", "Zzzzzzzz", -1, -1, {}}, {"de:7f3a", "Glotze", -1, -1, {}}};
        u.keys = {{"de:7f3a", "Z000L010"}};
        problems.clear();
        CHECK(ResolveBank("Z000L010", u, keys, r, problems) && r.records.size() == words.size() + 1);
        const size_t edited = IndexOf(r, "de.Z000L010.0001"), local = IndexOf(r, "de:7f3a");
        CHECK(edited != size_t(-1) && local != size_t(-1) && r.records[local].added && !r.records[edited].added && r.translated[local]);
        CHECK(edited > 100);                                                                          // the longest word now: sorted by measure
        for (size_t i = 1; i < r.records.size(); ++i) CHECK(r.records[i - 1].measure <= r.records[i].measure);

        // records that find no word are told, not used
        u.keys.clear();
        u.translations = {{"Z000L010.0001", "Nope", -1, -1, {}}, {"de.Z000L010.9999", "Nope", -1, -1, {}}, {"ZE01L101.0001", "Other bank", -1, -1, {}}};
        problems.clear();
        CHECK(ResolveBank("Z000L010", u, keys, r, problems) && r.records.size() == words.size() && problems.size() == 2);
        // a letter the language cannot type: the record is left out, the word stays
        u.translations = {{"de.Z000L010.0001", "\xE3\x81\x82", -1, -1, {}}};
        problems.clear();
        CHECK(ResolveBank("Z000L010", u, keys, r, problems) && r.records.size() == words.size() && r.records[0].text == words[0].text && problems.size() == 1);
    }

    // ---- French ships only 20 banks: any other bank is the English text, untranslated until there is a record
    CHECK(TypingLanguageSet("fr", dir) && keys.LoadPack(dir, "fr", problem));
    {
        ResolvedBank r;
        problems.clear();
        CHECK(ResolveBank("ZE01L101", {}, keys, r, problems));
        const auto english = TypingEnglishWords("ZE01L101");
        CHECK(r.records.size() == english.size() && !r.translated[0] && !r.translated[5]);
        UserTranslations u;
        u.language = "fr";
        u.translations.push_back({"ZE01L101.0002", "Bonjour", -1, -1, {}});
        CHECK(ResolveBank("ZE01L101", u, keys, r, problems) && r.translated[1] && !r.translated[0] && r.records[1].text == "Bonjour");
        // a translation that is the English text itself is still a translation: the record is what counts
        u.translations = {{"ZE01L101.0001", std::string(english[0].text), -1, -1, {}}};
        problems.clear();
        CHECK(ResolveBank("ZE01L101", u, keys, r, problems) && r.translated[0] && !r.translated[1] && r.records[0].text == english[0].text);
    }

    // ---- Vietnamese: pool words by pack key, symbols over the Telex
    CHECK(TypingLanguageSet("vi", dir) && keys.LoadPack(dir, "vi", problem));
    {
        ResolvedBank r;
        problems.clear();
        CHECK(ResolveBank("Z000L010", {}, keys, r, problems));
        const size_t at = IndexOf(r, "vi.Z000L010.0007");
        CHECK(at != size_t(-1) && r.records[at].text == "sao" && r.records[at].spans.size() == 3);
        UserTranslations u;
        u.language = "vi";
        u.keys = {{"vi:ab12", "Z000L010"}};
        u.translations = {{"vi.Z000L010.0007", "sao", -1, -1, {}}, {"vi:ab12", "mawtj", -1, -1, {"m:0:1", "\xE1\xBA\xB7:1:3", "t:3:4"}}};
        CHECK(ResolveBank("Z000L010", u, keys, r, problems) && problems.empty());
        const size_t mine = IndexOf(r, "vi:ab12");
        CHECK(mine != size_t(-1) && r.records[mine].added && r.records[mine].spans.size() == 3 && r.records[mine].spans[1].start == 1 && r.records[mine].spans[1].end == 3);
        u.translations[1].symbols = {"m:0:1", "\xE1\xBA\xB7:1:2", "t:3:4"};                           // not the Telex of the letters
        problems.clear();
        CHECK(ResolveBank("Z000L010", u, keys, r, problems) && IndexOf(r, "vi:ab12") == size_t(-1) && problems.size() == 1);
    }

    std::puts("typing_translations_test ok");
    return 0;
}
