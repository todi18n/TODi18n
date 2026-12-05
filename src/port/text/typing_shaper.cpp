#include "port/text/typing_shaper.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>
#include <hb.h>
#include <hb-ot.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "port/text/third_party/stb_truetype.h"

namespace port {
namespace {
constexpr int kSub = 16;   // outline units per pixel: coordinates stay small enough for stb_truetype's 16-bit vertices

struct Font {
    hb_blob_t* blob = nullptr;
    hb_face_t* face = nullptr;
    hb_font_t* font = nullptr;
    Font() = default;
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    ~Font() {   // the cache lives to process exit; releasing here keeps LeakSanitizer quiet
        hb_font_destroy(font);
        hb_face_destroy(face);
        hb_blob_destroy(blob);
    }
};
std::map<std::string, Font> g_fonts;

hb_font_t* OpenFont(const std::string& path, int size) {
    auto it = g_fonts.find(path);
    if (it == g_fonts.end()) {
        it = g_fonts.try_emplace(path).first;
        Font& f = it->second;
        f.blob = hb_blob_create_from_file_or_fail(path.c_str());
        if (f.blob) {
            f.face = hb_face_create(f.blob, 0);
            f.font = hb_font_create(f.face);
            hb_ot_font_set_funcs(f.font);
        }
    }
    if (!it->second.font) return nullptr;
    hb_font_set_scale(it->second.font, size * kSub, size * kSub);
    return it->second.font;
}

struct Outline {
    std::vector<stbtt_vertex> v;
    float dx = 0, dy = 0;   // pen position (outline units)
    float x = 0, y = 0;     // current point
};

short Short(float f) { return short(std::lround(std::clamp(f, -32000.f, 32000.f))); }

void Add(Outline& o, unsigned char type, float x, float y, float cx = 0, float cy = 0, float cx1 = 0, float cy1 = 0) {
    stbtt_vertex v{};
    v.type = type;
    v.x = Short(x + o.dx); v.y = Short(y + o.dy);
    v.cx = Short(cx + o.dx); v.cy = Short(cy + o.dy);
    v.cx1 = Short(cx1 + o.dx); v.cy1 = Short(cy1 + o.dy);
    o.v.push_back(v);
}

hb_draw_funcs_t* DrawFuncs() {
    static hb_draw_funcs_t* funcs = [] {
        hb_draw_funcs_t* f = hb_draw_funcs_create();
        hb_draw_funcs_set_move_to_func(f, [](hb_draw_funcs_t*, void* d, hb_draw_state_t*, float x, float y, void*) {
            auto& o = *static_cast<Outline*>(d); Add(o, STBTT_vmove, x, y); o.x = x; o.y = y; }, nullptr, nullptr);
        hb_draw_funcs_set_line_to_func(f, [](hb_draw_funcs_t*, void* d, hb_draw_state_t*, float x, float y, void*) {
            auto& o = *static_cast<Outline*>(d); Add(o, STBTT_vline, x, y); o.x = x; o.y = y; }, nullptr, nullptr);
        hb_draw_funcs_set_quadratic_to_func(f, [](hb_draw_funcs_t*, void* d, hb_draw_state_t*, float cx, float cy, float x, float y, void*) {
            auto& o = *static_cast<Outline*>(d); Add(o, STBTT_vcurve, x, y, cx, cy); o.x = x; o.y = y; }, nullptr, nullptr);
        hb_draw_funcs_set_cubic_to_func(f, [](hb_draw_funcs_t*, void* d, hb_draw_state_t*, float c1x, float c1y, float c2x, float c2y, float x, float y, void*) {
            auto& o = *static_cast<Outline*>(d); Add(o, STBTT_vcubic, x, y, c1x, c1y, c2x, c2y); o.x = x; o.y = y; }, nullptr, nullptr);
        hb_draw_funcs_set_close_path_func(f, [](hb_draw_funcs_t*, void*, hb_draw_state_t*, void*) {}, nullptr, nullptr);
        hb_draw_funcs_make_immutable(f);
        return f;
    }();
    return funcs;
}

// Coverage of the outlines in a width x height strip; the pen origin of the outlines lands at (originX, baseline).
std::vector<uint8_t> Rasterize(const Outline& o, int width, int height, int originX, int baseline) {
    std::vector<uint8_t> pixels(size_t(width) * size_t(height), 0);
    if (o.v.empty()) return pixels;
    stbtt__bitmap bm{width, height, width, pixels.data()};
    stbtt_Rasterize(&bm, 0.35f, const_cast<stbtt_vertex*>(o.v.data()), int(o.v.size()), 1.f / kSub, 1.f / kSub,
                    float(originX), float(baseline), 0, 0, 1, nullptr);
    return pixels;
}
}  // namespace

bool ShapeTypingText(const game::TypingShapeJob& job, game::TypingShapeResult& out) {
    hb_font_t* font = OpenFont(job.fontPath, job.size);
    if (!font || job.text.empty() || job.height <= 0) return false;
    std::u32string text = job.text;
    const bool bare = text.back() == U'\x1';
    if (bare) text.pop_back();
    Outline outline;
    float advance = 0;
    if (bare) {
        // a sign on its own: no shaping, centred in a box of at least two thirds of the font size
        for (const char32_t c : text) {
            hb_codepoint_t g = 0;
            if (!hb_font_get_nominal_glyph(font, hb_codepoint_t(c), &g)) continue;
            outline.dx = advance;
            hb_font_draw_glyph(font, g, DrawFuncs(), &outline);
            advance += float(hb_font_get_glyph_h_advance(font, g));
        }
        const int canvasW = 4 * job.size, origin = 2 * job.size;
        const auto canvas = Rasterize(outline, canvasW, job.height, origin, job.baseline);
        int x0 = canvasW, x1 = -1;
        for (int y = 0; y < job.height; ++y)
            for (int x = 0; x < canvasW; ++x)
                if (canvas[size_t(y) * canvasW + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
        if (x1 < 0) { out.width = std::max(1, job.size * 2 / 3); out.alpha.assign(size_t(out.width) * size_t(job.height), 0); return true; }
        const int inkW = x1 - x0 + 1;
        out.width = std::max(job.size * 2 / 3, inkW + 2 * job.pad);
        out.alpha.assign(size_t(out.width) * size_t(job.height), 0);
        const int left = (out.width - inkW) / 2;
        for (int y = 0; y < job.height; ++y)
            for (int x = 0; x < inkW; ++x) out.alpha[size_t(y) * out.width + left + x] = canvas[size_t(y) * canvasW + x0 + x];
        return true;
    }
    hb_buffer_t* buf = hb_buffer_create();
    for (const char32_t c : text) hb_buffer_add(buf, hb_codepoint_t(c), 0);
    hb_buffer_set_content_type(buf, HB_BUFFER_CONTENT_TYPE_UNICODE);
    if (!job.languageTag.empty()) hb_buffer_set_language(buf, hb_language_from_string(job.languageTag.c_str(), -1));
    hb_buffer_guess_segment_properties(buf);
    hb_shape(font, buf, nullptr, 0);
    unsigned count = 0;
    const hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buf, &count);
    const hb_glyph_position_t* pos = hb_buffer_get_glyph_positions(buf, &count);
    for (unsigned i = 0; i < count; ++i) {
        outline.dx = advance + float(pos[i].x_offset);
        outline.dy = float(pos[i].y_offset);
        hb_font_draw_glyph(font, info[i].codepoint, DrawFuncs(), &outline);
        advance += float(pos[i].x_advance);
    }
    hb_buffer_destroy(buf);
    out.width = int(advance / kSub) + 2 * job.pad + 8;
    out.alpha = Rasterize(outline, out.width, job.height, job.pad, job.baseline);
    return true;
}

void InstallTypingShaper() { game::TypingLanguageSetShaper(ShapeTypingText); }
}  // namespace port
