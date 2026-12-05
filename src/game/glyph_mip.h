#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

namespace game {
// Glyph atlases are drawn with one bilinear lookup per screen pixel. Drawn much smaller than the atlas (Configuration Mode's 15 px
// text from a 56 px hanzi atlas) that skips texels, and thin strokes break up (the left component of the hanzi 临 became a lone
// "I"). So a glyph is sampled from a copy of the atlas that was box-filtered down by 2^level.
// `shrink` = atlas px per screen px of the glyph; returns the level 0..3 (a copy one level down is used from 1.8 times the size of the next one: 1.8 -> 1, 3.6 -> 2, 7.2 -> 3).
int GlyphMipLevel(float shrink);
// Box filter of an 8-bit alpha image by `factor` (2, 4, 8) in both directions; width and height must be divisible by it.
std::vector<uint8_t> GlyphBoxFilter(const uint8_t* alpha, int width, int height, int factor);

// Atlas cells sit edge to edge, so a bilinear lookup at the border of a glyph's quad (and every box-filtered texel that straddles two
// cells) blends in the neighbouring glyph: faint specks beside and above the letters, plainly visible on the Pi's GPU. The renderer
// therefore samples from a re-packed copy: each cell filtered on its own (level 0 = unfiltered) and surrounded by a one-texel gutter of
// zero alpha, so what a lookup finds beyond the glyph's edge is transparent.
struct GlyphSlot { int band = -1; float u0 = 0, v0 = 0, u1 = 0, v1 = 0; };   // band index (-1: rect not packed) and the texture coordinates of the cell
struct GlyphBand { int width = 0, height = 0; std::vector<uint8_t> alpha; };
struct GlyphPacked { std::vector<GlyphBand> bands; std::vector<GlyphSlot> slots; };   // slots: one per rect, same index
struct GlyphCell { int x, y, w, h; };
// Packs the first `count` cells of an atlas (`atlasWidth` wide, `box` rows tall each) at `level` (0..3: filtered down by 2^level); no band is
// taller than `maxSide`, none wider than max(atlasWidth, widest cell + 2).
GlyphPacked GlyphPackLevel(const uint8_t* alpha, int atlasWidth, int atlasHeight, const GlyphCell* cells, size_t count, int box, int level, int maxSide);
}  // namespace game
