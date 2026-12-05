#pragma once
#include <string_view>
#include <vector>

namespace game::ui {
// One drawn character: a glyph of the ui face (Latin) or, for any other script, of the name atlas (typing_names.h: one unshaped
// glyph per character of every todi18n language).
struct Piece { int glyph = -1; bool names = false; bool language = false; char32_t cp = 0; };

// The characters of a Configuration Mode text line as drawn: per code point a glyph of the ui face (Latin, regular or bold /
// italic), of the active language's symbol atlas (kana / hanzi) or of the name atlas; "Label: word" lines shape only the word.
std::vector<Piece> Layout(std::string_view text, bool bold, bool italic = false);
}  // namespace game::ui
