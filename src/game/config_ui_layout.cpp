#include "game/config_ui_layout.h"
#include <algorithm>
#include "game/typing_language.h"
#include "game/typing_dictionary.h"
#include "game/typing_names.h"

namespace game::ui {
namespace {
bool IsRtl(char32_t cp) { return (cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF); }

// The shipped shaping of a word in a glyph language (conjuncts, joined forms), when the language has it for this very text.
bool Shaped(std::string_view text, std::vector<Piece>& out) {
    const auto* atlas = TypingLanguageAtlas();
    if (!atlas || atlas->referenceOnly) return false;
    std::string cells, problem;
    if (!DictionaryTextToCells(text, cells, problem)) return false;
    const auto aksharas = TypingLanguageAksharas(cells);
    const auto forms = TypingLanguageForms(cells);
    if (!aksharas.empty()) for (const auto& a : aksharas) out.push_back({a.glyph, false, true, 0});
    else if (!forms.empty() && forms.size() == cells.size()) for (const int g : forms) { if (g >= 0) out.push_back({g, false, true, 0}); }
    else return false;
    for (const auto& p : out) if (p.glyph < 0 || size_t(p.glyph) >= atlas->rects.size()) { out.clear(); return false; }
    if (atlas->rtl) std::reverse(out.begin(), out.end());
    return true;
}

}  // namespace

std::vector<Piece> Layout(std::string_view text, bool bold, bool italic) {
    std::vector<Piece> pieces;
    // "Label: word" lines: the label is Latin, only the word after it is shaped (and reversed for right-to-left scripts)
    if (const size_t sep = text.find(": "); sep != std::string_view::npos && sep <= 30 && sep + 2 < text.size()) {
        pieces = Layout(text.substr(0, sep + 2), bold, italic);
        const auto tail = Layout(text.substr(sep + 2), bold, italic);
        pieces.insert(pieces.end(), tail.begin(), tail.end());
        return pieces;
    }
    if (Shaped(text, pieces)) return pieces;
    pieces.clear();
    for (size_t i = 0; i < text.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(text, i, cp);
        if (!n) { ++i; continue; }
        i += n;
        Piece p;
        p.cp = cp;
        p.glyph = italic ? TypingUiItalicGlyph(cp) : TypingUiGlyph(cp, bold);
        if (p.glyph < 0 && cp > 127) {   // the language's own symbols (kana / hanzi of a reference-line language) come first
            p.glyph = TypingLanguageSymbolGlyph(cp);
            p.language = p.glyph >= 0;
        }
        if (p.glyph < 0 && cp > 127) {
            p.glyph = TypingNameGlyph(cp);
            p.names = p.glyph >= 0;
        }
        if (p.glyph < 0) p.glyph = italic ? TypingUiItalicGlyph('?') : TypingUiGlyph('?', bold);
        pieces.push_back(p);
    }
    // right-to-left text (Arabic script ...): the glyphs are laid out left to right, so the run is reversed
    size_t rtl = 0, strong = 0;
    for (const auto& p : pieces) if (p.cp > 127 && p.names) { ++strong; if (IsRtl(p.cp)) ++rtl; }
    if (strong && rtl * 2 >= strong) std::reverse(pieces.begin(), pieces.end());
    return pieces;
}
}  // namespace game::ui
