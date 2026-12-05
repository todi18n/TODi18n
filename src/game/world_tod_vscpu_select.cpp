// VS CPU mode, front end: the ATTENTION paper and the opponent select (original task 0x6f: S1 0x4A5920 paper, S3 0x4A5A50 select).
// Spec docs/tod-parity/vscpu/SELECT-SCREEN.md; progress (stars, unlock count) vscpu::Progress, world_tod_password.cpp.
#include "game/world_internal.h"
#include "game/world_nightshift.h"
#include "game/world_typing_drill_visuals.h"
#include "game/sound_table.h"
#include "game/typing_vscpu_progress.h"

#include <algorithm>
#include <cmath>

namespace game {
namespace {
// the select music is the TOD track 0x12 (0x4A58ED); the front end runs without the typing reference, so the flag routes it to the typing sound table
constexpr uint32_t kMusic = 0x10000012u | kTypingSoundFlag;
constexpr int kPaperEnd = 0x258, kPaperFadeOut = 0x249, kCardAt = 0x348, kAgentEnd = 0x384;
constexpr int kPortrait[5] = {0xF0E, 0xF0B, 0xF0C, 0xF0D, 0xF0F};   // table 0x58CF00
constexpr int kName[5] = {0xF1F, 0xF1E, 0xF20, 0xF21, 0xF22};       // table 0x58CF14
constexpr int kSoundMove = 0x3E16A9, kSoundConfirm = 0x121A9, kSoundBack = 0x500A9;

void Paper(World::Impl& w, int n) {
    float alpha = 1.0f;
    if (n < 15) alpha = float(n) / 15.0f;
    else if (n > kPaperFadeOut) alpha = std::max(0.0f, float(597 - n) / 15.0f);
    for (int i = 0; i < 5; ++i) w.TodSprite(0xEFD + i, float(128 * i), 240, 200.0f, 9, alpha);
}

void Draw(World::Impl& w, const vscpu::Progress& progress, int unlocked) {
    auto& s = w.front.vsSel;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 5; ++c) w.TodSprite(0xE83 + r * 5 + c, float(128 * c), float(128 * r), 200.0f, 0);
    w.TodSprite(0xF29, 320, 54, 1.0f, 0xA);   // "VS CPU MODE"
    const int tick = w.frame % 60;
    // the pulsing selector frame and the blinking arrows (as in the Drill select, 0x49E360)
    const float pulse = 1.f + .05f * std::sin(float(tick) * 6.2831853071795864769f / 60.f);
    w.TodSprite(0xEA8, 322, 194, 32.1f, 0x200A);
    if (!w.hudSprites.empty()) {
        auto& d = w.hudSprites.back();
        d.sx = d.sy = pulse; d.tinted = true; d.tint[0] = d.tint[1] = 1.f; d.tint[2] = .2f;
    }
    if (tick < 45) {
        const float alpha = tick < 8 ? 1.f : float(45 - tick) / 45.f;
        w.TodSprite(0xEBA, 100, 136, 2, 0, alpha);
        w.TodSprite(0xEBA, 542, 136, 2, 0x17, alpha);
    }
    const bool unlockedCursor = s.cursor < unlocked;
    if (s.off == 0)   // the chapter stars: a column at x 236, one per cleared chapter
        for (int k = 0; k < 5; ++k)
            if (progress.cleared(s.cursor, k + 1)) w.TodSprite(0xF24 + k, 236, float(146 + 25 * k), 0.98f, 0xA);
    if (s.counter < kCardAt) {   // the hint, then the paper card replaces it
        if (unlocked <= 4) { w.TodSprite(0xF09, 206, 404, 0.98f, 9); w.TodSprite(0xEBF, 144, 432, 1.0f, 9); }
        else { w.TodSprite(0xF0A, 220, 381, 30.98f, 9); w.TodSprite(0xEBE, 144, 365, 31.0f, 9); }
    } else {
        w.TodSprite(0xF10, 66, 308, 31.0f, 5);
        w.TodSprite(unlockedCursor ? 0xF19 + s.cursor : 0xF18, 109, 320, 30.0f, 5);
        w.TodSprite(unlockedCursor ? 0xF04 + s.cursor : 0xF03, 113, 363, 30.0f, 5);
        w.TodSprite(0xF23, 389, 307, 30.0f, 5);
        w.TodSprite(unlockedCursor ? 0xF12 + s.cursor : 0xF11, 522, 307, 30.0f, 5);
    }
    // the film strip: five cells showing the opponents cursor-2 .. cursor+2
    const int start = s.cursor <= 1 ? s.cursor + 3 : s.cursor - 2;
    const int previous = s.off > 0 ? 0 : 2;   // the cell of the previous cursor while the strip runs
    for (int edi = -1; edi <= 3; ++edi) {
        const int o = (start + edi + 1) % 5;
        const float x = float(210 * (edi - 1)) + s.off + 216.0f;
        float alpha = 0.2f;
        if (s.off == 0) { if (edi == 1) alpha = 1.0f; }
        else if (edi == 1) alpha = s.fade;
        else if (edi == previous + 0) alpha = 1.2f - s.fade;
        w.TodSprite(0xEA9, x, 90, 150.0f, 0);
        if (o < unlocked) w.TodSprite(kPortrait[o], x - 24, 131, 100.0f, 0, alpha);
        else w.TodSprite(0xF02, x - 21, 131, 100.0f, 0, alpha);   // "CAN'T PLAY"
    }
    if (unlockedCursor) w.TodSprite(kName[s.cursor], 260, 84, 65.0f, 0);
}
}  // namespace

