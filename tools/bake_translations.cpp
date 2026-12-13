// Developer tool: bakes an accepted translation file into a language pack. Not part of the game or its installers.
//   bake_translations LANGDIR CODE TRANSLATIONS.json
// Reads TRANSLATIONS.json (what Configuration Mode's Export writes, format todi18n-translations) with the importer's own validation, then
// rewrites LANGDIR/CODE.bank: every bank the file has records for is written out in full as the language plays it (shipped words plus the
// file's records), the other banks of the pack stay as they are. Afterwards run
//   python3 tools/make_key_registry.py --packs --write
// so that lang/CODE.keys follows the pack, and check the diff of lang/CODE.bank. Exit status 1 and a message on any problem.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "game/typing_catalogue.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"

using namespace game;

int main(int argc, char** argv) {
    if (argc != 4) { std::fprintf(stderr, "usage: bake_translations LANGDIR CODE TRANSLATIONS.json\n"); return 2; }
    const std::string dir = argv[1], code = argv[2], file = argv[3];
    if (code.empty() || code == "en") { std::fprintf(stderr, "the built-in English is not a pack\n"); return 2; }
    if (!TypingLanguageSet(code, dir)) { std::fprintf(stderr, "cannot load language %s from %s\n", code.c_str(), dir.c_str()); return 1; }
    DictionaryResetAll();
    std::vector<std::string> problems;
    int banks = 0;
    const bool ok = DictionaryImportFile(file, problems, &banks);
    bool failed = !ok;
    for (const auto& m : problems) {
        std::fprintf(stderr, "%s\n", m.c_str());
        if (m.rfind("error:", 0) == 0) failed = true;
        // the importer saves the user's file after a good import; with no save path set that is only a warning
    }
    if (failed) return 1;
    const auto names = TypingLanguageOverrideBankNames(code);
    if (names.empty()) { std::fprintf(stderr, "the file has no records for this language's banks; nothing to bake\n"); return 1; }

    // the existing pack, as sections in file order
    const std::string path = dir + "/" + code + ".bank";
    std::map<std::string, std::string> sections;
    {
        std::ifstream in(path, std::ios::binary);
        std::string line, name;
        while (std::getline(in, line)) {
            if (line.rfind("bank ", 0) == 0) { const size_t space = line.find(' ', 5); name = line.substr(5, space - 5); }
            if (name.empty()) { std::fprintf(stderr, "%s does not start with a bank\n", path.c_str()); return 1; }
            sections[name] += line + "\n";
        }
    }
    for (const auto& name : names) {
        sections[name] = DictionaryPackSection(name);
    }
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        for (const auto& [name, text] : sections) out << text;   // banks are kept sorted by name, as the importer writes them
        if (!out) { std::fprintf(stderr, "cannot write %s\n", temp.c_str()); return 1; }
    }
    if (std::rename(temp.c_str(), path.c_str()) != 0) { std::fprintf(stderr, "cannot replace %s\n", path.c_str()); return 1; }
    std::printf("%s: %zu banks written (%d from the file), %zu in the pack\n", path.c_str(), names.size(), banks, sections.size());
    return 0;
}
