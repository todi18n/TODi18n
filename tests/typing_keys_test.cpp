// Dictionary keys: the registry and the pack key files read as the design says, and match the words the game loads.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include "game/typing_keys.h"
#include "game/typing_language.h"
#include "game/typing_words.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";

    // names
    auto name = TypingKeyParse("SHORT.0014");
    CHECK(name.kind == TypingKeyKind::English && name.bank == "SHORT" && name.language.empty());
    name = TypingKeyParse("vi.Z000L010.0007");
    CHECK(name.kind == TypingKeyKind::Pack && name.language == "vi" && name.bank == "Z000L010");
    name = TypingKeyParse("pt-BR.SHORT.0001");
    CHECK(name.kind == TypingKeyKind::Pack && name.language == "pt-BR" && name.bank == "SHORT");
    name = TypingKeyParse("de:7f3a");
    CHECK(name.kind == TypingKeyKind::Local && name.language == "de");
    for (const char* bad : {"", "SHORT", "SHORT.", "SHORT.x1", ".0001", "a.b.c.0001", "de:", ":7f", "de:7f.3a", "SHORT.0001:2"})
        CHECK(TypingKeyParse(bad).kind == TypingKeyKind::Invalid);

    // the registry: one key per English word of every bank, in the English order
    TypingKeys keys;
    std::string problem;
    CHECK(keys.LoadRegistry(dir, problem) && keys.RegistryLoaded());
    size_t total = 0;
    for (const auto& b : TypingWordBanks()) {
        const auto* list = keys.English(b.name);
        CHECK(list && list->keys.size() == b.count && list->pool == (b.name.rfind("Z000", 0) == 0));
        total += list->keys.size();
    }
    for (const auto& b : TypingBuiltinBanks()) {
        const auto* list = keys.English(b.name);
        CHECK(list && list->keys.size() == b.count && list->pool);
        total += list->keys.size();
    }
    CHECK(total == 14257 && keys.English("NO_SUCH_BANK") == nullptr);
    CHECK(keys.KeyOf("", "SHORT", 0) == "SHORT.0001" && keys.KeyOf("", "SHORT", 40) == "SHORT.0041" && keys.KeyOf("", "SHORT", 41).empty());
    CHECK(keys.IndexOf("", "SHORT", "SHORT.0003") == 2 && keys.IndexOf("", "SHORT", "SHORT.9999") == -1 && keys.IndexOf("", "SHORT", "KEYS.0001") == -1);

    // every pack: its pool banks have one key per shipped word, in the shipped order; other banks use the English keys
    int packs = 0;
    for (const auto& f : std::filesystem::directory_iterator(dir)) {
        if (f.path().extension() != ".bank") continue;
        const std::string code = f.path().stem().string();
        CHECK(TypingLanguageSet(code, dir));
        CHECK(keys.LoadPack(dir, code, problem));
        ++packs;
        for (const auto& b : TypingWordBanks()) {
            const auto* own = keys.Pack(code, b.name);
            const auto shipped = TypingShippedWords(b.name);
            if (b.name.rfind("Z000", 0) != 0 || code == "en-GB") CHECK(own == nullptr);   // fixed banks and the English pools use the English keys
            if (!own) { CHECK(keys.For(code, b.name) == keys.English(b.name) && keys.English(b.name)->keys.size() == shipped.size()); continue; }
            CHECK(own->pool && own->keys.size() == shipped.size() && keys.For(code, b.name) == own);
            CHECK(own->keys.front().rfind(code + "." + std::string(b.name) + ".", 0) == 0);
        }
    }
    CHECK(packs >= 31);
    // a pack's keys by index, and a retired key
    CHECK(keys.KeyOf("vi", "Z000L010", 0) == "vi.Z000L010.0001" && keys.IndexOf("vi", "Z000L010", "vi.Z000L010.0119") == 118);
    CHECK(keys.KeyOf("en-GB", "Z000L010", 0) == "Z000L010.0001" && keys.KeyOf("en-US", "Z000L010", 0) == "en-US.Z000L010.0001");   // en-US ships another pool
    CHECK(!keys.Retired("vi", "vi.Z000L010.0001") && !keys.Retired("vi", "vi.Z000L010.9999"));

    // damaged files are refused with a message
    const auto tmp = std::filesystem::temp_directory_path() / "keys-test";
    std::filesystem::create_directories(tmp);
    auto write = [&](const char* file, const char* text) { std::FILE* f = std::fopen((tmp / file).string().c_str(), "wb"); std::fputs(text, f); std::fclose(f); };
    TypingKeys bad;
    CHECK(!bad.LoadRegistry(tmp.string(), problem));                                              // no file
    write("keys.json", "{\"format\":\"todi18n-keys\",\"version\":1,\"banks\":{\"B\":{\"kind\":\"pool\",\"keys\":[[\"B.0001\",\"a\"],[\"B.0001\",\"b\"]],\"retired\":[]}}}");
    CHECK(!bad.LoadRegistry(tmp.string(), problem) && problem.find("twice") != std::string::npos);   // the same key twice
    write("keys.json", "{\"format\":\"todi18n-keys\",\"version\":1,\"banks\":{\"B\":{\"kind\":\"pool\",\"keys\":[[\"C.0001\",\"a\"]],\"retired\":[]}}}");
    CHECK(!bad.LoadRegistry(tmp.string(), problem));                                              // a key of another bank
    write("keys.json", "{\"format\":\"todi18n-keys\",\"version\":1,\"banks\":{\"B\":{\"kind\":\"pool\",\"keys\":[[\"B.0001\",\"a\"]],\"retired\":[[\"B.0002\",\"b\"]]}}}");
    CHECK(bad.LoadRegistry(tmp.string(), problem) && bad.Retired("", "B.0002") && !bad.Retired("", "B.0001") && bad.English("B")->keys.size() == 1);
    write("xx.keys", "{\"format\":\"todi18n-pack-keys\",\"version\":1,\"language\":\"yy\",\"banks\":{}}");
    CHECK(!bad.LoadPack(tmp.string(), "xx", problem));                                           // another language's file
    CHECK(bad.LoadPack(tmp.string(), "none", problem) && bad.Pack("none", "B") == nullptr);        // no file: no pack keys
    CHECK(!bad.LoadPack(tmp.string(), "../x", problem));
    std::filesystem::remove_all(tmp);

    std::printf("typing_keys_test ok (%zu keys, %d packs)\n", total, packs);
    return 0;
}
