// game::World - the typed credits roll of Typing of the Dead's Arcade ending (Todus.exe: setup 0x41ED60, timeline task
// 0x41F050, line tasks 0x41F7D0 / 0x41F8F0, password card 0x41FC70). Decoded in docs/tod-parity/credits/CREDITS-SPEC.md.
// Ported: the phase timeline, the 21 typed lines with the original slide / sink motion, the headings, the capsule hall (hall + 8 capsules + the men, camera 0x105), the capsule release
// counters / dance, the random password card. Hall camera and lighting checked against the original (same camera pose 130.14, 5.16, 0; mean colours within 2/255; pixel aligned).
// The Boss mode STAFF ROLL AC / DC (select entries 10 / 11) run the same roll without typing and hand back to the select (StartStaffRoll).

#include "game/credits_roll.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/mstack.h"
#include "game/camera.h"
#include "game/event.h"
#include "game/world_internal.h"

namespace game {
void TypingKeyAudio(World::Impl&, bool mistake);
void TypingRollLine(World::Impl& w, std::string_view text, float screenX, float screenY, size_t progress, float scale, float rowGap, float yOffset);
namespace {

// Todus.exe tables (the port's exe image is Hod2.exe, so they are copied). Set B (21 lines, 0x4DD9B0 / 0x4DDA7C / 0x4DDA20, names 0x58E2D8) is the Arcade
// ending and the Boss mode STAFF ROLL AC; set A (27 lines, 0x4DDAD8 / 0x4DDBD8 / 0x4DDB64, names 0x58E3D8) is STAFF ROLL DC.
// frames per phase: 0 = intro, 1..count lines, count+1..count+4 scenes, count+5 the card; trigger: the line of a section that releases a capsule.
// The port's own additions to set B: two single-line sections ("Port" / "Config Mode") before the last one (Director), each with its own capsule and man.
constexpr int kCapsules = 10;
constexpr int kHeadingPort = 0x1001, kHeadingConfig = 0x1002;   // not original sprite ids: pictures from lang/flags (DrawHeading)
constexpr int kFramesB[31] = {330,240,240,600,240,600,240,600,240,240,240,600,600,240,240,240,600,240,240,240,240,600,600,720,270,270,480,300,600,240,2889};
constexpr int kTriggerB[26] = {-1,-1,-1,3,-1,2,-1,2,-1,-1,-1,4,1,-1,-1,-1,4,-1,-1,-1,4,1,1,1,-1,-1};
constexpr int kHeadingB[26] = {0xb49,0xb49,0xb49,0xb49,0xb45,0xb45,0xb3f,0xb3f,0xb4a,0xb4a,0xb4a,0xb4a,0xb52,0xb55,0xb55,0xb55,0xb55,0xb53,0xb53,0xb53,0xb53,kHeadingPort,kHeadingConfig,0xb40,-1,-1};
constexpr const char* kNamesB[23] = {
    "ARAI SHUN", "NAKAGAWA RIKIYA", "KAWAGOE TAKAYUKI", "SHIMAMURA MASATO", "TAGUCHI WATARU", "TANAKA TOMOHARU", "TAKANASHI MAKOTO",
    "UEDA TENSEI", "NAKAMURA TERUAKI", "TAKAHASHI NAOTO", "HIRONAKA YOSHINORI", "KAWAUCHI TETSUYA", "LUKE VALENTINE", "SHIBAMIYA OSAMU",
    "ARIMA SATOKO", "SASAKI YOKO", "SATO YOSHINAO", "OOTO KOJI", "THE HOUSE OF THE DEAD TEAM", "SHIMAZAKI JIN", "GITFIST", "TODI18N", "SHIINO MASAMITSU"};
constexpr int kFramesA[35] = {330,240,240,240,600,240,600,600,240,240,240,240,240,240,600,240,600,240,240,240,600,720,240,240,240,240,240,600,600,270,270,480,300,600,240};
constexpr int kTriggerA[30] = {-1,-1,-1,-1,4,-1,2,1,-1,-1,-1,-1,-1,-1,7,-1,2,-1,-1,-1,4,-1,-1,-1,-1,-1,6,1,-1,-1};
constexpr int kHeadingA[30] = {0xb49,0xb49,0xb49,0xb49,0xb49,0xb45,0xb45,0xb3f,0xb4a,0xb4a,0xb4a,0xb4a,0xb4a,0xb4a,0xb4a,0xb52,0xb52,0xb55,0xb55,0xb55,0xb55,0xb53,0xb53,0xb53,0xb53,0xb53,0xb53,0xb40,-1,-1};
constexpr const char* kNamesA[27] = {
    "ARAI SHUN", "NAKAGAWA RIKIYA", "KAWAGOE TAKAYUKI", "OZUTSUMI MASATO", "TAGUCHI WATARU", "INOUE YOUICHIROU", "TANAKA TOMOHARU", "UEDA TENSEI",
    "MATSUNUMA RYOU", "NAKAMURA KOUJI", "NAKAMURA TERUAKI", "IZAWA KUNIHIDE", "HORITA EIJI", "FUKUSHIMA JUN", "MURASAKI HIRODUMI", "SUGIYAMA KEIICHI",
    "LUKE VALENTINE", "SHIBAMIYA OSAMU", "ARIMA SATOKO", "SASAKI YOKO", "THE HOUSE OF THE DEAD TEAM", "SHIMAZAKI JIN", "SEKI KEN", "BENEDICT WILKINS",
    "ISHIHARA NOBUHIKO", "DOUJUN KATSUJI", "SHIINO MASAMITSU"};
struct Set { int count, frames, triggers, headings; const int* frame; const int* trigger; const int* heading; const char* const* names; int houseIndex; };
constexpr Set kSetB = {23, 31, 26, 26, kFramesB, kTriggerB, kHeadingB, kNamesB, 18};
constexpr Set kSetA = {27, 35, 30, 30, kFramesA, kTriggerA, kHeadingA, kNamesA, 20};
constexpr std::array<std::array<int, 7>, 3> kCard = {{
    {0xBF9, 0xBF9, 0xC00, 0xC02, 0xC13, 0xBF9, 0xC00},   // BBCDTBC
    {0xC02, 0xC0D, 0xBF8, 0xC09, 0xC11, 0xC07, 0xC0B},   // DOAKSIM
    {0xC11, 0xC13, 0xC09, 0xC1A, 0xC08, 0xC05, 0xC06},   // STKZJGH
}};

// 0x597F5C: the motions the released men dance through (0x41F010 wraps after 23), their lengths 0x502438[motion] (0x41FC20)
constexpr int kDance[23] = {0x101, 0x102, 0x103, 0x104, 0x105, 0x107, 0x108, 0x109, 0x10A, 0x10B, 0x10C, 0x10D,
                            0x10E, 0x10F, 0x110, 0x111, 0x112, 0x113, 0x115, 0x116, 0x117, 0x118, 0x119};
constexpr int kDanceLength[23] = {59, 59, 59, 119, 119, 119, 119, 119, 59, 59, 239, 239, 119, 59, 59, 479, 479, 479, 59, 59, 59, 59, 59};

// 0x41F010 indexes the list one entry further (24 entries, the last 0x102 again)
constexpr int kDance24[24] = {0x101, 0x102, 0x103, 0x104, 0x105, 0x107, 0x108, 0x109, 0x10A, 0x10B, 0x10C, 0x10D,
                              0x10E, 0x10F, 0x110, 0x111, 0x112, 0x113, 0x115, 0x116, 0x117, 0x118, 0x119, 0x102};
constexpr int kDanceLength24[24] = {59, 59, 59, 119, 119, 119, 119, 119, 59, 59, 239, 239, 119, 59, 59, 479, 479, 479, 59, 59, 59, 59, 59, 59};

// A line task (0x41F7D0 / 0x41F8F0, 0x13F8 bytes): position in the prompt's world units (screen x = 320 + focal * x / 40, yellow row y = 166 - 16 * y,
// the white copy 26 px below; measured on the original), kind 1 = "THE HOUSE OF THE DEAD TEAM" (sinks slower), kind 2 = the last line (+0x131F)
struct Line {
    std::string text;
    size_t progress = 0;
    int kind = 0, state = 0, counter = 0;
    float x = 24.9919f, y = -8.12236f, v = 0;   // 0x4DDC7C / 0x4DD468 (-400 / 130) * -40 / 640.2079
};

struct Roll : TaskData {
    const Set* set = &kSetB;
    bool typing = true;                   // false: the Boss mode staff roll, nobody types, no card
    int phase = 0, t = 0, frame = 0;      // frame: since the roll started (the camera curve runs for 120)
                    // 0x5F71F0 / task +0x34
    int typed = 0, inSection = 0;         // 0x5F71E4 / 0x5F7230
    int capsule = 0;                      // 0x5F71EC
    std::array<int, kCapsules> released{};        // 0x5F71FC
    std::array<std::unique_ptr<EnemyTask>, kCapsules> men;  // the capsule actors (persistent: their blends run over frames)
    int dance = 0, danceTick = 0;         // 0x5F7220 / 0x5F722C
    int card = 0;                         // 0x5F7234
    std::vector<Line> lines;               // up to 14 prompt slots (0xA39600); one line per phase lives for 500+ frames
    int selected = -1;                     // index in `lines` of the line being typed
    std::string pending;
    bool ended = false;
};

Roll* R(World::Impl& w) { return dynamic_cast<Roll*>(w.credits.get()); }
int Frames(const Roll& r, int phase) { return r.set->frame[std::clamp(phase, 0, r.set->frames - 1)]; }
int Trigger(const Roll& r, int phase) { return r.set->trigger[std::clamp(phase, 0, r.set->triggers - 1)]; }
int Heading(const Roll& r, int phase) { return r.set->heading[std::clamp(phase, 0, r.set->headings - 1)]; }
std::string LineText(const Roll& r, int index) { return index >= 0 && index < r.set->count ? r.set->names[index] : std::string(); }

// 0x41F7D0: a line task per phase 1..count (the line counter 0xA39E4C is phase - 1)
void NewLine(World::Impl& w, Roll& r) {
    Line l;
    l.text = LineText(r, r.phase - 1);
    if (l.text.empty() || r.lines.size() >= 14) return;
    const int index = r.phase - 1;
    l.kind = index == r.set->count - 1 ? 2 : index == r.set->houseIndex ? 1 : 0;   // 0x41F878 / 0x41F8B2
    r.lines.push_back(std::move(l));
}

// 0x41F8F0, one frame of a line that was not typed (T = typed lines so far). false: the line ended.
bool LineStep(const Roll& r, Line& l) {
    const float t = float(r.typed);
    if (l.kind == 2) {
        if (l.state == 0) {   // 0x41F9AD: slides in for 180 frames and stays at x = 0
            l.v = std::clamp(l.v - (t * 0.002f + 0.02f), -2.0f, 2.0f);
            l.x = std::max(0.0f, l.x + l.v);
            if (++l.counter > 180) { l.counter = 0; l.v = 0; l.state = 1; }
        } else {              // 0x41F91E: drifts off to the left (|v| <= 1) for 180 frames
            l.v = std::clamp(l.v - (t * 0.002f + 0.02f), -1.0f, 1.0f);
            l.x += l.v;
            if (++l.counter > 180) return false;
        }
        return true;
    }
    if (l.state == 0) {       // 0x41FAE0: 90 frames sliding in from the right to x = 0 (the velocity grows with the typed lines)
        l.v = std::clamp(l.v - (t * 0.002f + 0.02f), -2.0f, 2.0f);
        l.x = std::max(0.0f, l.x + l.v);
        if (++l.counter > 90) l.state = 1;
    } else {                  // 0x41FA75: sinks until y < -22 (kind 1 at 5/9 of the speed)
        const float step = t * 0.001f + 0.03f;
        l.y -= l.kind == 1 ? step * 0.5555556f : step;
        if (l.y < -22.0f) return false;
    }
    return true;
}

// one typed letter against the lines: the line being typed, else the oldest line whose first letter matches
// returns 1 for a letter that advanced a line, -1 for a wrong letter on the line being typed, 0 when no line took it
int TypeLetter(Roll& r, char c) {
    auto next = [](const Line& l) { return static_cast<unsigned char>(l.text[l.progress]); };
    const int up = std::toupper(static_cast<unsigned char>(c));
    if (r.selected < 0)
        for (size_t i = 0; i < r.lines.size(); ++i)
            if (r.lines[i].progress == 0 && std::toupper(next(r.lines[i])) == up) { r.selected = int(i); break; }
    if (r.selected < 0) return 0;
    Line& l = r.lines[size_t(r.selected)];
    if (std::toupper(next(l)) != up) return -1;
    ++l.progress;
    while (l.progress < l.text.size() && l.text[l.progress] == ' ') ++l.progress;
    return 1;
}

void TypeText(World::Impl& w, Roll& r) {
    for (char c : r.pending) {
        if (const int hit = TypeLetter(r, c)) TypingKeyAudio(w, hit < 0);   // the shared key feedback of the word prompts (0x49F030)
        if (r.selected < 0 || r.lines[size_t(r.selected)].progress < r.lines[size_t(r.selected)].text.size()) continue;
        r.lines.erase(r.lines.begin() + r.selected);   // 0x4370C0: the typed line is gone
        r.selected = -1;
        ++r.inSection;
        const int trigger = Trigger(r, r.phase);
        if (trigger != -1 && r.inSection == trigger) {
            w.TypingSound(0x2F16A9u);
            if (r.capsule < kCapsules) r.released[size_t(r.capsule)] = 1;
        }
        r.typed = std::min(255, r.typed + 1);
        w.TypingSound(0x116A9u);
    }
    r.pending.clear();
}

// a larger depth is farther away: the card's face tiles lie behind its texts
void Sprite(World::Impl& w, int id, float x, float y, float alpha = 1.0f, float depth = 0.1f) { w.TypingSprite(id, x, y, alpha, depth, 0xA); }


// One character of the typing name font (the sprites 0xF74 + (c - 32), the atlas cell of the character), centred at (x, y),
// `pixels` high, filled with the colour (r, g, b); the outline stays black. As NameGlyph in world_typing_report.cpp.
void Glyph(World::Impl& w, char c, float x, float y, float pixels, const float (&rgb)[3], float alpha) {
    if (c < 33 || c > 126) return;
    const int slot = c - 32;
    const float a = 8000.f / (8000.f - .5f), z = a - .5f * a / 3;
    const size_t before = w.hudSprites.size();
    w.TypingSprite(0xF74 + slot, x, y, alpha, .9f / (1 - z), 0x200Au, 0x00498578);
    if (w.hudSprites.size() == before) return;
    auto& d = w.hudSprites.back();
    d.sx = pixels / 512; d.sy = pixels / 256;
    d.atlas = true; d.tinted = true;
    d.tint[0] = rgb[0]; d.tint[1] = rgb[1]; d.tint[2] = rgb[2];
    d.uv[0] = float((slot % 16) * 32) / 512;
    d.uv[1] = float((slot / 16 + 1) * 32) / 256;
    d.uv[2] = d.uv[0] + 32.f / 512;
    d.uv[3] = d.uv[1] - 32.f / 256;
}
// the ten capsules share the hall stretch of the original eight (z 63 .. -63, spacing 18)
constexpr float kFirstZ = 63.0f, kSpacing = 126.0f / float(kCapsules - 1);
constexpr float kYellow[3] = {1, 1, 0}, kWhite[3] = {1, 1, 1};
constexpr float kPixels = 21, kAdvance = 11.5f;
void Text(World::Impl& w, const std::string& text, float x, float y, size_t whiteFrom, bool yellowRow) {
    for (size_t i = 0; i < text.size(); ++i)
        Glyph(w, text[i], x + kAdvance * (float(i) + .5f), y, kPixels, (yellowRow && i >= whiteFrom) ? kYellow : kWhite, 1.0f);
}

// 0x41F0FD (page 0, first 180 frames) and 0x41F1CA (page n+3, first 180 frames): the same block, forwards and backwards. 0x489480(320, y) moves the
// projection centre and the black plane (model 0x96F, matrix: translate (0, ty, -11), scale 100, drawn in view space) slides: y = A*180 + B*240,
// ty = (B * -0.11 + A * -0.06) * 100 with A = t / 180, B = 1 - A (page 0), or A = 1 - t / 180 (page n+3). The centre is never set again, so it keeps the last
// value of the block (t = 179) for the pages between; the plane stands at ty = -6 up to the page n+2 and is not drawn from the page n+3's frame 180 on.
struct Plane { float centreY; bool draw; float ty; };
Plane PlaneState(int phase, int count, int t) {
    const auto block = [](int frame, bool reverse, float& y, float& ty) {
        const float f = float(frame) * 0.0055555556900799274f;   // 0x4DC504 = 1/180
        const float a = reverse ? 1.0f - f : f, b = 1.0f - a;
        y = a * 180.0f + b * 240.0f;
        ty = float((double(b) * -0.11 + double(a) * -0.06) * 100.0);   // 0x4DDC70 / 0x4DDC68 / 0x4DDC60
    };
    float y = 0, ty = -6.0f;
    if (phase <= count + 2) {
        if (phase == 0 && t < 180) { block(t, false, y, ty); return {y, true, ty}; }
        block(179, false, y, ty);
        return {y, true, -6.0f};
    }
    if (phase == count + 3 && t < 180) { block(t, true, y, ty); return {y, true, ty}; }
    block(179, true, y, ty);
    return {y, false, 0};
}

// 0x41F483: the last page before the card, "END" on grey: the grey model 0x17e4 and sprite 0x2B5, fade in 30 / out 30 frames
void DrawEnd(World::Impl& w, Roll& r) {
    const int last = Frames(r, r.phase);
    const float f = r.t < 30 ? float(r.t) / 30.0f : r.t < last - 30 ? 1.0f : float(last - r.t) / 30.0f;
    // 0x41F5A4..: model 0x17E4 at (0, 0, -30), turned 0x8000, scaled 2, drawn with the fade as its alpha
    const int model = w.LoadTypingModel(w.typingReference.SourceModel(0x17E4));
    Mat4 m = Mat4::Identity();
    mx::Translate(m, 0.0f, 0.0f, -3.0f);
    mx::RotY(m, 0x8000);
    mx::Scale(m, 0.2f, 0.2f, 0.2f);
    if (auto* d = w.Draw(model, m, 8, f, false, -1, true)) d->noMips = true;
    w.TypingSprite(0x2B5, 238, 214, f, 0.1f, 5);
}

// The headings of the port's own sections are pictures rendered offline from Caslon Antique (tools/make_credits_headings.py, lang/flags/credits-*.png): 512 x 32
// like the original heading textures, with the same randomly sized and raised capitals, drawn at 1:1 centred on (320, 260) like the sprites.
void DrawHeading(World::Impl& w, int id, float alpha) {
    const char* name = id == kHeadingPort ? "credits-port" : "credits-config-mode";
    constexpr float kDrop = 3;   // the port's headings sit a little lower than the originals' sprites: more margin to the black plane's top edge (user, 2026-11-26)
    w.hud.icons.push_back({name, 320.0f - 256, 260.0f - 16 + kDrop, 512, 32, (uint32_t(std::lround(alpha * 255.0f)) << 24) | 0x00FFFFFFu});
}

void Draw(World::Impl& w, Roll& r) {
    const int n = r.set->count;
    if (r.phase == n + 4) { DrawEnd(w, r); return; }
    if (r.phase < n + 4) {  // the hall (Todus.exe 0x41EC40..0x41ED50 draws the scene, camera preset 0x105 of cp_end.bin)
        w.projCenter[0] = 320.65f;  // measured against the original (sub-pixel search over the whole hall: mean difference 11.7 -> 4.6 of 255)
        // 0x41F1CA: in the page n+3 the projection centre runs 180 -> 240 over 180 frames (0x489480(320, y)) and the black plane retreats
        const Plane plane = PlaneState(r.phase, n, r.t);
        w.projCenter[1] = plane.centreY + 0.65f;   // + the same sub-pixel offset as the x centre (320 -> 320.65, measured against the original)
        static CameraBank bank;
        if (!bank.Has(0x4105)) {
            EventMemory unused;
            std::string error;
            w.typingReference.ApplyStage(0, unused, bank, &error);
        }
        float pos[3], target[3];
        int roll = 0;
        // 0x41F3F7: from the page n+3 on camera preset 0x10A runs from frame 0x79 to 0x217 (0xA12DB0), then holds
        const bool pan = r.phase >= n + 3;
        if (bank.Evaluate(pan ? 0x410A : 0x4105, pan ? float(std::min(0x79 + (r.phase == n + 3 ? r.t : 1000), 0x217)) : float(std::min(r.frame, 120)), pos, target, &roll, false)) {
            if (getenv("HOTD2_ROLL_CAMDBG") && pan) fprintf(stderr, "cam t=%d pos %.3f %.3f %.3f target %.3f %.3f %.3f\n", r.t, pos[0], pos[1], pos[2], target[0], target[1], target[2]);
            w.cam = {};
            std::copy(pos, pos + 3, w.cam.pos);
            LookAngles(pos, target, &w.cam.pitch, &w.cam.yaw);
            w.cam.view = ViewMatrix(pos, w.cam.pitch, w.cam.yaw, 0);
            w.cam.inverse = mx::Inverse(w.cam.view);
            w.view0 = w.cam.view; w.inverse0 = w.cam.inverse;
            std::copy(pos, pos + 3, w.camState.pos);
            w.camState.pitch = w.cam.pitch; w.camState.yaw = w.cam.yaw; w.camState.roll = 0;
        }
        const int hall = w.LoadTypingModel(w.typingReference.SourceModel(0x1b9a));
        if (auto* d = w.Draw(hall, Mat4::Identity())) d->noMips = true;  // the original's D3D textures have no mip levels
        for (int i = 0; i < kCapsules; ++i) {
            // 0x41FDA0: the glass is model 0x12A0 until the capsule is released, then one model per frame (0x1C29..0x1CA0, the shattering) that stays on the last
            int& flag = r.released[size_t(i)];
            const int capsule = w.LoadTypingModel(w.typingReference.SourceModel(flag ? 0x1C28 + flag : 0x12A0));
            if (flag && flag < 0x78) ++flag;
            Mat4 m = Mat4::Identity();
            mx::Translate(m, -40.0f, 0, kFirstZ - kSpacing * float(i));
            mx::RotY(m, 0x4000);
            if (auto* d = w.Draw(capsule, m)) d->noMips = true;
            {  // the man (actor kind 7; the port's enemy skeleton machinery as the Drill scenes use it)
                World::Impl::NativeModelDrawScope modelScope(w, -1);
                const bool residency = w.residency;
                w.residency = false;  // draw-only actors do not enter the resource queue (as the Drill scenes)
                auto& man = r.men[size_t(i)];
                const int idle = w.typingReference.MappedMotion(0x160);
                if (!man) {
                    man = std::make_unique<EnemyTask>();
                    man->flags34 = 0x8000000u | 0x40000u;
                    man->anim.kind = 7;
                    man->variant = 0;
                    man->anim.motion[0] = idle;
                    w.EnemyInitPose(*man);
                    if (man->actorSlot >= 0) w.actorSlots[man->actorSlot] = nullptr;
                    man->actorSlot = -1;
                    man->nodeFn = [](World::Impl& wo, EnemyTask& e, int node, const Mat4& matrix) { if (auto* d = wo.Draw(e.anim.nodes[node].model, matrix, 8, -1, false, node, true)) d->noMips = true; };
                    man->pos[0] = -42.0f; man->pos[1] = 0; man->pos[2] = kFirstZ - kSpacing * float(i);
                    man->rot[1] = 0x4000;
                    man->anim.counter[0] = 0;
                }
                EnemyTask& actor = *man;
                if (flag) {  // 0x41EF80, only for released men: the idle motion 0x160 plays out (119 ticks), a blend runs, else follow the global dance
                    int& counter = actor.anim.counter[0];
                    if (actor.anim.motion[0] == idle && counter < 119) ++counter;
                    else if (actor.anim.flags[0] & 1) ++counter;
                    else if (actor.anim.motion[0] != w.typingReference.MappedMotion(kDance[r.dance])) {
                        // 0x41F010: the dance five ticks ahead, blended in over 5 frames (0x475930)
                        int next = r.dance, tick = r.danceTick + 5;
                        const int length = kDanceLength24[next];
                        if (tick > length) {
                            next = next + 1 >= 24 ? 0 : next + 1;
                            tick -= length;
                        }
                        w.AnimBlendTo(actor, w.typingReference.MappedMotion(kDance24[next]), tick, 5);
                    } else {
                        counter = r.danceTick;
                    }
                }
                const size_t first = w.draws.size();
                w.AnimDraw(actor);
                for (size_t k = first; k < w.draws.size(); ++k) w.LoadTypingModel(w.draws[k].model);
                w.residency = residency;
            }
        }
    }
    {  // the black plane 0x96F (see PlaneState): hides the lower part of the hall
        const Plane plane = PlaneState(r.phase, n, r.t);
        if (plane.draw) {
            const int model = w.LoadTypingModel(w.typingReference.SourceModel(0x96F));
            Mat4 m = Mat4::Identity();
            mx::Translate(m, 0.0f, plane.ty, -11.0f);
            mx::Scale(m, 100.0f, 100.0f, 100.0f);
            if (auto* d = w.Draw(model, m, 8, -1, false, -1, true)) d->noMips = true;
        }
    }
    constexpr float kScale = 1.15f, kYoff = -0.5f;   // measured against the original: word-letter scale, 8 px lower
    for (const Line& l : r.lines)   // the game's word letters: yellow reference line, white copy 26 px below that loses the typed letters
        TypingRollLine(w, l.text, 320.0f + w.focal * l.x / 40.0f, 166.0f - w.focal * l.y / 40.0f, l.progress, kScale, 26.0f, kYoff);
    const int last = Frames(r, r.phase);
    const int remain = last - r.t;
    if (r.phase >= 1 && r.phase <= r.set->count) {  // heading: fades out in the last 120 frames of a section's last phase
        const int id = Heading(r, r.phase);
        const float alpha = id != Heading(r, r.phase + 1) && remain < 120 ? float(remain) / 120.0f : 1.0f;
        if (id == kHeadingPort || id == kHeadingConfig) DrawHeading(w, id, alpha);
        else Sprite(w, id, 320, 260, alpha);
    } else if (r.phase == r.set->count + 1 || r.phase == r.set->count + 2) {  // 0x41F6C1: the two logo pages, fade in 60 / hold 150 / fade out 60 frames
        const int d = std::abs(r.t - 135);
        const float a = d >= 75 ? 1.0f - float(d - 75) / 60.0f : 1.0f;
        if (r.phase == r.set->count + 1) Sprite(w, 0xB44, 320, 290, a);
        else { Sprite(w, 0xB46, 320, 275, a); Sprite(w, 0xB42, 320, 348, a); Sprite(w, 0xB4E, 320, 434, a); }
    } else if (r.phase == r.set->count + 5) {  // 0x41FC70: the password card
        const float a = std::min({1.0f, float(r.t) / 30.0f, float(remain) / 30.0f});
        for (int i = 0; i < 5; ++i) Sprite(w, 0xBFA + i, 64.0f + 128.0f * float(i), 240, a, 0.3f);
        Sprite(w, 0xC01, 320, 95, a);
        Sprite(w, 0xC19, 320, 137, a);
        for (int i = 0; i < 7; ++i) Sprite(w, kCard[size_t(r.card)][size_t(i)], 208.0f + 32.0f * float(i), 240, a);
        Sprite(w, 0xC12, 320, 425, a);
    }
}

}  // namespace

void StartCreditsRoll(World::Impl& w) {
    auto r = std::make_shared<Roll>();
    r->card = w.Rand(0x0041ED9D) % 3;   // 0x41ED9D: rand() % 3 picks the password
    w.credits = r;
    if (const char* ph = getenv("HOTD2_ROLL_PHASE")) { r->phase = atoi(ph); r->typed = r->set->count; }   // test shortcut: start at that phase as if every line was typed
    w.SoundStopAll();   // port: only the roll's own sounds are heard (a stage's looping ambience, e.g. the chapter 1 rain, would otherwise run on when the roll is jumped into)
    w.TypingSound(0x80000000u); w.TypingSound(0x10000000u);   // 0x41EB65..75: the roll's music
    w.hud.menuText.clear(); w.hud.menuPanels.clear();
    w.draws.clear(); w.hudSprites.clear();
}

// Boss select entries 10 / 11 (0x409707: game mode 7, game type 4): the same roll without typing, then back to the select
void StartStaffRoll(World::Impl& w, int entry) {
    auto r = std::make_shared<Roll>();
    r->set = entry == 11 ? &kSetA : &kSetB;  // 0x41ED60: list A unless game type 4 with boss entry 0xA
    r->typing = false;
    r->card = 0;
    w.credits = r;
    w.TypingSound(0x80000000u); w.TypingSound(0x10000000u);   // the same setup 0x41EA80: the roll's music
    w.ts.Reset();
    w.hud.menuText.clear(); w.hud.menuPanels.clear();
    w.draws.clear(); w.hudSprites.clear();
    w.subState = 0xD;
}

bool StaffRollFrame(World::Impl& w) {
    if (!CreditsRollFrame(w)) return false;
    w.credits.reset();
    w.projCenter[0] = 320.0f;
    w.projCenter[1] = 240.0f;
    w.SoundStopAll();
    w.nextEventMode = 0;      // 0x41EBA0: event mode 0, scene 0x10, game mode 1: the boss select again
    w.runner->scene = 0x10;
    w.subState = 1;
    return true;
}

bool CreditsRollActive(World::Impl& w) { return R(w) && !R(w)->ended; }

bool QueueCreditsRollText(World::Impl& w, std::string_view text) {
    Roll* r = R(w);
    if (!r || r->ended) return false;
    if (!r->typing) return true;  // the Boss mode roll is not typed
    if (r->pending.size() < 64) r->pending.append(text.substr(0, 64 - r->pending.size()));
    return true;
}

bool CreditsRollFrame(World::Impl& w) {
    Roll* r = R(w);
    if (!r) return true;
    w.hud.menuText.clear(); w.hud.menuPanels.clear();
    w.draws.clear(); w.hudSprites.clear();
    if (r->ended) return true;
    ++r->frame;
    // 0x41F050
    if (++r->t == Frames(*r, r->phase)) {
        r->t = 0;
        ++r->phase;
        if (r->phase < r->set->count + 1) NewLine(w, *r);
        if (r->phase == r->set->count + 5 && (r->typed < r->set->count || !r->typing)) ++r->phase;  // the card only for a roll typed to the end (0x41F0A2; never in game type 4)
        if (r->phase == r->set->count + 5) w.TypingSound(0x80000001u);   // 0x41F648: Snd_Command stop all sound effects at the card
        if (r->phase == r->set->count + 6) {
            r->ended = true;
            return true;
        }
    }
    if (r->phase < r->set->count + 5 && ++r->danceTick > kDanceLength[r->dance]) {  // 0x41FC20
        r->danceTick = 0;
        r->dance = r->dance + 1 >= 23 ? 0 : r->dance + 1;
    }
    TypeText(w, *r);
    for (size_t i = 0; i < r->lines.size();) {
        if (LineStep(*r, r->lines[i])) { ++i; continue; }
        if (r->selected == int(i)) r->selected = -1;
        else if (r->selected > int(i)) --r->selected;
        r->lines.erase(r->lines.begin() + long(i));
    }
    // the section ends (heading fades out): 0x41F38E clears the section counter and moves to the next capsule
    if (r->phase >= 1 && r->phase <= r->set->count && Heading(*r, r->phase) != Heading(*r, r->phase + 1) &&
        Frames(*r, r->phase) - r->t == 1) {
        r->inSection = 0;
        ++r->capsule;
    }
    Draw(w, *r);
    return false;
}

}  // namespace game
