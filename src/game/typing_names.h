#pragma once
// Names of the record entries (Drill, final report, Boss mode). A name is UTF-8 and one cell of the name box holds one code
// point, so a language is not limited to ASCII; the glyphs of everything beyond ASCII come from the name atlas
// (typing_language.h TypingNameAtlas).
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "game/typing_language.h"

namespace game {

// Decodes the code point at `at`; returns the bytes it takes (0: not valid UTF-8 there).
inline size_t NameDecode(std::string_view s, size_t at, char32_t& cp) {
    if (at >= s.size()) return 0;
    const unsigned char lead = static_cast<unsigned char>(s[at]);
    const size_t length = lead < 0x80 ? 1 : (lead >> 5) == 6 ? 2 : (lead >> 4) == 14 ? 3 : (lead >> 3) == 30 ? 4 : 0;
    if (!length || at + length > s.size()) return 0;
    cp = length == 1 ? lead : char32_t(lead & (0xFFu >> (length + 1)));
    for (size_t k = 1; k < length; ++k) {
        const unsigned char next = static_cast<unsigned char>(s[at + k]);
        if ((next & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (next & 0x3F);
    }
    static constexpr char32_t kMinimum[5] = {0, 0, 0x80, 0x800, 0x10000};
    if (length > 1 && cp < kMinimum[length]) return 0;   // overlong
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return length;
}
inline void NameAppend(std::string& s, char32_t cp) {
    if (cp < 0x80) s += char(cp);
    else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
}
inline std::vector<char32_t> NameCodepoints(std::string_view s) {
    std::vector<char32_t> out;
    for (size_t at = 0, n; at < s.size(); at += n) {
        char32_t cp;
        n = NameDecode(s, at, cp);
        if (!n) break;
        out.push_back(cp);
    }
    return out;
}
inline size_t NameLength(std::string_view s) { return NameCodepoints(s).size(); }
inline void NamePop(std::string& s) {
    size_t cut = s.size();
    while (cut > 0 && (static_cast<unsigned char>(s[cut - 1]) & 0xC0) == 0x80) --cut;
    if (cut > 0) --cut;
    s.resize(cut);
}
// A stored name: valid UTF-8 of at most `maxCells` printable code points.
inline bool NameValid(std::string_view s, size_t maxCells) {
    size_t count = 0;
    for (size_t at = 0, n; at < s.size(); at += n) {
        char32_t cp;
        n = NameDecode(s, at, cp);
        if (!n || cp < 32 || (cp >= 0x7F && cp < 0xA0) || ++count > maxCells) return false;
    }
    return true;
}
// The ASCII characters the original's name entry takes.
inline bool NameAsciiAllowed(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           (c > 32 && c < 128 && std::string_view("\\.,?!_[]-% '$#@\"&/():*").find(char(c)) != std::string_view::npos) || c == ' ';
}
// What a name entry takes: that ASCII set, or any character the name atlas can draw.
inline bool NameCharacterTypable(char32_t c) { return c < 128 ? NameAsciiAllowed(c) : TypingNameGlyph(c) >= 0; }

// Applies typed text to a name: '\b' erases the last character, a typable character is added while the name holds fewer than
// `maxCells`; every other byte (Enter, Escape ...) is ignored. onAdd() / onErase() are called per change.
template<class Add, class Erase>
void NameEdit(std::string& name, std::string_view text, size_t maxCells, Add onAdd, Erase onErase) {
    size_t cells = NameLength(name);
    for (size_t at = 0, n; at < text.size(); at += n) {
        char32_t cp;
        n = NameDecode(text, at, cp);
        if (!n) { n = 1; continue; }
        if (cp == '\b') {
            if (cells) { NamePop(name); --cells; onErase(); }
        } else if (cells < maxCells && NameCharacterTypable(cp)) {
            NameAppend(name, cp); ++cells; onAdd();
        }
    }
}

}  // namespace game
