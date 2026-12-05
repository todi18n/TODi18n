#include "game/glyph_mip.h"
#include <algorithm>

namespace game {
int GlyphMipLevel(float shrink) {
    int level = 0;
    while (level < 3 && shrink >= float(1 << level) * 1.8f) ++level;
    return level;
}

std::vector<uint8_t> GlyphBoxFilter(const uint8_t* alpha, int width, int height, int f) {
    const int w = width / f, h = height / f;
    std::vector<uint8_t> out(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int dy = 0; dy < f; ++dy)
                for (int dx = 0; dx < f; ++dx) sum += alpha[(size_t(y) * f + dy) * size_t(width) + size_t(x) * f + dx];
            out[size_t(y) * w + x] = uint8_t((sum + f * f / 2) / (f * f));
        }
    return out;
}

GlyphPacked GlyphPackLevel(const uint8_t* alpha, int atlasWidth, int atlasHeight, const GlyphCell* cells, size_t count, int box, int level, int maxSide) {
    GlyphPacked out;
    out.slots.assign(count, GlyphSlot{});
    const int f = 1 << level;
    const int ch = (box + f - 1) / f, slotH = ch + 2;
    int width = atlasWidth;
    for (size_t i = 0; i < count; ++i) width = std::max(width, (cells[i].w + f - 1) / f + 2);
    const int rowsPerBand = std::max(1, maxSide / slotH);
    struct Place { size_t index; int row, x; };
    std::vector<Place> places;
    int row = 0, x = 0;
    for (size_t i = 0; i < count; ++i) {
        const GlyphCell& c = cells[i];
        if (c.w <= 0 || c.x < 0 || c.y < 0 || c.x + c.w > atlasWidth || c.y + box > atlasHeight) continue;
        const int slotW = (c.w + f - 1) / f + 2;
        if (x + slotW > width) { x = 0; ++row; }
        places.push_back({i, row, x});
        x += slotW;
    }
    const int rows = row + 1, bandCount = places.empty() ? 0 : (rows + rowsPerBand - 1) / rowsPerBand;
    for (int b = 0; b < bandCount; ++b) {
        GlyphBand band;
        band.width = width;
        band.height = std::min(rowsPerBand, rows - b * rowsPerBand) * slotH;
        band.alpha.assign(size_t(band.width) * size_t(band.height), 0);
        out.bands.push_back(std::move(band));
    }
    std::vector<uint8_t> cell;
    for (const Place& p : places) {
        const GlyphCell& c = cells[p.index];
        const int cw = (c.w + f - 1) / f, band = p.row / rowsPerBand, y0 = (p.row % rowsPerBand) * slotH;
        GlyphBand& target = out.bands[size_t(band)];
        cell.assign(size_t(cw) * f * size_t(ch) * f, 0);   // the cell alone, padded with transparent rows / columns to a multiple of f
        for (int y = 0; y < box; ++y)
            for (int xx = 0; xx < c.w; ++xx) cell[size_t(y) * size_t(cw * f) + size_t(xx)] = alpha[size_t(c.y + y) * size_t(atlasWidth) + size_t(c.x + xx)];
        const std::vector<uint8_t> small = f == 1 ? cell : GlyphBoxFilter(cell.data(), cw * f, ch * f, f);
        for (int y = 0; y < ch; ++y)
            for (int xx = 0; xx < cw; ++xx) target.alpha[size_t(y0 + 1 + y) * size_t(target.width) + size_t(p.x + 1 + xx)] = small[size_t(y) * size_t(cw) + size_t(xx)];
        GlyphSlot& slot = out.slots[p.index];
        slot.band = band;
        slot.u0 = float(p.x + 1) / float(target.width);
        slot.u1 = (float(p.x + 1) + float(c.w) / float(f)) / float(target.width);
        slot.v0 = float(y0 + 1) / float(target.height);
        slot.v1 = (float(y0 + 1) + float(box) / float(f)) / float(target.height);
    }
    return out;
}
}  // namespace game
