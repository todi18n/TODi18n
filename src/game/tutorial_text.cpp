#include "game/tutorial_text.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "game/typing_language.h"

namespace game {

std::map<int, TutorialText> ParseTutorialText(std::string_view contents) {
    std::map<int, TutorialText> out;
    size_t pos = 0;
    while (pos < contents.size()) {
        size_t end = contents.find('\n', pos);
        if (end == std::string_view::npos) end = contents.size();
        std::string_view line = contents.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line.front() == '#') continue;
        std::string_view field[5];
        size_t start = 0;
        int n = 0;
        for (; n < 4; ++n) {
            const size_t tab = line.find('\t', start);
            if (tab == std::string_view::npos) break;
            field[n] = line.substr(start, tab - start);
            start = tab + 1;
        }
        if (n < 4) continue;
        field[4] = line.substr(start);
        if (field[4].empty()) continue;
        char* stop = nullptr;
        const std::string idText(field[0]);
        const long id = std::strtol(idText.c_str(), &stop, 16);
        if (stop == idText.c_str() || *stop || id <= 0) continue;
        const std::string pairText(field[2]), widthText(field[3]);
        const int pair = std::atoi(pairText.c_str());
        TutorialText t;
        t.text = std::string(field[4]);
        t.width = float(std::atof(widthText.c_str()));
        const std::string_view kind = field[1];
        if (kind == "heading" || kind == "title") t.kind = TutorialTextKind::kTitle;
        else if (kind == "entry" || kind == "box") t.kind = TutorialTextKind::kBar;
        else if (kind == "yellow") t.kind = TutorialTextKind::kYellow;
        else if (kind == "slide" || kind == "slidec") { t.kind = TutorialTextKind::kParagraph; t.centered = kind == "slidec"; if (pair > 0) t.size = float(pair); }
        else if (kind == "boxrow") t.kind = TutorialTextKind::kBoxRow;
        else if (kind == "label" || kind == "result" || kind == "caption") t.kind = TutorialTextKind::kPlain;
        else continue;
        for (size_t at = t.text.find("\\n"); at != std::string::npos; at = t.text.find("\\n", at + 1)) t.text.replace(at, 2, "\n");
        t.large = kind == "result" || kind == "caption";
        out[int(id)] = t;
        if (pair != 0 && t.kind != TutorialTextKind::kParagraph) { t.selected = false; out[int(id) + pair] = t; }
    }
    return out;
}

const TutorialText* TutorialTextFor(int id) {
    static std::map<int, TutorialText> table;
    static uint32_t loadedFor = ~0u;
    if (loadedFor != TypingLanguageGeneration()) {
        loadedFor = TypingLanguageGeneration();
        table.clear();
        const std::string code(TypingLanguageCode());
        if (!code.empty()) {
            std::ifstream in(std::filesystem::path(TypingLanguageDirectory()) / (code + ".menu"), std::ios::binary);
            if (in) { std::ostringstream all; all << in.rdbuf(); table = ParseTutorialText(all.str()); }
        }
    }
    const auto at = table.find(id);
    return at == table.end() ? nullptr : &at->second;
}

}  // namespace game
