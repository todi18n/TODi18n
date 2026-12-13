#pragma once

// The menu screens' text and background of the original (the options screen 0x004869E0 and the other mode-select
// screens), as sprite definitions: used by game::World's options screen (world_modes_options.cpp, verified against
// build\scene_capture_modes_options.txt) and by the port's own screens, which copy
// that look.

#include <cstdint>
#include <string>
#include <vector>

#include "game/exe_image.h"
#include "game/sprite.h"

namespace game {

// Tod_e FUN_0047BCA0 (Hod2 0x00487CA0)(x, y, text, flags): text in character cells (16 x 24 px). flags: 2 centred on
// x 320, 4 raw pixel position and scale 0.8, 8 half alpha, 0x10 red, 0x40 grey, 0x80 no 'C' / 'G' shift, 0x100 depth
// 0.9. Glyph ids Tod_e 0x503478[c] (lower case 7 px lower), '~' = 0x86F; tinted sprites (flags 0x2000). Appends to out.
void MenuText(const ExeImage& exe, float x, float y, const std::string& text, uint32_t flags, std::vector<SpriteDef>& out);

// Port only (not in the original): the same glyphs at a raw pixel position (px, py = the top-left of the first cell)
// scaled uniformly by `scale` (cell advance, the lower-case drop and the 'C' / 'G' shift scale with it). flags as
// MenuText except 2 / 4 (position flags), which are ignored.
void MenuTextScaled(const ExeImage& exe, float px, float py, const std::string& text, uint32_t flags, float scale,
                    std::vector<SpriteDef>& out);
// The advance of one cell of MenuTextScaled (16 px x scale): the width of a text is text.size() x this.
float MenuTextAdvance(const ExeImage& exe, float scale);

// Tod_e FUN_0047BEE0(x, y, value): up to four digits 0x5034D8[d] at cell (x, y) (the thousands one cell left); the last digit at +32 px.
void MenuNum(const ExeImage& exe, float x, float y, int value, std::vector<SpriteDef>& out);

// Tod_e FUN_0047C0E0: the menu screens' background, tiles 0x8A..0x9D on a 128 px grid (5 x 4) at depth 200.
void MenuBackground(std::vector<SpriteDef>& out);

}  // namespace game
