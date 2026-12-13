#pragma once
// Options > Keyboard setup (todScreen 6): per player the assigned keyboard and its layout, and a filterable list of layouts (key_layout.h).
// The host reads the keyboards and keeps the settings (play.cpp); the menu keys are pad bits, typed text goes through World::LanguageSettingsType.
#include "game/world.h"

namespace game {
void KeyboardSetupOpen(World::Impl& w);
bool KeyboardSetupFrame(World::Impl& w, uint32_t buttons);   // true when it drew the screen
}  // namespace game
