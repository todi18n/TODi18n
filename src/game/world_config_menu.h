#pragma once
// Configuration Mode's front-end screens (docs/tod-parity/config-mode/PLAN.md section 1): a film strip of languages (todScreen 7)
// and, after choosing one, a film strip of actions (todScreen 8): Edit / Import / Export wordlists.
#include "game/world.h"

namespace game {
void ConfigMenuOpen(World::Impl& w);                       // from the drum
bool ConfigMenuFrame(World::Impl& w, uint32_t buttons);    // one frame of screens 7 and 8; true when it drew the screen
void ConfigMenuReturnFromEditor(World::Impl& w);           // the editor was left: back to the language's menu
}  // namespace game
