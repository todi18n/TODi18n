// Configuration Mode text layout (config_ui_layout.cpp): every symbol of every symbol language (ja zh yue wuu ...) in the small
// regular lines of the editor ("Symbols now: X", "Symbols: X", "Old: X reading") must come out as exactly the symbol's own glyph and
// nothing else (s41: a stray "I" was drawn before some hanzi). Usage: config_ui_layout_test <lang dir>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <filesystem>
#include <string>
#include "game/config_ui_layout.h"
#include "game/glyph_mip.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"

using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static void Utf8(std::string& s, char32_t c) {
    if (c < 0x80) s += char(c);
    else if (c < 0x800) { s += char(0xC0 | (c >> 6)); s += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += char(0xE0 | (c >> 12)); s += char(0x80 | ((c >> 6) & 63)); s += char(0x80 | (c & 63)); }
    else { s += char(0xF0 | (c >> 18)); s += char(0x80 | ((c >> 12) & 63)); s += char(0x80 | ((c >> 6) & 63)); s += char(0x80 | (c & 63)); }
}


// What the renderer does with a glyph drawn `size` px tall: one bilinear lookup per screen pixel in the atlas copy that
// GlyphMipLevel picks (forceLevel >= 0: that copy). Compared with the exact area average of the full-size glyph, which is what a
// correctly minified glyph looks like. Returns the mean absolute difference (0..255) and how much ink the render has relative to the reference.
struct Look { double error, ink; };
static Look Render(const TypingGlyphAtlas& a, const std::vector<uint8_t> (&levels)[4], int glyph, int size, int forceLevel) {
    const auto& r = a.rects[size_t(glyph)];
    const float shrink = float(a.fontSize) / float(size);   // atlas px per screen px (the game scales the box by size / fontSize)
    const int level = forceLevel >= 0 ? forceLevel : GlyphMipLevel(shrink);
    const int f = 1 << level;
    // the band texture: this glyph's whole row of the atlas (boxHeight is divisible by 8 for every atlas that is installed)
    const std::vector<uint8_t>& tex = levels[level];
    const int tw = a.width / f, th = a.height / f;
    const int W = int(std::ceil(r.w / shrink)), H = int(std::ceil(a.boxHeight / shrink));
    double err = 0, inkR = 0, inkS = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            // reference: mean over the source area of this dest pixel
            double sum = 0, n = 0;
            for (int sy = int(std::floor(y * shrink)); sy < std::min(int(std::ceil((y + 1) * shrink)), a.boxHeight); ++sy)
                for (int sx = int(std::floor(x * shrink)); sx < std::min(int(std::ceil((x + 1) * shrink)), int(r.w)); ++sx) { sum += a.alpha[size_t(r.y + sy) * a.width + r.x + sx]; n += 1; }
            const double ref = n ? sum / n : 0;
            // bilinear sample at the pixel centre, in texels of the copy
            const double u = (r.x + (x + .5) * shrink) / f - .5, v = (r.y + (y + .5) * shrink) / f - .5;
            const int x0 = int(std::floor(u)), y0 = int(std::floor(v));
            const double fx = u - x0, fy = v - y0;
            const auto at = [&](int xx, int yy) { return double(tex[size_t(std::clamp(yy, 0, th - 1)) * tw + size_t(std::clamp(xx, 0, tw - 1))]); };
            const double got = at(x0, y0) * (1 - fx) * (1 - fy) + at(x0 + 1, y0) * fx * (1 - fy) + at(x0, y0 + 1) * (1 - fx) * fy + at(x0 + 1, y0 + 1) * fx * fy;
            err += std::fabs(got - ref); inkR += ref; inkS += got;
        }
    return {err / double(W * H), inkR > 0 ? inkS / inkR : 1};
}

static int g_checked = 0, g_bad = 0;
static const double kMaxError = 30;   // mean alpha error per pixel (of 255)

