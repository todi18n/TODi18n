// Glyph atlas re-packing for the renderer (glyph_mip.h, session s49): cells sit edge to edge in the shipped atlases, so a bilinear lookup at
// a quad's border blends in the neighbouring glyph. That drew faint white specks beside and above the letters of Configuration Mode's
// boxes on the Raspberry Pi (VC4) and, fainter, on the laptop. GlyphPackLevel must give every cell a transparent one-texel gutter and
// filter every cell on its own. Checks the real ui atlas and several language atlases at all four levels:
//  1. every texel of the ring around a slot's content is 0 (this also proves no two slots overlap);
//  2. level 0 content is the cell, byte for byte; level L conserves the cell's ink (sum * 4^L within rounding);
//  3. the slot's texture coordinates map exactly onto the content (cell width / 2^L texels wide);
//  4. bleed metric: how many cells of the legacy layout (whole-atlas box filter, cells edge to edge) have ink of a neighbour in a texel their
//     border lookup touches; for the packed copy it is 0 by 1.
// Usage: glyph_pack_test <lang dir>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <string>
#include <vector>
#include <filesystem>
#include "game/glyph_mip.h"
#include "game/typing_language.h"

using namespace game;
static int g_bad = 0, g_cells = 0;
#define EXPECT(c, ...) do { if (!(c)) { if (++g_bad < 20) { std::fprintf(stderr, "FAILED %s:%d: %s: ", __FILE__, __LINE__, #c); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } } } while (0)

