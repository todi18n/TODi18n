#include "render/key_label_font.h"

#include "game/typing_language.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

namespace port {
namespace {
constexpr int kCell = 64, kColumns = 8;
struct Pt { float x, y; };
using Stroke = std::vector<Pt>;
using Glyph = std::vector<Stroke>;

// Points of an elliptical arc; angles in degrees, 0 = right, 90 = down (y grows downwards), a1 may be below a0.
Stroke Arc(float cx, float cy, float rx, float ry, float a0, float a1, int steps = 16) {
    Stroke s;
    for (int i = 0; i <= steps; ++i) {
        const float a = (a0 + (a1 - a0) * float(i) / float(steps)) * 3.14159265f / 180.f;
        s.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    return s;
}
Glyph WithDots(Glyph g) { g.push_back({{.31f, .07f}}); g.push_back({{.69f, .07f}}); return g; }  // a one-point stroke is a round dot

// Hangul compatibility jamo (U+3131..) for the Korean 2-set keyboard, drawn from strokes in the same glyph box as the Latin capitals
// (x .1 .. .9, y .22 .. 1.0): the consonants as their basic shapes, the doubled ones as two narrowed copies, the vowels as stems with ticks.
Glyph Narrow(const Glyph& g, float offset) {  // squeeze a glyph to about half the width, shifted by `offset`
    Glyph r;
    for (const Stroke& st : g) { Stroke n; for (Pt p : st) n.push_back({offset + p.x * .48f, p.y}); r.push_back(n); }
    return r;
}
Glyph Both(const Glyph& g) { Glyph r = Narrow(g, 0.f), b = Narrow(g, .52f); r.insert(r.end(), b.begin(), b.end()); return r; }
void AddHangulJamo(std::map<uint32_t, Glyph>& t) {
    const Glyph g = {{{.2f, .25f}, {.8f, .25f}, {.8f, 1.f}}};                         // ㄱ
    const Glyph d = {{{.8f, .25f}, {.2f, .25f}, {.2f, 1.f}, {.8f, 1.f}}};              // ㄷ
    const Glyph b = {{{.25f, .22f}, {.25f, 1.f}, {.75f, 1.f}, {.75f, .22f}}, {{.25f, .6f}, {.75f, .6f}}};  // ㅂ
    const Glyph s = {{{.48f, .25f}, {.18f, 1.f}}, {{.42f, .55f}, {.82f, 1.f}}};       // ㅅ
    const Glyph j = {{{.2f, .25f}, {.8f, .25f}}, {{.5f, .25f}, {.5f, .4f}, {.2f, 1.f}}, {{.45f, .62f}, {.8f, 1.f}}};  // ㅈ
    t[0x3131] = g; t[0x3132] = Both(g);
    t[0x3134] = {{{.2f, .25f}, {.2f, 1.f}, {.8f, 1.f}}};
    t[0x3137] = d; t[0x3138] = Both(d);
    t[0x3139] = {{{.2f, .22f}, {.8f, .22f}, {.8f, .6f}, {.2f, .6f}, {.2f, 1.f}, {.8f, 1.f}}};
    t[0x3141] = {{{.2f, .28f}, {.8f, .28f}, {.8f, 1.f}, {.2f, 1.f}, {.2f, .28f}}};
    t[0x3142] = b; t[0x3143] = Both(b);
    t[0x3145] = s; t[0x3146] = Both(s);
    t[0x3147] = {Arc(.5f, .63f, .3f, .35f, 0, 360, 24)};
    t[0x3148] = j; t[0x3149] = Both(j);
    t[0x314A] = {{{.38f, .1f}, {.62f, .1f}}, {{.5f, .1f}, {.5f, .26f}}, {{.2f, .32f}, {.8f, .32f}}, {{.5f, .32f}, {.5f, .46f}, {.2f, 1.f}}, {{.45f, .66f}, {.8f, 1.f}}};  // ㅊ
    t[0x314B] = {{{.2f, .25f}, {.8f, .25f}, {.8f, 1.f}}, {{.2f, .62f}, {.8f, .62f}}};
    t[0x314C] = {{{.8f, .22f}, {.2f, .22f}, {.2f, 1.f}, {.8f, 1.f}}, {{.2f, .6f}, {.7f, .6f}}};
    t[0x314D] = {{{.15f, .25f}, {.85f, .25f}}, {{.15f, 1.f}, {.85f, 1.f}}, {{.36f, .25f}, {.36f, 1.f}}, {{.64f, .25f}, {.64f, 1.f}}};
    t[0x314E] = {{{.38f, .1f}, {.62f, .1f}}, {{.2f, .3f}, {.8f, .3f}}, Arc(.5f, .74f, .26f, .24f, 0, 360, 20)};
    // vowels: a stem with ticks to the right (ㅏ ㅑ), to the left (ㅓ ㅕ), or on a bar (ㅗ ㅛ ㅜ ㅠ ㅡ); ㅐ ㅔ ㅒ ㅖ add a second stem
    const Stroke stem = {{.4f, .2f}, {.4f, 1.f}};
    t[0x314F] = {stem, {{.4f, .6f}, {.8f, .6f}}};
    t[0x3151] = {stem, {{.4f, .46f}, {.8f, .46f}}, {{.4f, .78f}, {.8f, .78f}}};
    t[0x3153] = {{{.6f, .2f}, {.6f, 1.f}}, {{.2f, .6f}, {.6f, .6f}}};
    t[0x3155] = {{{.6f, .2f}, {.6f, 1.f}}, {{.2f, .46f}, {.6f, .46f}}, {{.2f, .78f}, {.6f, .78f}}};
    t[0x3163] = {{{.5f, .2f}, {.5f, 1.f}}};
    const Stroke second = {{.76f, .2f}, {.76f, 1.f}};
    t[0x3150] = {{{.2f, .2f}, {.2f, 1.f}}, {{.2f, .6f}, {.5f, .6f}}, second};
    t[0x3152] = {{{.2f, .2f}, {.2f, 1.f}}, {{.2f, .46f}, {.5f, .46f}}, {{.2f, .78f}, {.5f, .78f}}, second};
    t[0x3154] = {{{.5f, .2f}, {.5f, 1.f}}, {{.14f, .6f}, {.5f, .6f}}, second};
    t[0x3156] = {{{.5f, .2f}, {.5f, 1.f}}, {{.14f, .46f}, {.5f, .46f}}, {{.14f, .78f}, {.5f, .78f}}, second};
    t[0x3157] = {{{.12f, .88f}, {.88f, .88f}}, {{.5f, .5f}, {.5f, .88f}}};
    t[0x315B] = {{{.12f, .88f}, {.88f, .88f}}, {{.34f, .5f}, {.34f, .88f}}, {{.66f, .5f}, {.66f, .88f}}};
    t[0x315C] = {{{.12f, .4f}, {.88f, .4f}}, {{.5f, .4f}, {.5f, .84f}}};
    t[0x3160] = {{{.12f, .4f}, {.88f, .4f}}, {{.34f, .4f}, {.34f, .84f}}, {{.66f, .4f}, {.66f, .84f}}};
    t[0x3161] = {{{.12f, .64f}, {.88f, .64f}}};
}

const std::map<uint32_t, Glyph>& Glyphs() {
    static const std::map<uint32_t, Glyph> table = [] {
        std::map<uint32_t, Glyph> t;
        const Glyph u = [] { Stroke s = {{.2f, .22f}, {.2f, .7f}}; for (auto p : Arc(.5f, .7f, .3f, .27f, 180, 0)) s.push_back(p); s.push_back({.8f, .22f}); return Glyph{s}; }();
        const Glyph o = {Arc(.5f, .61f, .31f, .39f, 0, 360, 24)};
        const Glyph a = {{{.12f, 1.f}, {.5f, .22f}, {.88f, 1.f}}, {{.27f, .76f}, {.73f, .76f}}};
        t['Z'] = {{{.18f, .22f}, {.82f, .22f}, {.18f, 1.f}, {.82f, 1.f}}};
        t['Y'] = {{{.12f, .22f}, {.5f, .62f}, {.88f, .22f}}, {{.5f, .62f}, {.5f, 1.f}}};
        t['U'] = u; t[0xDC] = WithDots(u);
        t['O'] = o; t[0xD6] = WithDots(o);
        t['A'] = a; t[0xC4] = WithDots(a);
        // lower case ä ö ü: x-height letters with their dots just above, clearly smaller than Ä Ö Ü
        const Glyph la = {Arc(.43f, .72f, .24f, .26f, 0, 360, 20), {{.67f, .46f}, {.67f, 1.f}}};
        const Glyph lo = {Arc(.5f, .72f, .29f, .27f, 0, 360, 20)};
        const Glyph lu = [] { Stroke s = {{.24f, .46f}, {.24f, .76f}}; for (auto p : Arc(.5f, .76f, .26f, .24f, 180, 0, 12)) s.push_back(p); s.push_back({.76f, .46f}); return Glyph{s, {{.76f, .46f}, {.76f, 1.f}}}; }();
        auto lowDots = [](Glyph g) { g.push_back({{.33f, .22f}}); g.push_back({{.67f, .22f}}); return g; };
        t[0xE4] = lowDots(la); t[0xF6] = lowDots(lo); t[0xFC] = lowDots(lu);
        // ß: the stem rises into a hook whose belly closes into the lower bowl
        t[0xDF] = {{{.24f, 1.f}, {.24f, .42f}, {.3f, .27f}, {.44f, .19f}, {.6f, .22f}, {.69f, .33f}, {.66f, .45f}, {.54f, .53f}, {.46f, .56f},
                    {.58f, .58f}, {.72f, .66f}, {.77f, .8f}, {.7f, .94f}, {.54f, 1.f}, {.38f, .99f}}};
        // French (AZERTY): letters, digits and signs the caps show there
        t['Q'] = {Arc(.5f, .61f, .31f, .39f, 0, 360, 24), {{.58f, .78f}, {.88f, 1.06f}}};
        t['W'] = {{{.06f, .22f}, {.29f, 1.f}, {.5f, .5f}, {.71f, 1.f}, {.94f, .22f}}};
        t['M'] = {{{.12f, 1.f}, {.12f, .22f}, {.5f, .72f}, {.88f, .22f}, {.88f, 1.f}}};
        t['0'] = {Arc(.5f, .61f, .3f, .39f, 0, 360, 24)};
        t['1'] = {{{.26f, .4f}, {.56f, .22f}, {.56f, 1.f}}};
        const Glyph two = [] { Stroke s = Arc(.5f, .4f, .3f, .18f, 180, 360, 12); s.insert(s.end(), {{.74f, .6f}, {.2f, 1.f}, {.84f, 1.f}}); return Glyph{s}; }();
        t['2'] = two;
        t['3'] = {[] { Stroke s = Arc(.47f, .37f, .3f, .15f, 200, 450, 14); for (auto p : Arc(.47f, .76f, .33f, .24f, -90, 160, 14)) s.push_back(p); return s; }()};
        t['4'] = {{{.68f, 1.f}, {.68f, .22f}, {.1f, .8f}, {.9f, .8f}}};
        t['5'] = {[] { Stroke s = {{.8f, .22f}, {.25f, .22f}, {.22f, .55f}}; for (auto p : Arc(.48f, .76f, .32f, .24f, -110, 150, 14)) s.push_back(p); return s; }()};
        t['6'] = {Arc(.5f, .72f, .3f, .28f, 0, 360, 24), {{.78f, .3f}, {.6f, .2f}, {.4f, .24f}, {.25f, .45f}, {.2f, .72f}}};
        t['7'] = {{{.15f, .22f}, {.85f, .22f}, {.4f, 1.f}}};
        t['8'] = {Arc(.5f, .4f, .24f, .18f, 0, 360, 20), Arc(.5f, .76f, .3f, .24f, 0, 360, 20)};
        t['9'] = {Arc(.5f, .5f, .3f, .28f, 0, 360, 24), {{.22f, .92f}, {.4f, 1.02f}, {.6f, .98f}, {.75f, .77f}, {.8f, .5f}}};
        t['!'] = {{{.5f, .22f}, {.5f, .74f}}, {{.5f, .97f}}};
        t[','] = {{{.5f, .88f}, {.42f, 1.05f}}};
        t['.'] = {{{.5f, .96f}}};
        t['%'] = {Arc(.28f, .36f, .14f, .14f, 0, 360, 12), Arc(.72f, .86f, .14f, .14f, 0, 360, 12), {{.8f, .22f}, {.2f, 1.f}}};
        t['$'] = {{{.74f, .34f}, {.62f, .24f}, {.42f, .22f}, {.28f, .34f}, {.32f, .5f}, {.5f, .6f}, {.7f, .7f}, {.72f, .86f}, {.58f, .98f}, {.36f, .96f}, {.24f, .84f}},
                  {{.5f, .12f}, {.5f, 1.08f}}};
        {   // ²: a small 2 at the top
            Glyph sq;
            for (const Stroke& st : two) { Stroke n; for (Pt q : st) n.push_back({.5f + (q.x - .5f) * .55f, .22f + (q.y - .22f) * .5f}); sq.push_back(n); }
            t[0xB2] = sq;
        }
        t[0xA8] = {{{.33f, .3f}}, {{.67f, .3f}}};
        t[0xA3] = {{{.76f, .32f}, {.66f, .22f}, {.5f, .2f}, {.4f, .3f}, {.4f, .7f}, {.28f, 1.f}, {.8f, 1.f}}, {{.22f, .6f}, {.62f, .6f}}};
        t[0xB5] = {{{.22f, .46f}, {.22f, 1.15f}}, [] { Stroke s = {{.22f, .46f}, {.22f, .76f}}; for (auto p : Arc(.5f, .76f, .28f, .24f, 180, 0, 12)) s.push_back(p); return s; }(), {{.78f, .46f}, {.78f, 1.f}}};
        const Glyph le = [] { Stroke s = {{.22f, .72f}, {.78f, .72f}}; for (auto p : Arc(.5f, .72f, .28f, .26f, 0, -315, 18)) s.push_back(p); return Glyph{s}; }();
        const Glyph lc = {Arc(.52f, .72f, .28f, .26f, -40, -320, 18)};
        auto with = [](Glyph g, const Stroke& extra) { g.push_back(extra); return g; };
        const Stroke grave = {{.4f, .12f}, {.58f, .32f}}, acute = {{.6f, .12f}, {.42f, .32f}};
        t[0xE9] = with(le, acute); t[0xE8] = with(le, grave); t[0xE0] = with(la, grave); t[0xF9] = with(lu, grave);
        t[0xE7] = with(lc, {{.5f, 1.f}, {.46f, 1.12f}});
        // Georgian (Mkhedruli) letters of the ge keyboard: simplified strokes, body .38 .. .86, ascenders to .16, descenders to 1.04
        {
            auto bowl = [](float cx, float cy, float rx, float ry) { return Arc(cx, cy, rx, ry, 0, 360, 22); };
            const Stroke cup = [] { Stroke c = {{.22f, .38f}, {.78f, .38f}}; return c; }();
            const Stroke spiral = Arc(.5f, .62f, .25f, .24f, 25, -255, 20);
            auto cupArc = [](float cx, float cy, float rx, float ry) { return Arc(cx, cy, rx, ry, 0, 180, 14); };
            t[0x10D0] = {Arc(.55f, .62f, .25f, .24f, -120, 220, 20), {{.2f, .4f}, {.34f, .42f}, {.4f, .5f}}};
            t[0x10D1] = {{{.72f, .16f}, {.46f, .18f}, {.3f, .32f}, {.28f, .68f}}, bowl(.52f, .68f, .24f, .17f)};
            t[0x10D2] = {Arc(.48f, .5f, .24f, .12f, -160, 100, 12), Arc(.48f, .74f, .28f, .12f, -80, 170, 12)};
            t[0x10D3] = {bowl(.45f, .62f, .23f, .24f), {{.45f, .38f}, {.62f, .26f}, {.84f, .16f}}};
            t[0x10D4] = {Arc(.52f, .62f, .27f, .24f, -30, -330, 20), {{.77f, .62f}, {.5f, .62f}}};
            t[0x10D5] = {Arc(.45f, .62f, .24f, .24f, -100, 230, 20)};
            t[0x10D6] = {{{.2f, .4f}, {.74f, .4f}, {.3f, .72f}}, Arc(.5f, .76f, .28f, .1f, -100, 170, 12)};
            t[0x10D7] = {bowl(.5f, .62f, .28f, .26f), {{.32f, .62f}, {.68f, .62f}}};
            t[0x10D8] = {cup, cupArc(.5f, .54f, .27f, .32f)};
            t[0x10D9] = {{{.28f, .16f}, {.28f, .78f}}, {{.28f, .52f}, {.5f, .42f}, {.72f, .5f}, {.74f, .7f}, {.5f, .86f}, {.3f, .8f}}};
            t[0x10DA] = {{{.22f, .18f}, {.36f, .44f}, {.46f, .7f}}, bowl(.58f, .7f, .2f, .16f), {{.78f, .7f}, {.82f, .44f}}};
            t[0x10DB] = {Arc(.5f, .52f, .26f, .15f, 0, 360, 20), {{.5f, .67f}, {.5f, 1.04f}}};
            t[0x10DC] = {{{.26f, .16f}, {.26f, .72f}}, bowl(.5f, .72f, .24f, .14f)};
            t[0x10DD] = {bowl(.5f, .62f, .27f, .25f), {{.22f, .4f}, {.3f, .34f}}};
            t[0x10DE] = {bowl(.45f, .62f, .23f, .24f), {{.68f, .62f}, {.68f, 1.04f}}};
            t[0x10DF] = {{{.75f, .16f}, {.45f, .18f}, {.3f, .36f}, {.5f, .5f}, {.68f, .62f}, {.62f, .82f}, {.45f, .9f}, {.3f, 1.04f}}};
            t[0x10E0] = {{{.3f, .38f}, {.3f, 1.04f}}, {{.3f, .42f}, {.5f, .38f}, {.7f, .48f}, {.7f, .7f}, {.5f, .82f}, {.3f, .8f}}};
            t[0x10E1] = {spiral};
            t[0x10E2] = {{{.25f, .38f}, {.75f, .38f}}, {{.5f, .38f}, {.5f, .86f}, {.34f, .94f}}};
            t[0x10E3] = {cup, cupArc(.5f, .54f, .27f, .32f), {{.77f, .38f}, {.77f, 1.04f}}};
            t[0x10E4] = {bowl(.5f, .62f, .26f, .24f), {{.5f, .16f}, {.5f, 1.04f}}};
            t[0x10E5] = {bowl(.5f, .58f, .22f, .2f), {{.5f, .78f}, {.5f, 1.04f}}, {{.26f, .3f}, {.5f, .38f}}};
            t[0x10E6] = {bowl(.5f, .55f, .24f, .17f), {{.74f, .55f}, {.74f, .95f}, {.5f, 1.04f}, {.3f, .96f}}};
            t[0x10E7] = {{{.24f, .38f}, {.24f, .56f}}, cupArc(.5f, .56f, .26f, .28f), {{.76f, .38f}, {.76f, .98f}, {.62f, 1.06f}}};
            t[0x10E8] = {{{.2f, .38f}, {.2f, .86f}, {.8f, .86f}, {.8f, .38f}}, {{.5f, .38f}, {.5f, .86f}}};
            t[0x10E9] = {{{.25f, .38f}, {.25f, .6f}, {.72f, .6f}}, {{.72f, .38f}, {.72f, .86f}}};
            t[0x10EA] = {{{.25f, .38f}, {.25f, .56f}}, cupArc(.5f, .56f, .25f, .26f), {{.75f, .38f}, {.75f, .56f}}, {{.5f, .86f}, {.5f, 1.04f}}};
            t[0x10EB] = {bowl(.43f, .62f, .22f, .22f), {{.65f, .38f}, {.65f, 1.04f}}, {{.65f, .38f}, {.84f, .2f}}};
            { Glyph w = {spiral, {{.45f, .16f}, {.45f, .32f}}}; t[0x10EC] = w; w.push_back({{.5f, .86f}, {.5f, 1.04f}}); t[0x10ED] = w; }
            t[0x10EE] = {{{.25f, .4f}, {.75f, .86f}}, {{.75f, .4f}, {.25f, .86f}}};
            t[0x10EF] = {{{.7f, .16f}, {.7f, .9f}, {.5f, 1.04f}, {.3f, .96f}}, {{.3f, .4f}, {.7f, .4f}}};
            t[0x10F0] = {{{.3f, .16f}, {.3f, .86f}}, {{.3f, .56f}, {.5f, .4f}, {.7f, .5f}, {.7f, .86f}}};
        }
        t['\\'] = {{{.2f, .22f}, {.8f, 1.f}}};
        t['|'] = {{{.5f, .14f}, {.5f, 1.1f}}};
        t[0xEC] = {{{.5f, .46f}, {.5f, 1.f}}, grave};
        t[0xF2] = with(lo, grave);
        // Spanish
        const Glyph ln = [] { Stroke s = {{.25f, .46f}, {.25f, 1.f}, {.25f, .62f}}; for (auto p : Arc(.5f, .66f, .25f, .2f, 180, 360, 12)) s.push_back(p); s.push_back({.75f, 1.f}); return Glyph{s}; }();
        const Glyph bigN = {{{.15f, 1.f}, {.15f, .22f}, {.85f, 1.f}, {.85f, .22f}}};
        const Glyph bigC = {Arc(.52f, .61f, .33f, .39f, -40, -320, 20)};
        const Stroke tildeMark = {{.25f, .3f}, {.4f, .16f}, {.6f, .3f}, {.75f, .16f}}, cedilla = {{.5f, 1.f}, {.46f, 1.12f}};
        t[0xF1] = with(ln, tildeMark); t[0xD1] = with(bigN, {{.22f, .1f}, {.38f, -.04f}, {.62f, .1f}, {.78f, -.04f}}); t[0xC7] = with(bigC, cedilla);
        t[0xBA] = {Arc(.5f, .4f, .22f, .2f, 0, 360, 16), {{.25f, .75f}, {.75f, .75f}}};
        t[0xAA] = {Arc(.45f, .4f, .2f, .2f, 0, 360, 16), {{.65f, .22f}, {.65f, .6f}}, {{.25f, .75f}, {.75f, .75f}}};
        t[0xA1] = {{{.5f, .22f}}, {{.5f, .48f}, {.5f, 1.f}}};
        t[0xBF] = {{{.5f, 1.f}}, {{.5f, .74f}, {.5f, .6f}, {.4f, .5f}, {.32f, .38f}, {.4f, .26f}, {.54f, .21f}, {.68f, .28f}}};
        t[0xB7] = {{{.5f, .62f}}};
        t['['] = {{{.7f, .2f}, {.36f, .2f}, {.36f, 1.05f}, {.7f, 1.05f}}};
        t[']'] = {{{.3f, .2f}, {.64f, .2f}, {.64f, 1.05f}, {.3f, 1.05f}}};
        t['{'] = {{{.7f, .2f}, {.52f, .25f}, {.52f, .55f}, {.3f, .62f}, {.52f, .7f}, {.52f, 1.f}, {.7f, 1.05f}}};
        t['}'] = {{{.3f, .2f}, {.48f, .25f}, {.48f, .55f}, {.7f, .62f}, {.48f, .7f}, {.48f, 1.f}, {.3f, 1.05f}}};
        // Romanian Standard: ă â î ș ț and capitals, „ ”
        {
            const Glyph& bigA = a;
            const Stroke breveLo = Arc(.5f, .12f, .18f, .09f, 180, 0, 10), breveUp = Arc(.5f, -.02f, .2f, .09f, 180, 0, 10);
            const Stroke circLo = {{.32f, .3f}, {.5f, .14f}, {.68f, .3f}}, circUp = {{.28f, .14f}, {.5f, -.03f}, {.72f, .14f}};
            const Stroke commaLo = {{.6f, 1.05f}, {.54f, 1.16f}};
            const Glyph bigI = {{{.5f, .22f}, {.5f, 1.f}}, {{.32f, .22f}, {.68f, .22f}}, {{.32f, 1.f}, {.68f, 1.f}}};
            const Glyph smallI = {{{.5f, .46f}, {.5f, 1.f}}};
            const Stroke sCurve = {{.76f, .32f}, {.64f, .23f}, {.46f, .21f}, {.3f, .29f}, {.27f, .43f}, {.4f, .55f}, {.6f, .63f}, {.74f, .75f}, {.7f, .91f}, {.52f, .99f}, {.32f, .96f}, {.21f, .84f}};
            Stroke sSmall; for (Pt q : sCurve) sSmall.push_back({q.x, .46f + (q.y - .22f) * .69f});
            const Glyph bigT = {{{.15f, .22f}, {.85f, .22f}}, {{.5f, .22f}, {.5f, 1.f}}};
            const Glyph smallT = {{{.5f, .3f}, {.5f, .9f}, {.6f, 1.f}, {.76f, .98f}}, {{.28f, .5f}, {.74f, .5f}}};
            t[0x102] = with(bigA, breveUp); t[0xC2] = with(bigA, circUp);
            t[0x103] = with(la, breveLo);   t[0xE2] = with(la, circLo);
            t[0xCE] = with(bigI, circUp);   t[0xEE] = with(smallI, circLo);
            t[0x218] = Glyph{sCurve, commaLo}; t[0x219] = Glyph{sSmall, commaLo};
            t[0x21A] = with(bigT, commaLo);    t[0x21B] = with(smallT, {{.58f, 1.05f}, {.52f, 1.16f}});
            t[0x201E] = {{{.46f, .82f}, {.38f, 1.04f}}, {{.74f, .82f}, {.66f, 1.04f}}};
            t[0x201D] = {{{.42f, .22f}, {.34f, .44f}}, {{.7f, .22f}, {.62f, .44f}}};
        }
        // Turkish: s-cedilla, g-breve, dotted / dotless i (upper and lower case)
        {
            const Stroke bigS = {{.74f, .3f}, {.64f, .2f}, {.46f, .2f}, {.3f, .28f}, {.28f, .42f}, {.4f, .55f}, {.6f, .64f}, {.74f, .76f}, {.7f, .92f}, {.5f, 1.f}, {.3f, .98f}, {.2f, .88f}};
            Stroke smallS; for (Pt q : bigS) smallS.push_back({.5f + (q.x - .5f) * .8f, .46f + (q.y - .2f) * .675f});
            const Stroke cedillaS = {{.5f, 1.f}, {.46f, 1.12f}};
            t[0x15E] = {bigS, cedillaS}; t[0x15F] = {smallS, cedillaS};
            const Stroke breveHigh = Arc(.5f, .0f, .22f, .13f, 30, 150, 8), breveLow = Arc(.5f, .17f, .2f, .12f, 30, 150, 8);
            t[0x11E] = {Arc(.52f, .61f, .33f, .39f, -40, -320, 20), {{.55f, .65f}, {.88f, .65f}, {.88f, .9f}}, breveHigh};
            t[0x11F] = {Arc(.43f, .72f, .24f, .26f, 0, 360, 20), {{.67f, .46f}, {.67f, .98f}, {.6f, 1.1f}, {.4f, 1.14f}}, breveLow};
            t[0x130] = {{{.5f, .22f}, {.5f, 1.f}}, {{.5f, .07f}}};
            t[0x131] = {{{.5f, .46f}, {.5f, 1.f}}};
        }
        // Portuguese
        t[0xAB] = {{{.5f, .34f}, {.2f, .62f}, {.5f, .9f}}, {{.8f, .34f}, {.5f, .62f}, {.8f, .9f}}};
        t[0xBB] = {{{.2f, .34f}, {.5f, .62f}, {.2f, .9f}}, {{.5f, .34f}, {.8f, .62f}, {.5f, .9f}}};
        t['<'] = {{{.74f, .3f}, {.26f, .62f}, {.74f, .94f}}};
        t['>'] = {{{.26f, .3f}, {.74f, .62f}, {.26f, .94f}}};
        t[0x2190] = {{{.88f, .5f}, {.12f, .5f}}, {{.36f, .28f}, {.12f, .5f}, {.36f, .72f}}};  // backspace arrow
        t[0x21B5] = {{{.86f, .2f}, {.86f, .62f}, {.14f, .62f}}, {{.36f, .42f}, {.14f, .62f}, {.36f, .82f}}};  // enter arrow
        t[0x21E7] = {{{.5f, .18f}, {.12f, .6f}, {.32f, .6f}, {.32f, 1.f}, {.68f, 1.f}, {.68f, .6f}, {.88f, .6f}, {.5f, .18f}}};  // shift arrow
        t['#'] = {{{.38f, .22f}, {.3f, 1.f}}, {{.7f, .22f}, {.62f, 1.f}}, {{.14f, .48f}, {.9f, .48f}}, {{.1f, .78f}, {.86f, .78f}}};
        t['^'] = {{{.24f, .68f}, {.5f, .36f}, {.76f, .68f}}};
        t[0xB4] = {{{.6f, .36f}, {.4f, .74f}}};
        t['`'] = {{{.4f, .36f}, {.6f, .74f}}};
        t['-'] = {{{.2f, .64f}, {.8f, .64f}}};
        t['_'] = {{{.1f, 1.f}, {.9f, 1.f}}};
        t['+'] = {{{.2f, .64f}, {.8f, .64f}}, {{.5f, .34f}, {.5f, .94f}}};
        t['*'] = {{{.5f, .3f}, {.5f, .84f}}, {{.24f, .43f}, {.76f, .71f}}, {{.76f, .43f}, {.24f, .71f}}};
        t['/'] = {{{.2f, 1.f}, {.8f, .2f}}};
        t['('] = {Arc(.85f, .62f, .45f, .52f, 140, 220, 12)};
        t[')'] = {Arc(.15f, .62f, .45f, .52f, -40, 40, 12)};
        t['='] = {{{.2f, .5f}, {.8f, .5f}}, {{.2f, .8f}, {.8f, .8f}}};
        t['&'] = {{{.86f, 1.f}, {.3f, .42f}, {.25f, .3f}, {.35f, .2f}, {.5f, .2f}, {.62f, .3f}, {.55f, .45f}, {.3f, .65f}, {.22f, .8f}, {.3f, .95f},
                    {.5f, 1.f}, {.68f, .92f}, {.86f, .7f}}};
        t['?'] = {{{.25f, .36f}, {.32f, .26f}, {.46f, .21f}, {.6f, .26f}, {.68f, .36f}, {.6f, .5f}, {.5f, .6f}, {.5f, .74f}}, {{.5f, .97f}}};
        t[';'] = {{{.5f, .66f}}, {{.5f, .9f}, {.44f, 1.02f}}};
        t[':'] = {{{.5f, .66f}}, {{.5f, .96f}}};
        t['\''] = {{{.5f, .22f}, {.5f, .5f}}};
        t['"'] = {{{.34f, .22f}, {.34f, .5f}}, {{.66f, .22f}, {.66f, .5f}}};
        // JIS keyboard: @ (ring with a hook) and ~ (tilde)
        t['@'] = {Arc(.5f, .62f, .4f, .4f, 20, 360, 24), Arc(.5f, .64f, .15f, .17f, 0, 360, 16), {{.65f, .5f}, {.65f, .74f}, {.74f, .8f}, {.8f, .74f}, {.8f, .62f}}};
        t['~'] = {{{.12f, .72f}, {.28f, .55f}, {.44f, .62f}, {.56f, .78f}, {.72f, .84f}, {.88f, .66f}}};
        t[0xB0] = {Arc(.5f, .36f, .17f, .17f, 0, 360, 16)};
        // §: two stacked S curves
        t[0xA7] = {{{.72f, .3f}, {.62f, .16f}, {.42f, .12f}, {.28f, .22f}, {.3f, .38f}, {.5f, .5f}, {.7f, .62f}, {.72f, .78f}, {.58f, .88f}, {.38f, .84f}, {.28f, .7f}},
                   {{.3f, .38f}, {.28f, .46f}, {.34f, .54f}}, {{.7f, .62f}, {.72f, .54f}, {.66f, .46f}}};
        t[0xD7] = {{{.24f, .4f}, {.76f, .9f}}, {{.76f, .4f}, {.24f, .9f}}};  // ×
        t[0xF7] = {{{.2f, .65f}, {.8f, .65f}}, {{.5f, .36f}}, {{.5f, .94f}}};  // ÷
        // Yoruba (ng yoruba): E O S with a dot below (Q X V positions)
        {
            const Stroke dotBelow = {{.5f, 1.14f}};
            const Glyph bigE = {{{.78f, .22f}, {.24f, .22f}, {.24f, 1.f}, {.78f, 1.f}}, {{.24f, .6f}, {.7f, .6f}}};
            const Glyph bigS = {{{.78f, .34f}, {.66f, .24f}, {.46f, .22f}, {.28f, .3f}, {.26f, .46f}, {.4f, .58f}, {.6f, .66f}, {.76f, .76f}, {.74f, .9f}, {.58f, .99f}, {.36f, .98f}, {.22f, .86f}}};
            auto below = [&](Glyph g) { g.push_back(dotBelow); return g; };
            t[0x1EB8] = below(bigE); t[0x1ECC] = below(o); t[0x1E62] = below(bigS);
            t[0x1EB9] = below(le); t[0x1ECD] = below(lo);
            t[0x1E63] = below({{{.7f, .5f}, {.6f, .42f}, {.45f, .4f}, {.3f, .47f}, {.3f, .58f}, {.45f, .66f}, {.62f, .73f}, {.68f, .85f}, {.55f, .97f}, {.36f, .98f}, {.26f, .9f}}});
        }
        // Russian (JCUKEN) capitals, drawn in the same stroke style; the Latin look-alikes get their own code points
        {
            const Stroke tail = {{.8f, 1.f}, {.8f, 1.1f}};
            auto bowl = [](float x, float y0, float y1, float rx, float to) {  // a half ellipse bulging right from (x, y0) to (x, y1), ending back at x = to
                Stroke s = {{to, y0}, {x, y0}};
                for (auto q : Arc(x, (y0 + y1) / 2, rx, (y1 - y0) / 2, -90, 90, 12)) s.push_back(q);
                s.push_back({to, y1});
                return s;
            };
            const Glyph ruE = {{{.8f, .22f}, {.2f, .22f}, {.2f, 1.f}, {.8f, 1.f}}, {{.2f, .61f}, {.65f, .61f}}};
            t[0x410] = t['A'];
            t[0x411] = {{{.82f, .22f}, {.2f, .22f}, {.2f, 1.f}}, bowl(.45f, .56f, 1.f, .32f, .2f)};
            t[0x412] = {{{.2f, .22f}, {.2f, 1.f}}, bowl(.52f, .22f, .6f, .27f, .2f), bowl(.54f, .6f, 1.f, .29f, .2f)};
            t[0x413] = {{{.2f, 1.f}, {.2f, .22f}, {.8f, .22f}}};
            t[0x414] = {{{.32f, .22f}, {.78f, .22f}, {.78f, .88f}}, {{.32f, .22f}, {.27f, .6f}, {.2f, .88f}}, {{.1f, .88f}, {.9f, .88f}}, {{.12f, .88f}, {.12f, 1.07f}}, {{.88f, .88f}, {.88f, 1.07f}}};
            t[0x415] = ruE;
            t[0x401] = with(ruE, {{.33f, .07f}}); t[0x401].push_back({{.67f, .07f}});
            t[0x416] = {{{.5f, .22f}, {.5f, 1.f}}, {{.1f, .22f}, {.5f, .61f}, {.1f, 1.f}}, {{.9f, .22f}, {.5f, .61f}, {.9f, 1.f}}, {{.1f, .61f}, {.9f, .61f}}};
            t[0x417] = t['3'];
            const Glyph ruI = {{{.18f, .22f}, {.18f, 1.f}, {.82f, .22f}, {.82f, 1.f}}};
            t[0x418] = ruI; t[0x419] = with(ruI, Arc(.5f, .02f, .2f, .12f, 20, 160, 8));
            t[0x41A] = {{{.2f, .22f}, {.2f, 1.f}}, {{.82f, .22f}, {.2f, .68f}}, {{.4f, .55f}, {.84f, 1.f}}};
            t[0x41B] = {{{.12f, 1.f}, {.35f, .22f}, {.85f, .22f}, {.85f, 1.f}}};
            t[0x41C] = t['M'];
            t[0x41D] = {{{.18f, .22f}, {.18f, 1.f}}, {{.82f, .22f}, {.82f, 1.f}}, {{.18f, .61f}, {.82f, .61f}}};
            t[0x41E] = o;
            t[0x41F] = {{{.18f, 1.f}, {.18f, .22f}, {.82f, .22f}, {.82f, 1.f}}};
            t[0x420] = {[] { Stroke s = {{.2f, 1.f}, {.2f, .22f}, {.55f, .22f}}; for (auto q : Arc(.55f, .43f, .27f, .21f, -90, 90, 12)) s.push_back(q); s.push_back({.2f, .64f}); return s; }()};
            t[0x421] = {Arc(.52f, .61f, .33f, .39f, -40, -320, 20)};
            t[0x422] = {{{.1f, .22f}, {.9f, .22f}}, {{.5f, .22f}, {.5f, 1.f}}};
            t[0x423] = {{{.12f, .22f}, {.52f, .76f}}, {{.88f, .22f}, {.34f, 1.1f}}};
            t[0x424] = {{{.5f, .1f}, {.5f, 1.12f}}, Arc(.5f, .61f, .32f, .22f, 0, 360, 24)};
            t[0x425] = {{{.15f, .22f}, {.85f, 1.f}}, {{.85f, .22f}, {.15f, 1.f}}};
            t[0x426] = {{{.15f, .22f}, {.15f, .88f}, {.8f, .88f}, {.8f, .22f}}, tail};
            t[0x427] = {{{.18f, .22f}, {.18f, .45f}, {.28f, .58f}, {.5f, .64f}, {.82f, .6f}}, {{.82f, .22f}, {.82f, 1.f}}};
            t[0x428] = {{{.1f, .22f}, {.1f, 1.f}, {.9f, 1.f}, {.9f, .22f}}, {{.5f, .22f}, {.5f, 1.f}}};
            t[0x429] = {{{.08f, .22f}, {.08f, .88f}, {.84f, .88f}, {.84f, .22f}}, {{.46f, .22f}, {.46f, .88f}}, {{.84f, .88f}, {.84f, 1.08f}}};
            t[0x42A] = {{{.05f, .22f}, {.3f, .22f}, {.3f, 1.f}}, bowl(.52f, .58f, 1.f, .3f, .3f)};
            t[0x42B] = {{{.12f, .22f}, {.12f, 1.f}}, bowl(.4f, .58f, 1.f, .27f, .12f), {{.86f, .22f}, {.86f, 1.f}}};
            t[0x42C] = {{{.2f, .22f}, {.2f, 1.f}}, bowl(.5f, .58f, 1.f, .3f, .2f)};
            t[0x42D] = {Arc(.48f, .61f, .33f, .39f, 220, 500, 20), {{.34f, .61f}, {.8f, .61f}}};
            t[0x42E] = {{{.12f, .22f}, {.12f, 1.f}}, {{.12f, .61f}, {.32f, .61f}}, Arc(.62f, .61f, .26f, .39f, 0, 360, 24)};
            t[0x42F] = {[] { Stroke s = {{.8f, 1.f}, {.8f, .22f}, {.45f, .22f}}; for (auto q : Arc(.45f, .43f, .27f, .21f, 270, 90, 12)) s.push_back(q); s.push_back({.8f, .64f}); return s; }(), {{.45f, .64f}, {.2f, 1.f}}};
            t[0x2116] = {{{.06f, 1.f}, {.06f, .22f}, {.42f, 1.f}, {.42f, .22f}}, Arc(.72f, .45f, .14f, .17f, 0, 360, 14), {{.56f, .88f}, {.88f, .88f}}};
        }
        AddHangulJamo(t);
        return t;
    }();
    return table;
}

float DistanceToSegment(Pt p, Pt a, Pt b) {
    const float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    float t = l2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    const float ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
    return std::sqrt(ex * ex + ey * ey);
}
}  // namespace

bool KeyLabelFont::Has(uint32_t codePoint) { return Glyphs().count(codePoint) != 0; }

// Bitmap glyphs of a script (tools/make_keycaps.py "KCP1": count, cell size, code points, zero-run packed 8-bit cells) into an alpha atlas.
void KeyLabelFont::UseLanguageGlyphs(std::string_view languageCode, const std::string& directory) {
    if (capsCode_ == languageCode) return;
    capsCode_ = std::string(languageCode);
    capsNow_ = nullptr;
    if (capsCode_.empty()) return;
    if (const auto have = caps_.find(capsCode_); have != caps_.end()) { capsNow_ = &have->second; return; }
    std::ifstream in(directory + "/" + capsCode_ + ".keycaps", std::ios::binary);
    if (!in) return;
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() < 12 || data.compare(0, 4, "KCP1") != 0) return;
    uint32_t count, cell;
    std::memcpy(&count, data.data() + 4, 4); std::memcpy(&cell, data.data() + 8, 4);
    if (cell != kCell || count == 0 || count > 4096 || data.size() < 12 + size_t(count) * 4) return;
    std::vector<uint8_t> alpha;
    alpha.reserve(size_t(count) * kCell * kCell);
    const size_t total = size_t(count) * kCell * kCell;
    for (size_t at = 12 + size_t(count) * 4; at < data.size() && alpha.size() < total;) {
        const unsigned token = static_cast<unsigned char>(data[at++]);
        if (token >= 128) alpha.insert(alpha.end(), token - 127, 0);
        else {
            if (at + token + 1 > data.size()) return;
            alpha.insert(alpha.end(), data.begin() + long(at), data.begin() + long(at + token + 1));
            at += token + 1;
        }
    }
    if (alpha.size() != total) return;
    Caps& caps = caps_[capsCode_];
    RgbaImage& capsAtlas_ = caps.atlas;
    const int rows = (int(count) + kColumns * 2 - 1) / (kColumns * 2);
    capsAtlas_.width = kColumns * 2 * kCell; capsAtlas_.height = rows * kCell;
    capsAtlas_.pixels.assign(size_t(capsAtlas_.width) * size_t(capsAtlas_.height) * 4, 255);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t code; std::memcpy(&code, data.data() + 12 + size_t(i) * 4, 4);
        caps.slot[code] = int(i);
        const int cx = int(i) % (kColumns * 2) * kCell, cy = int(i) / (kColumns * 2) * kCell;
        for (int py = 0; py < kCell; ++py) for (int px = 0; px < kCell; ++px)
            capsAtlas_.pixels[(size_t(cy + py) * size_t(capsAtlas_.width) + size_t(cx + px)) * 4 + 3] = alpha[size_t(i) * kCell * kCell + size_t(py) * kCell + size_t(px)];
    }
    capsNow_ = &caps;
}

