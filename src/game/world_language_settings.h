#pragma once
// Options > Language settings (todScreen 9): a filter box over a scrollable list of every selectable language
// (language_menu.h). The host forwards typed text (World::LanguageSettingsType); Up / Down / Enter / Esc are pad bits.
#include "game/world.h"

namespace game {
void LanguageSettingsOpen(World::Impl& w);
bool LanguageSettingsFrame(World::Impl& w, uint32_t buttons);   // true when it drew the screen
std::pair<int, int> LanguageImageSize(const std::string& name);   // pixel size of lang/flags/NAME.png, {0, 0} if missing
void TodMenuText(World::Impl& w, float x, float y, const std::string& text, float scale, uint32_t color);   // the menu's own (Celtic) font
void TodFinishSprites(World::Impl& w, size_t first, bool frontEnd = true);              // loads the glyph files of the menu text drawn since `first`, draws it as a front-end screen
void TodBlueWall(World::Impl& w);                               // the menu's blue background (world_nightshift.cpp)
}  // namespace game
