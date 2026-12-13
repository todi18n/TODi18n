#pragma once

#include "game/tod_tables.h"
#include "game/menu_text.h"
#include "game/world_modes.h"

namespace game {
// Loads the textures of menu sprites appended to the HUD list from `first` on.
inline void MenuLoadSprites(World::Impl& w, size_t first) {
    for (size_t i = first; i < w.hudSprites.size(); ++i) {
        if (w.hudSprites[i].id < 0 || w.hudSprites[i].id >= 0xF74) continue;
        const uint32_t file = w.exe.U32(tod::kSpriteFileTable + uint32_t(w.hudSprites[i].id) * 4);
        if (file < w.texFiles.size() && w.texFiles[file] != 4) w.ProcessRequest({0x54, file});
    }
}
} // namespace game