static void CheckAtlas(const char* name, const TypingGlyphAtlas& atlas) {
    const size_t count = atlas.baseCount > 0 ? size_t(atlas.baseCount) : atlas.rects.size();
    std::vector<GlyphCell> cells(count);
    for (size_t i = 0; i < count; ++i) cells[i] = {atlas.rects[i].x, atlas.rects[i].y, atlas.rects[i].w, atlas.rects[i].h};
    long legacyBleed[4] = {}, cellsWithInk = 0;
    for (int level = 0; level < 4; ++level) {
        const int f = 1 << level;
        const GlyphPacked packed = GlyphPackLevel(atlas.alpha.data(), atlas.width, atlas.height, cells.data(), count, atlas.boxHeight, level, 2048);
        EXPECT(packed.slots.size() == count, "%s: slots", name);
        for (const auto& band : packed.bands) EXPECT(band.height <= 2048 && band.width <= 2048 && band.alpha.size() == size_t(band.width) * band.height, "%s: band size %dx%d", name, band.width, band.height);
        const std::vector<uint8_t> legacy = level ? GlyphBoxFilter(atlas.alpha.data(), atlas.width, atlas.height, f) : atlas.alpha;
        for (size_t i = 0; i < count; ++i) {
            const GlyphCell& c = cells[i];
            const GlyphSlot& s = packed.slots[i];
            if (c.w <= 0) continue;
            EXPECT(s.band >= 0 && size_t(s.band) < packed.bands.size(), "%s: glyph %zu not packed", name, i);
            if (s.band < 0) continue;
            ++g_cells;
            const GlyphBand& b = packed.bands[size_t(s.band)];
            const int cw = (c.w + f - 1) / f, ch = (atlas.boxHeight + f - 1) / f;
            const int px = int(std::lround(s.u0 * b.width)) - 1, py = int(std::lround(s.v0 * b.height)) - 1;   // slot origin
            EXPECT(px >= 0 && py >= 0 && px + cw + 2 <= b.width && py + ch + 2 <= b.height, "%s: glyph %zu slot outside the band", name, i);
            if (px < 0 || py < 0 || px + cw + 2 > b.width || py + ch + 2 > b.height) continue;
            EXPECT(std::fabs((s.u1 - s.u0) * b.width - float(c.w) / f) < 1e-3 && std::fabs((s.v1 - s.v0) * b.height - float(atlas.boxHeight) / f) < 1e-3, "%s: glyph %zu uv size", name, i);
            long ring = 0, sum = 0, srcSum = 0;
            for (int y = 0; y < ch + 2; ++y)
                for (int x = 0; x < cw + 2; ++x) {
                    const uint8_t v = b.alpha[size_t(py + y) * b.width + size_t(px + x)];
                    if (y == 0 || x == 0 || y == ch + 1 || x == cw + 1) ring += v; else sum += v;
                }
            EXPECT(ring == 0, "%s level %d: glyph %zu has ink in its gutter (%ld)", name, level, i, ring);
            for (int y = 0; y < atlas.boxHeight; ++y) for (int x = 0; x < c.w; ++x) srcSum += atlas.alpha[size_t(c.y + y) * atlas.width + size_t(c.x + x)];
            if (level == 0) {
                bool same = true;
                for (int y = 0; y < ch && same; ++y) for (int x = 0; x < cw; ++x)
                    if (b.alpha[size_t(py + 1 + y) * b.width + size_t(px + 1 + x)] != atlas.alpha[size_t(c.y + y) * atlas.width + size_t(c.x + x)]) { same = false; break; }
                EXPECT(same, "%s: glyph %zu level 0 differs from the cell", name, i);
            } else {
                const double tol = 0.02 * double(srcSum) + double(cw * ch) * f * f / 2 + 1;
                EXPECT(std::fabs(double(sum) * f * f - double(srcSum)) <= tol, "%s level %d: glyph %zu ink %ld*%d vs %ld", name, level, i, sum, f * f, srcSum);
            }
            // legacy layout: a lookup along the left/right/top/bottom border of the quad also reads the texels just outside the cell
            // (one texel at the level's resolution); count the cells where those hold ink that is not the cell's own
            const int lx0 = c.x / f - 1, lx1 = (c.x + c.w - 1) / f + 1, ly0 = c.y / f - 1, ly1 = (c.y + atlas.boxHeight - 1) / f + 1;
            bool bleed = false;
            for (int y = ly0; y <= ly1 && !bleed; ++y) for (int x = lx0; x <= lx1; ++x) {
                if (x < 0 || y < 0 || x >= atlas.width / f || y >= atlas.height / f) continue;
                const bool inside = x * f >= c.x && (x + 1) * f <= c.x + c.w && y * f >= c.y && (y + 1) * f <= c.y + atlas.boxHeight;
                if (inside || legacy[size_t(y) * (atlas.width / f) + size_t(x)] == 0) continue;
                // outside the cell: ink is bleed only if it is not part of the cell's own ink spill (compare with the neighbour owning the texel)
                bool own = false;
                for (int yy = 0; yy < f && !own; ++yy) for (int xx = 0; xx < f; ++xx) {
                    const int sx = x * f + xx, sy = y * f + yy;
                    if (sx >= c.x && sx < c.x + c.w && sy >= c.y && sy < c.y + atlas.boxHeight && atlas.alpha[size_t(sy) * atlas.width + size_t(sx)]) { own = true; break; }
                }
                if (!own) { bleed = true; break; }
            }
            if (srcSum) ++cellsWithInk;
            if (bleed) ++legacyBleed[level];
        }
    }
    std::printf("%-6s %5zu cells: legacy layout, cells whose border lookup meets a neighbour's ink: level0 %ld  level1 %ld  level2 %ld  level3 %ld; packed copy: 0 by the gutter check\n",
                name, count, legacyBleed[0], legacyBleed[1], legacyBleed[2], legacyBleed[3]);
    (void)cellsWithInk;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    // a hand-made case with a deliberately tight neighbour: 3 cells of 5x4 touching, the middle one empty
    {
        const int W = 15, H = 4;
        std::vector<uint8_t> a(W * H, 255);
        for (int y = 0; y < H; ++y) for (int x = 5; x < 10; ++x) a[y * W + x] = 0;
        const GlyphCell cells[3] = {{0, 0, 5, 4}, {5, 0, 5, 4}, {10, 0, 5, 4}};
        for (int level = 0; level < 3; ++level) {
            const GlyphPacked p = GlyphPackLevel(a.data(), W, H, cells, 3, H, level, 2048);
            const GlyphBand& b = p.bands.at(0);
            const GlyphSlot& s = p.slots[1];   // the empty cell between two solid ones: all of it, ring included, must stay 0
            const int f = 1 << level, cw = (5 + f - 1) / f, ch = (4 + f - 1) / f;
            const int px = int(std::lround(s.u0 * b.width)) - 1, py = int(std::lround(s.v0 * b.height)) - 1;
            long total = 0;
            for (int y = 0; y < ch + 2; ++y) for (int x = 0; x < cw + 2; ++x) total += b.alpha[size_t(py + y) * b.width + size_t(px + x)];
            EXPECT(total == 0, "tight neighbours, level %d: the empty cell picked up %ld", level, total);
        }
    }
    int atlases = 0;
    for (const char* lang : {"zh", "ja", "hi", "ar", "ko", "yue"}) {
        if (!std::filesystem::exists(dir + "/" + lang + ".lang")) continue;
        if (!TypingLanguageSet(lang, dir)) continue;
        if (const auto* a = TypingLanguageAtlas()) { CheckAtlas(lang, *a); ++atlases; }
        if (atlases == 1) {   // ui and names atlases once
            if (const auto* a = TypingUiAtlas()) { CheckAtlas("ui", *a); ++atlases; }
            if (const auto* a = TypingNameAtlas()) { CheckAtlas("names", *a); ++atlases; }
        }
    }
    EXPECT(atlases >= 3, "only %d atlases found", atlases);
    std::printf("glyph_pack_test: %d cells in %d atlases, %d bad\n", g_cells, atlases, g_bad);
    return g_bad ? 1 : 0;
}
