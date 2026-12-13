#include "game/menu_text.h"

#include <cstring>

#include "game/tod_tables.h"

namespace game {

namespace {

// Tod_e FUN_0047BCA0 / FUN_0047BEE0 constants (the values at 0x4DA870 / 0x4DA6D8 / 0x4DA534 / 0x4E2178 / 0x4DA4C4 / 0x4F4478 /
// 0x503580 are plain numbers, checked in ~/todi18n-inv/p3/modes/menu_check.py)
constexpr float kCellWidth = 16.0f, kRightEdge = 320.0f, kRightAlign = 8.0f, kLowerDrop = 7.0f, kCGShift = 3.0f, kRowHeight = 24.0f;
constexpr float kDigitOnes = 32.0f;
constexpr int kTildeSprite = 0x86F;

// char -> sprite id (s16 per character code, 0 = none): Tod_e 0x503478; the digit ids at 0x5034D8 are the same table + 0x60
int16_t CharSprite(const ExeImage& exe, int c) { return exe.S16(tod::kMenuCharSpriteTable + static_cast<uint32_t>(c) * 2); }
int16_t DigitSprite(const ExeImage& exe, int d) { return exe.S16(tod::kMenuCharSpriteTable + 0x60 + static_cast<uint32_t>(d) * 2); }

// 0x00488000(id, x, y, depth, sx, sy, rot, alpha, flags): skipped for id < 0; flags 0x2000 = tinted with the light
// colour 0x004AA0A0 set before the draw.
void Spr(std::vector<SpriteDef>& out, int id, float x, float y, float depth, float sx, float sy, int rot, float alpha,
         uint32_t flags, const float tint[3]) {
    if (id < 0) return;
    SpriteDef d;
    d.id = id;
    d.x = x;
    d.y = y;
    d.depth = depth;
    d.sx = sx;
    d.sy = sy;
    d.rot = rot;
    d.alpha = alpha;
    d.blend = -1;
    d.flags = flags;
    if (flags & 0x2000) {
        d.tinted = true;
        memcpy(d.tint, tint, sizeof(d.tint));
    }
    out.push_back(d);
}

}  // namespace

namespace {

// The glyph loop of Tod_e FUN_0047BCA0 from a pixel position: the cell advance, the lower-case drop and the
// 'C' / 'G' shift are the original's at scale 1 (MenuText) and scale with the glyphs otherwise.
void MenuGlyphs(const ExeImage& exe, float px, float py, const std::string& s, uint32_t flags, float scale, float advance,
                std::vector<SpriteDef>& out) {
    float depth = 1.0f, alpha = 1.0f;
    if (flags & 8) alpha = 0.5f;
    float tint[3] = { 1.0f, 1.0f, 1.0f };
    if (flags & 0x10) {
        tint[1] = tint[2] = 0.0f;
    }
    if (flags & 0x40) tint[0] = tint[1] = tint[2] = 0.6f;
    if (flags & 0x100) depth = 0.9f;
    for (char c : s) {
        float gx = px, gy = py;
        int id = -1;
        const bool lower = c >= 'a' && c <= 'z', upper = c > '@' && c < '[';
        if (lower) {
            gy = py + kLowerDrop * scale;
            id = CharSprite(exe, c);
        } else if (upper) {
            id = CharSprite(exe, c);
            if ((c == 'C' || c == 'G') && !(flags & 0x80)) gx = px - kCGShift * scale;
        } else if (c == '~') {
            id = kTildeSprite;
        } else if (CharSprite(exe, static_cast<uint8_t>(c)) != 0) {
            id = CharSprite(exe, static_cast<uint8_t>(c));
        }
        if (id != -1 || lower || upper || c == '~') Spr(out, id, gx, gy, depth, scale, scale, 1, alpha, 0x2000, tint);
        px = px + advance;
    }
}

}  // namespace

// Tod_e FUN_0047BCA0
void MenuText(const ExeImage& exe, float x, float y, const std::string& s, uint32_t flags, std::vector<SpriteDef>& out) {
    const float cw = kCellWidth;
    float scale = 1.0f;
    float px = (flags & 2) ? kRightEdge - static_cast<float>(static_cast<int>(s.size())) * kRightAlign : x * cw;
    float py = y * kRowHeight;
    if (flags & 4) {  // raw position, glyphs at 0.8 (the advance stays one cell)
        scale = 0.8f;
        px = x;
        py = y;
    }
    // flags 4: the original scales the glyphs but not the lower-case drop / 'C' shift: pass scale 1 for those
    if (scale != 1.0f) {
        std::vector<SpriteDef> tmp;
        MenuGlyphs(exe, px, py, s, flags, 1.0f, cw, tmp);
        for (auto& d : tmp) {
            d.sx = d.sy = scale;
            out.push_back(d);
        }
        return;
    }
    MenuGlyphs(exe, px, py, s, flags, 1.0f, cw, out);
}

float MenuTextAdvance(const ExeImage& exe, float scale) { return kCellWidth * scale; }

void MenuTextScaled(const ExeImage& exe, float px, float py, const std::string& s, uint32_t flags, float scale,
                    std::vector<SpriteDef>& out) {
    MenuGlyphs(exe, px, py, s, flags & ~6u, scale, MenuTextAdvance(exe, scale), out);
}

// Tod_e FUN_0047BEE0: four digits (the thousands one cell left of x), leading zeros skipped
void MenuNum(const ExeImage& exe, float x, float y, int v, std::vector<SpriteDef>& out) {
    const float cw = kCellWidth;
    x = x * cw;
    y = y * kRowHeight;
    const float white[3] = { 1.0f, 1.0f, 1.0f };
    int d = (v % 10000) / 1000;
    if (0 < d) Spr(out, DigitSprite(exe, d), x - cw, y, 1, 1, 1, 0, 1, 0, white);
    d = (v % 1000) / 100;
    if (0 < d || 99 < v) Spr(out, DigitSprite(exe, d), x, y, 1, 1, 1, 0, 1, 0, white);
    d = (v % 100) / 10;
    if (0 < d || 99 < v) Spr(out, DigitSprite(exe, d), x + cw, y, 1, 1, 1, 0, 1, 0, white);
    Spr(out, DigitSprite(exe, v % 10), x + kDigitOnes, y, 1, 1, 1, 0, 1, 0, white);
}

// Tod_e FUN_0047C0E0: tiles 0x8A..0x9D
void MenuBackground(std::vector<SpriteDef>& out) {
    int id = 0x8A;
    for (int y = 0; id < 0x9E; y += 0x80) {
        for (int x = 0; x < 0x280; x += 0x80) {
            SpriteDef d;
            d.id = id++;
            d.x = static_cast<float>(x);
            d.y = static_cast<float>(y);
            d.depth = 200.0f;
            out.push_back(d);
        }
    }
}

}  // namespace game