void KeyLabelFont::Build() {
    built_ = true;
    const auto& glyphs = Glyphs();
    const int rows = (int(glyphs.size()) + kColumns - 1) / kColumns;
    atlas_.width = kColumns * kCell; atlas_.height = rows * kCell;
    atlas_.pixels.assign(size_t(atlas_.width) * size_t(atlas_.height) * 4, 255);
    constexpr float margin = .12f, half = .085f;  // glyph box inside the cell; stroke half width in glyph units
    int slot = 0;
    for (const auto& [code, glyph] : glyphs) {
        const int cx = slot % kColumns * kCell, cy = slot / kColumns * kCell;
        for (int py = 0; py < kCell; ++py) for (int px = 0; px < kCell; ++px) {
            const Pt p = {((float(px) + .5f) / kCell - margin) / (1 - 2 * margin), ((float(py) + .5f) / kCell - margin) / (1 - 2 * margin)};
            float d = 9.f;
            for (const auto& stroke : glyph) {
                if (stroke.size() == 1) d = std::min(d, std::hypot(p.x - stroke[0].x, p.y - stroke[0].y) - .02f);
                for (size_t i = 0; i + 1 < stroke.size(); ++i) d = std::min(d, DistanceToSegment(p, stroke[i], stroke[i + 1]));
            }
            const float edge = 1.2f / (kCell * (1 - 2 * margin));  // one pixel of antialiasing
            const float alpha = std::clamp((half - d) / edge + .5f, 0.f, 1.f);
            atlas_.pixels[(size_t(cy + py) * size_t(atlas_.width) + size_t(cx + px)) * 4 + 3] = uint8_t(alpha * 255.f + .5f);
        }
        ++slot;
    }
}