// `prefix` Latin pieces followed by exactly the symbol's glyph from the language atlas.
static void CheckLine(const std::string& lang, const std::string& prefix, char32_t cp, bool bold) {
    std::string text = prefix;
    Utf8(text, cp);
    const auto pieces = ui::Layout(text, bold);
    ++g_checked;
    const int want = TypingLanguageSymbolGlyph(cp);
    bool ok = want >= 0 && pieces.size() == prefix.size() + 1;
    if (ok) {
        for (size_t i = 0; i < prefix.size(); ++i) ok = ok && !pieces[i].language && !pieces[i].names && pieces[i].cp == char32_t((unsigned char)prefix[i]);
        const auto& last = pieces.back();
        ok = ok && last.language && last.glyph == want && last.cp == cp;
    }
    if (!ok) {
        ++g_bad;
        std::fprintf(stderr, "%s: U+%04X after \"%s\" bold=%d: %zu pieces (want %zu):", lang.c_str(), unsigned(cp), prefix.c_str(), bold, pieces.size(), prefix.size() + 1);
        for (const auto& p : pieces) std::fprintf(stderr, " [g%d %s cp=%X]", p.glyph, p.language ? "lang" : p.names ? "names" : "ui", unsigned(p.cp));
        std::fprintf(stderr, "\n");
    }
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    int languages = 0;
    for (const char* lang : {"ja", "zh", "yue", "wuu"}) {
        if (!std::filesystem::exists(dir + "/" + lang + ".lang")) continue;
        CHECK(TypingLanguageSet(lang, dir));
        const auto list = TypingLanguageSymbolList();
        if (list.empty()) continue;
        ++languages;
        const auto* atlas = TypingLanguageAtlas();
        CHECK(atlas && atlas->boxHeight % 8 == 0 && atlas->width % 8 == 0 && atlas->height % 8 == 0);
        std::vector<uint8_t> levels[4];
        for (int l = 0; l < 4; ++l) levels[l] = l ? GlyphBoxFilter(atlas->alpha.data(), atlas->width, atlas->height, 1 << l) : atlas->alpha;
        double worst = 0, worstRaw = 0, sumGood = 0, sumRaw = 0; int count = 0; char32_t worstCp = 0, worstRawCp = 0;
        for (const char32_t cp : list) {
            const int g = TypingLanguageSymbolGlyph(cp);
            for (const int size : {15, 19, 22}) {
                const Look good = Render(*atlas, levels, g, size, -1), raw = Render(*atlas, levels, g, size, 0);
                if (good.error > worst) { worst = good.error; worstCp = cp; }
                if (raw.error > worstRaw) { worstRaw = raw.error; worstRawCp = cp; }
                ++g_checked;
                sumGood += good.error; sumRaw += raw.error; ++count;
                if (cp == 0x4E34 && size == 15) std::printf("%s: U+4E34 at 15 px: error %.2f, without the smaller copies %.2f\n", lang, good.error, raw.error);
                if (good.error > raw.error * 1.15 + 2 || good.error > kMaxError || good.ink < .8 || good.ink > 1.25) {
                    ++g_bad;
                    std::fprintf(stderr, "%s: U+%04X at %d px: error %.2f, ink %.2f of the reference\n", lang, unsigned(cp), size, good.error, good.ink);
                }
            }
        }
        if (sumGood > sumRaw * .85) { ++g_bad; std::fprintf(stderr, "%s: smaller copies do not improve the minification (%.2f vs %.2f)\n", lang, sumGood / count, sumRaw / count); }
        std::printf("%s: %zu symbols, worst minification error %.2f (U+%04X); without the smaller copies %.2f (U+%04X)\n", lang, list.size(), worst, unsigned(worstCp), worstRaw, unsigned(worstRawCp));
        for (const char32_t cp : list) {
            for (const bool bold : {false, true}) {
                CheckLine(lang, "", cp, bold);
                CheckLine(lang, "Symbols now: ", cp, bold);
                CheckLine(lang, "Symbols: ", cp, bold);
                CheckLine(lang, "Old: ", cp, bold);
            }
        }
    }
    CHECK(languages >= 1);
    std::printf("config_ui_layout_test: %d lines in %d languages, %d bad\n", g_checked, languages, g_bad);
    return g_bad ? 1 : 0;
}
