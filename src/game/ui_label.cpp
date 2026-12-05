#include "game/ui_label.h"
#include <algorithm>
#include <cmath>
#include "game/typing_language.h"
#include "game/typing_names.h"

namespace game {

std::string_view LabelText(int number) {
    static const char* const kLabels[] = {"Config mode"};
    return number >= 0 && number < int(sizeof(kLabels) / sizeof(kLabels[0])) ? kLabels[number] : "";
}

LabelImage RenderLabel(std::string_view text, int height) {
    LabelImage out;
    const auto* atlas = TypingUiAtlas();
    if (!atlas) return out;
    const float size = float(height) * .90f;   // font size in px: capitals about .6 of the height
    const float s = size / float(atlas->fontSize);
    struct Glyph { int id; float x; };
    std::vector<Glyph> glyphs;
    float width = 0;
    for (size_t i = 0; i < text.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(text, i, cp);
        if (!n) { ++i; continue; }
        i += n;
        int g = TypingUiSerifGlyph(cp);
        if (g < 0) g = TypingUiSerifGlyph('?');
        if (g < 0) continue;
        glyphs.push_back({g, width});
        width += float(atlas->rects[size_t(g)].w) * s;
    }
    const int pad = std::max(4, height / 8);
    out.width = int(std::ceil(width)) + 2 * pad;
    out.height = height;
    std::vector<float> mask(size_t(out.width) * size_t(height), 0.f);
    const float baseline = float(height) * .70f;
    for (const auto& gl : glyphs) {
        const auto& r = atlas->rects[size_t(gl.id)];
        const int x0 = int(std::floor(gl.x)) + pad, y0 = int(std::floor(baseline - float(atlas->baseline) * s));
        const int w = int(std::ceil(float(r.w) * s)) + 1, h = int(std::ceil(float(atlas->boxHeight) * s)) + 1;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const int dx = x0 + x, dy = y0 + y;
            if (dx < 0 || dx >= out.width || dy < 0 || dy >= height) continue;
            // bilinear sample of the glyph box at 1/s
            const float sx = (float(x) + .5f) / s - .5f, sy = (float(y) + .5f) / s - .5f;
            const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
            const float fx = sx - float(ix), fy = sy - float(iy);
            auto at = [&](int px, int py) -> float {
                if (px < 0 || px >= r.w || py < 0 || py >= atlas->boxHeight) return 0.f;
                return float(atlas->alpha[size_t(r.y + py) * size_t(atlas->width) + size_t(r.x + px)]) / 255.f;
            };
            const float a = at(ix, iy) * (1 - fx) * (1 - fy) + at(ix + 1, iy) * fx * (1 - fy) + at(ix, iy + 1) * (1 - fx) * fy + at(ix + 1, iy + 1) * fx * fy;
            float& m = mask[size_t(dy) * size_t(out.width) + size_t(dx)];
            m = std::max(m, a);
        }
    }
    // outline: the dark halo is the mask grown by two pixels
    const int radius = std::max(2, height / 28);
    out.rgba.assign(size_t(out.width) * size_t(height) * 4, 0);
    for (int y = 0; y < height; ++y) for (int x = 0; x < out.width; ++x) {
        float halo = 0;
        for (int dy = -radius; dy <= radius; ++dy) for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy > radius * radius) continue;
            const int px = x + dx, py = y + dy;
            if (px < 0 || px >= out.width || py < 0 || py >= height) continue;
            halo = std::max(halo, mask[size_t(py) * size_t(out.width) + size_t(px)]);
        }
        const float ink = mask[size_t(y) * size_t(out.width) + size_t(x)];
        const float alpha = std::max(ink, halo * .85f);
        uint8_t* p = &out.rgba[(size_t(y) * size_t(out.width) + size_t(x)) * 4];
        const uint8_t v = uint8_t(255.f * ink);   // white where inked, black in the halo
        p[0] = p[1] = p[2] = v;
        p[3] = uint8_t(255.f * std::min(1.f, alpha));
    }
    return out;
}

}  // namespace game
