#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>
#include "asset_store.h"

namespace port {

// Statistics for the timing log (TOD_PLAY_TIMING): mip chains taken from a prefetch worker / built on the uploading thread.
inline std::atomic<int> g_mipsPrecomputedUsed{0}, g_mipsBuiltInline{0};

// Smaller texture levels for minified 3D surfaces. Leave level zero byte-for-byte
// intact. Weight RGB by coverage so transparent border colours cannot turn small
// feathers, leaves and effects into bright/dark fringes. Opaque material variants
// average RGB independently: their unused alpha bits must not darken the texture.
inline std::vector<RgbaImage> BuildTextureMips(const RgbaImage& base, bool alphaWeighted = true) {
    std::vector<RgbaImage> levels;
    if (base.noMips) return levels;
    if (base.width <= 0 || base.height <= 0 ||
        base.pixels.size() != static_cast<size_t>(base.width) * base.height * 4) return levels;
    const RgbaImage* src = &base;
    while (src->width > 1 || src->height > 1) {
        RgbaImage dst;
        dst.width = std::max(1, src->width / 2);
        dst.height = std::max(1, src->height / 2);
        dst.pixels.resize(static_cast<size_t>(dst.width) * dst.height * 4);
        for (int y = 0; y < dst.height; ++y) for (int x = 0; x < dst.width; ++x) {
            const int x0 = x * src->width / dst.width, x1 = (x + 1) * src->width / dst.width;
            const int y0 = y * src->height / dst.height, y1 = (y + 1) * src->height / dst.height;
            uint32_t alpha = 0, colour[3] = {};
            for (int sy = y0; sy < y1; ++sy) for (int sx = x0; sx < x1; ++sx) {
                const auto* pixel = &src->pixels[(static_cast<size_t>(sy) * src->width + sx) * 4];
                alpha += pixel[3];
                for (int c = 0; c < 3; ++c) colour[c] += pixel[c] * (alphaWeighted ? pixel[3] : 1);
            }
            auto* pixel = &dst.pixels[(static_cast<size_t>(y) * dst.width + x) * 4];
            const int count = std::max(1, (x1 - x0) * (y1 - y0));   // dst <= src, so never empty
            const uint32_t weight = alphaWeighted ? alpha : static_cast<uint32_t>(count);
            for (int c = 0; c < 3; ++c) pixel[c] = weight ? static_cast<uint8_t>((colour[c] + weight / 2) / weight) : 0;
            pixel[3] = static_cast<uint8_t>((alpha + count / 2) / count);
        }
        levels.push_back(std::move(dst));
        src = &levels.back();
    }
    return levels;
}

// The mip chain a backend uploads: the one a prefetch worker built for these pixels if there is one, else built now into scratch.
inline const std::vector<RgbaImage>& TextureMipsFor(const RgbaImage& base, bool alphaWeighted, std::vector<RgbaImage>& scratch) {
    if (base.mips.has[alphaWeighted ? 1 : 0]) { ++g_mipsPrecomputedUsed; return base.mips.level[alphaWeighted ? 1 : 0]; }
    ++g_mipsBuiltInline;
    scratch = BuildTextureMips(base, alphaWeighted);
    return scratch;
}

// Worker side: build the chains the renderer is going to ask for. The plain one always; the alpha-weighted one (translucent materials) only for an
// image with a pixel that is not opaque - for an opaque one the two differ at most in rounding, and a translucent material that uses it builds its own.
inline void PrecomputeMips(RgbaImage& image) {
    if (image.noMips || image.width <= 0 || image.height <= 0) return;
    image.mips.level[0] = BuildTextureMips(image, false);
    image.mips.has[0] = true;
    bool translucent = false;
    for (size_t i = 3; i < image.pixels.size() && !translucent; i += 4) translucent = image.pixels[i] != 255;
    if (translucent) {
        image.mips.level[1] = BuildTextureMips(image, true);
        image.mips.has[1] = true;
    }
}

} // namespace port
