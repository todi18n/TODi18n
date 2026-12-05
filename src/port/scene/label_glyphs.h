#pragma once
// The text of a generated drum label made of the original's own letters: the English PC menu textures (typing_komono_title) hold
// "Arcade mode", "Original mode", "Tutorial mode", "VS CPU mode" ... as 256 x 32 / 64 pictures in one face. Letters are cut out of them at run
// time (so nothing of the original is shipped) and pasted side by side; the one letter the originals lack, f, is a bitmap (lang/label-f.png) made by
// tools/make_label_f.py. All pictures share one coordinate system: rows counted from the top of the band, baseline row 28, x-height rows 13..28.
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
#include "game/typing_language.h"
#include "game/ui_label.h"
#include "render/asset_store.h"
#include "render/png_read.h"

namespace port {
namespace label_glyphs {

constexpr int kBandRows = 48;    // rows the 14-vertex band of the 64-row textures shows (3.329 units); the rest of the picture is unused, as in "Original mode"
constexpr int kRows = kBandRows;
constexpr int kWidth = 256, kHeight = 64;   // size of the finished picture, like Original mode / Password Entry
constexpr int kPad = 2;          // columns around a letter's bright ink that are copied (its outline)
constexpr int kGap = 3;          // empty columns between two letters, as in the originals
constexpr int kSpace = 11;       // between two words
constexpr int kMargin = 6;

struct Spec { char letter; int texture; int x0, x1; int rowMin; };   // bright ink columns of the letter in the texture
// measured on the supplied English PC textures (256 x 32, Original / Password Entry 256 x 64): see docs/tod-parity/config-mode/SPIKES.md
constexpr Spec kLetters[] = {
    {'C', 5, 76, 100, 0},     // "VS CPU mode"
    {'o', 0, 171, 186, 0},    // the o of "Arcade mode"'s mode
    {'n', 1, 107, 120, 0},    // "Original"
    {'i', 1, 70, 76, 0},
    {'g', 1, 80, 93, 0},
    {'a', 1, 124, 134, 0},
    {'u', 2, 48, 61, 11},     // "Tutorial": the u touches the T above it, so only the rows below the T's arm
    {'r', 2, 96, 105, 0},
    {'t', 2, 66, 74, 0},
};
constexpr Spec kModeWord{'*', 0, 144, 218, 0};   // "mode" as a whole, from "Arcade mode"
constexpr int kTextures[4] = {0, 1, 2, 5};          // drum entry keys whose textures are used
constexpr int kTextureRows[4] = {32, 64, 32, 32};

struct Source { const RgbaImage* image = nullptr; };

struct Piece { std::vector<uint8_t> rgba; int w = 0, brightStart = 0, brightEnd = 0, srcCenter = 0; };   // w columns x kRows, upright

inline float Ramp(float x) { const float t = (x - 125.f) / 100.f; return 236.f - 86.f * t * t; }   // the textures' vignette: bright in the middle, dimmer to the ends

inline bool Cut(const RgbaImage& img, int texture, const Spec& spec, Piece& out) {
    const int h = img.height;
    out.w = spec.x1 - spec.x0 + 1 + 2 * kPad;
    out.rgba.assign(size_t(out.w) * kRows * 4, 0);
    for (int ur = spec.rowMin; ur < kRows && ur < h; ++ur) {
        const int y = h - 1 - ur;
        for (int x = 0; x < out.w; ++x) {
            const int sx = spec.x0 - kPad + x;
            if (sx < 0 || sx >= img.width) continue;
            const uint8_t* p = &img.pixels[(size_t(y) * size_t(img.width) + size_t(sx)) * 4];
            std::copy(p, p + 4, &out.rgba[(size_t(ur) * size_t(out.w) + size_t(x)) * 4]);
        }
    }
    out.brightStart = kPad; out.brightEnd = kPad + spec.x1 - spec.x0;
    out.srcCenter = (spec.x0 + spec.x1) / 2;
    // The outline columns around the letter also hold the edges of its neighbours' tall parts (a g's descender, an i's dot): keep only what lies within
    // a few rows of the letter's own bright ink.
    int top = kRows, bottom = -1;
    for (int ur = 0; ur < kRows; ++ur) for (int x = out.brightStart; x <= out.brightEnd; ++x) {
        const uint8_t* p = &out.rgba[(size_t(ur) * size_t(out.w) + size_t(x)) * 4];
        if (p[3] > 200 && p[0] > 90) { top = std::min(top, ur); bottom = std::max(bottom, ur); }
    }
    for (int ur = 0; ur < kRows; ++ur) {
        if (ur >= top - 3 && ur <= bottom + 2) continue;
        for (int x = 0; x < out.w; ++x) if (x < out.brightStart || x > out.brightEnd) out.rgba[(size_t(ur) * size_t(out.w) + size_t(x)) * 4 + 3] = 0;
    }
    (void)texture;
    return true;
}

// The f bitmap: the first and last columns with bright ink give its extent.
inline bool LoadF(Piece& out) {
    PngImage png;
    if (!ReadPngFile(game::TypingLanguageDirectory() + "/label-f.png", png) || png.height != kRows) return false;
    out.w = png.width;
    out.rgba = png.rgba;
    int first = -1, last = -1;
    for (int x = 0; x < png.width; ++x)
        for (int y = 0; y < kRows; ++y) {
            const uint8_t* p = &png.rgba[(size_t(y) * size_t(png.width) + size_t(x)) * 4];
            if (p[3] > 200 && p[0] > 90) { if (first < 0) first = x; last = x; break; }
        }
    if (first < 0) return false;
    out.brightStart = first; out.brightEnd = last;
    out.srcCenter = 125;   // already at the textures' brightest
    return true;
}

// Builds the picture of `text` ("Config mode"); false if a letter is not available or the textures are not the expected ones.
inline bool Build(AssetStore& assets, std::string_view text, game::LabelImage& out) {
    const RgbaImage* images[4] = {};
    for (int i = 0; i < 4; ++i) {
        game::Model m;
        std::string pol;
        const int model = assets.SourceModel(0x13A2 + kTextures[i]);
        if (model <= 0 || !assets.ModelById(uint32_t(model), m, &pol) || m.meshes.empty()) return false;
        images[i] = assets.Texture(pol, m.meshes[0].material.TextureRef());
        if (!images[i] || images[i]->width != 256 || images[i]->height != kTextureRows[i]) return false;   // another edition or a texture pack
    }
    auto image = [&](int texture) { for (int i = 0; i < 4; ++i) if (kTextures[i] == texture) return images[i]; return static_cast<const RgbaImage*>(nullptr); };
    std::vector<Piece> pieces;
    std::vector<int> gaps;   // columns between a piece's bright end and the next piece's bright start
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == ' ') { if (!gaps.empty()) gaps.back() = kSpace; continue; }
        Piece piece;
        if (text.substr(i, 4) == "mode" && (i + 4 == text.size() || text[i + 4] == ' ') && (i == 0 || text[i - 1] == ' ')) {
            Cut(*image(kModeWord.texture), kModeWord.texture, kModeWord, piece);
            i += 3;
        } else if (c == 'f') {
            if (!LoadF(piece)) return false;
        } else {
            const Spec* spec = nullptr;
            for (const auto& s : kLetters) if (s.letter == c) spec = &s;
            if (!spec || !image(spec->texture)) return false;
            Cut(*image(spec->texture), spec->texture, *spec, piece);
        }
        pieces.push_back(std::move(piece));
        gaps.push_back(kGap);
    }
    if (pieces.empty()) return false;
    // positions: the bright ink of a piece starts `gap` columns after the previous one's ended
    std::vector<int> dx(pieces.size());
    int end = kMargin - 1;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const int start = i == 0 ? kMargin : end + 1 + gaps[i - 1];
        dx[i] = start - pieces[i].brightStart;
        end = dx[i] + pieces[i].brightEnd;
    }
    const int ink = end - kMargin + 1;    // columns from the first letter's bright ink to the last one's
    if (ink + 2 * kPad > kWidth) return false;
    const int shift = (kWidth - ink) / 2 - kMargin;   // centre the text in the texture
    for (auto& d : dx) d += shift;
    const int width = kWidth;
    out.width = width; out.height = kHeight;
    std::vector<float> acc(size_t(width) * kHeight * 4, 0.f);   // straight alpha, 0..255
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        // brightness: the textures are brightest in the middle (x about 125) and dimmer toward the ends; a letter takes the level of its new place
        const float rs = Ramp(float(p.srcCenter));
        const float rd = Ramp(float(dx[i] + (p.brightStart + p.brightEnd) / 2));
        const float gain = std::clamp(rd / rs, .6f, 1.5f);
        for (int y = 0; y < kRows; ++y) for (int x = 0; x < p.w; ++x) {
            const int tx = dx[i] + x;
            if (tx < 0 || tx >= width) continue;
            const uint8_t* s = &p.rgba[(size_t(y) * size_t(p.w) + size_t(x)) * 4];
            const float sa = s[3] / 255.f;
            if (sa <= 0) continue;
            float* d = &acc[(size_t(y) * size_t(width) + size_t(tx)) * 4];
            const float da = d[3] / 255.f, oa = sa + da * (1 - sa);
            for (int k = 0; k < 3; ++k) d[k] = (std::min(255.f, float(s[k]) * gain) * sa + d[k] * da * (1 - sa)) / oa;
            d[3] = oa * 255.f;
        }
    }
    out.rgba.resize(acc.size());
    for (size_t i = 0; i < acc.size(); ++i) out.rgba[i] = uint8_t(std::clamp(acc[i] + .5f, 0.f, 255.f));
    return true;
}
}  // namespace label_glyphs
}  // namespace port
