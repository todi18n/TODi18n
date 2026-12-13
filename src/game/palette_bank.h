#pragma once

#include "exe_image.h"

namespace game {

// Tod_e FUN_00492b20 (= FUN_00492b40 + 1): index into the Tod_e palette bank table (LoadPaletteBanks) used by the 4bpp
// textures of a texture file. fileIndex is the Tod_e texture file index (table 0x004F0108); 0 = default bank.
int GetPaletteBank(const ExeImage& exe, int fileIndex, int texIndex);
// Tod_e FUN_00492b40: the same without the +1.
int TexPaletteByte(const ExeImage& exe, int fileIndex, int texIndex);

}  // namespace game