void KeyLabelFont::Append(const std::vector<game::WorldHud::KeyLabel>& labels, std::vector<ModelRenderer::SpriteDraw>& out, float hs, uint32_t listPriority) {
    if (labels.empty()) return;
    if (!built_) Build();
    const auto& glyphs = Glyphs();
    size_t order = 0;
    auto quad = [&](float x0, float y0, float x1, float y1, uint32_t color, float u0, float v0, float u1, float v1, float depth, bool textured,
                    const RgbaImage* image = nullptr) {
        ModelRenderer::SpriteDraw s{};
        if (textured) { s.texture = image ? image : &atlas_; s.linear = true; }
        s.depth = depth - float(order++) * .00000001f;
        s.key = 0x80000000u | listPriority; s.isp = 0xE4000000; s.tsp = 0x94918000;
        const float xs[] = {x0, x0, x1, x1}, ys[] = {y0, y1, y0, y1}, us[] = {u0, u0, u1, u1}, vs[] = {v0, v1, v0, v1};
        for (int i = 0; i < 4; ++i) s.v[i] = {320 + (xs[i] - 320) * hs, ys[i], 0, 1, color, 0, us[i], vs[i]};
        out.push_back(s);
    };
    for (const auto& l : labels) {
        if (l.bgW > 0) quad(l.x - l.bgW / 2, l.y - l.bgH / 2, l.x + l.bgW / 2, l.y + l.bgH / 2, l.bg, 0, 0, 1, 1, .0042f, false);
        const auto it = glyphs.find(l.glyph);
        if (it == glyphs.end()) {
            if (!capsNow_) continue;
            const RgbaImage& capsAtlas_ = capsNow_->atlas;
            const auto bit = capsNow_->slot.find(l.glyph);
            if (bit == capsNow_->slot.end()) continue;
            const float bside = l.h * 1.5f;  // the baked glyphs fill .1 .. .9 of their cell
            const int columns = kColumns * 2;
            const float bu0 = float(bit->second % columns * kCell) / float(capsAtlas_.width), bv0 = float(bit->second / columns * kCell) / float(capsAtlas_.height);
            quad(l.x - bside / 2, l.y - bside / 2, l.x + bside / 2, l.y + bside / 2, l.color, bu0, bv0, bu0 + float(kCell) / float(capsAtlas_.width),
                 bv0 + float(kCell) / float(capsAtlas_.height), .0040f, true, &capsNow_->atlas);
            continue;
        }
        const int slot = int(std::distance(glyphs.begin(), it));
        const float side = l.h * 1.25f;  // the glyph box is 1.0 high, its capitals span .22 .. 1.0, in a cell with a margin
        const float u0 = float(slot % kColumns * kCell) / float(atlas_.width), v0 = float(slot / kColumns * kCell) / float(atlas_.height);
        const float u1 = u0 + float(kCell) / float(atlas_.width), v1 = v0 + float(kCell) / float(atlas_.height);
        const float cy = l.y - (.61f - .5f) * side;  // the capitals' centre sits on the label position
        quad(l.x - side / 2, cy - side / 2, l.x + side / 2, cy + side / 2, l.color, u0, v0, u1, v1, .0040f, true);
    }
}
}  // namespace port
