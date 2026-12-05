#pragma once
// Shaper for the typing languages' glyph atlases (HarfBuzz outlines + stb_truetype coverage): renders one word cluster in a shipped
// open font (lang/fonts) into an alpha strip, as tools/import_typing_language.py's Pillow/Raqm atlas does for the shipped words.
#include "game/typing_language.h"

namespace port {
bool ShapeTypingText(const game::TypingShapeJob& job, game::TypingShapeResult& out);
// Hands ShapeTypingText to the game (game::TypingLanguageSetShaper).
void InstallTypingShaper();
}  // namespace port