void TodVsCpuSelectOpen(World::Impl& w) {
    auto& s = w.front.vsSel;
    s.counter = s.visited ? kPaperEnd : 0;   // the paper only on the first visit of a session (0x4A5710)
    s.agentStart = s.counter;
    s.prev = s.cursor;
    s.off = 0;
    s.fade = 1.0f;
    w.front.todScreen = TodScreen::kVsCpuSelect;
    w.front.todSel = 0;
    w.front.todScreenAge = 0;
    w.Sound(kSoundConfirm);
    if (s.visited) w.Sound(kMusic);
}

bool TodVsCpuSelectFrame(World::Impl& w, uint32_t buttons) {
    auto& s = w.front.vsSel;
    const bool confirm = buttons & 0xC, cancel = buttons & 2;
    if (!s.visited && s.counter <= kPaperEnd) {   // ATTENTION paper: 601 frames, silent, Enter skips to the fade-out
        if (s.counter < kPaperFadeOut && confirm) s.counter = kPaperFadeOut;
        Paper(w, s.counter);
        if (++s.counter > kPaperEnd) {
            s.visited = true;
            s.agentStart = s.counter;   // the instructor is only drawn by the select (0x4A5A50), so his motion starts here
            w.Sound(kMusic);   // the select music starts after the paper
        }
        return true;
    }
    const vscpu::Progress progress = TodVsCpuProgress(w);
    const int unlocked = progress.unlocked();
    ++s.counter;
    if (s.prev != s.cursor) {   // 0x4A64A0: a move starts the strip 210 px off, 10 frames of 21 px
        const int d = s.cursor - s.prev;
        s.off = (std::abs(d) == 1 ? d > 0 : d < 0) ? 210.0f : -210.0f;
        s.fade = 0.2f;
        s.prev = s.cursor;
        s.agentStart = s.counter;   // 0x4A5D26 / 0x4A5CB9: a move restarts the instructor (0x4758C0)
    }
    bool idle = true;
    if (s.off != 0) {
        s.off += s.off < 0 ? 21.0f : -21.0f;
        s.fade += 0.08f;
        idle = s.off == 0;
        if (idle) s.fade = 1.0f;
    }
    Draw(w, progress, unlocked);
    if (s.counter < kAgentEnd) {   // 0x4A5B0D: the instructor next to the hint, drawn while the counter is below 0x384
        // 0x4A5F82: from 0x348 on he sinks, y = -22 - (counter - 0x348) / 2 (signed halving), out of the view by 0x384
        const float sink = s.counter > kCardAt ? -float((s.counter - kCardAt) / 2) : 0.f;
        const bool locked = s.cursor >= unlocked;   // 0x349 -> 0x34A (native 0x320 -> 0x321) instead of 0x343 -> 0x345 (0x31A -> 0x31C)
        TodSelectAgent(w, s.counter - s.agentStart, locked ? 0x320 : 0x31A, locked ? 0x321 : 0x31C, sink);
    }
    if (!idle) return true;
    if (buttons & 0x40) { s.cursor = (s.cursor + 4) % 5; w.Sound(kSoundMove); }
    else if (buttons & 0x80) { s.cursor = (s.cursor + 1) % 5; w.Sound(kSoundMove); }
    else if (confirm && s.cursor < unlocked) {
        w.Sound(0x80000000);   // 0x4A5BBD: the music stops, then the confirm sound
        w.Sound(kSoundConfirm);
        w.cfg.vsCpuOpponent = s.cursor;
        TodVsCpuStart(w);
    } else if (cancel) {
        w.front.todScreen = TodScreen::kNone;
        w.Sound(0x80000000);   // the select music stops: the original re-enters the menu mode (0x4A5CAF -> 0x49E950, mode 4), whose switch stops all sound
        w.Sound(0x100A0);   // 0x4A5C98: all effects off, then the back sound (0x500A9)
        w.Sound(kSoundBack);
    }
    return true;
}

}  // namespace game
