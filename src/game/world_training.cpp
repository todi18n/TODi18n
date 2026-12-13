// TOD Training Mode (Arcade -> Mode Select -> Training Mode): the 210 second HUD task of traevtbl.bin (stage mode 6).
// Original code: Tod_e 0x420740 (op 0x69: creates the task, models 0x1B7 / 0x1BF), task function 0x4A3470 (banner / time-up state machine),
// 0x4A3360 (the "-5SEC" penalty), 0x4A30D0 (the countdown digits), the hit flag 0xA37284 (set by Player_TakeHit 0x483BA0),
// the end 0x482C70 (0xA36FDC / 0xA36988 -> sub-state 5). Details and proof addresses: docs/tod-parity/phase3/training-mode.md.
#include <cstdio>
#include <cstdlib>

#include "game/world_internal.h"

namespace game {
namespace {

constexpr float kFadeStep = 0.05f;  // Tod_e 0x4DA4E0

struct TrainingTask : WTask {};

// banner sprite per lesson id: s16 table at Tod_e 0x589164 (id 0 = none)
constexpr int kBannerSprite[0x11] = {0, 0xE4E, 0xE5B, 0xE5A, 0xE61, 0xE5D, 0xE63, 0xE64, 0xE58, 0xE5E, 0xE5F, 0xE62, 0xE59, 0, 0xE65, 0xE60, 0xE5C};

void TrainingFrame(Task&) {
    auto& w = *CurrentWorld();
    auto& t = w.training;
    auto& id = w.tutorial.id;
    static const bool log = getenv("TOD_TRAIN_LOG") != nullptr;
    if (log && (w.frame % 300 == 0 || t.timeup)) fprintf(stderr, "training f=%d timer=%d id=%d state=%d hold=%d timeup=%d\n", int(w.frame), t.timer, id, t.state, t.hold, t.timeup);
    // 0x4A3470: both lives counters are forced to 4 every frame (the player never loses the game, only time)
    for (int p = 0; p < 2; ++p)
        if (w.player[p].state != 9) w.player[p].lives = 4;
    if (!t.running || t.unload) {  // 0x4A34B2: the task ends (models 0x1B7 / 0x1BF unload, id 0)
        id = 0;
        t.active = false;
        w.ts.KillCurrent();
    }
    if (t.timer == 360 || t.timer == 300 || t.timer == 240 || t.timer == 180 || t.timer == 120) w.Sound(0xB00A9);  // the last seconds tick
    if (t.timer == 2 && !t.timeup) {  // time is up: id 1 = "TIME UP!!" banner for 0xB4 frames
        id = 1;
        w.tutorial.flagA = 0;  // 0xA34E4C: the counter stops
        t.timeup = 1;
        t.state = 0;
        t.hold = 0xB4;
    }
    if (!t.timeup && id != t.lastId) {  // 0x4A3572: a new banner id restarts the state machine
        t.lastId = id;
        t.state = 0;
        t.alpha = 0.f;
        t.hold = 0x5A;
        if (id == 3) t.hold = 0xB4;
        if (id == 2) {
            w.TypingSound(0x20000144u);
            w.tutorial.flagA = 0;
            t.hold = 0xB4;
        }
        if (id == 0xF) t.hold = 0x3C;
        if (id == 0x10) { t.hold = 0x3C; t.alpha = 1.f; t.state = 1; }
    }
    auto drawBanner = [&] {
        if (id <= 0 || id > 0x10) return;
        if (kBannerSprite[id]) w.TypingSprite(kBannerSprite[id], 320, 200, t.alpha, .1f, 0xA, 0x4A3470);
        if (id == 1 || id == 2) w.TypingSprite(0xBD4, 320, 300, t.alpha, .1f, 0xA, 0x4A3470);
        if (id == 3) w.TypingSprite(0xE65, 320, 300, t.alpha, .1f, 0xA, 0x4A3470);
    };
    auto hud = [&] {
        // 0x4A3360: "-5SEC": a hit shows it for 90 frames, then five seconds leave the counter, one per three frames
        if (t.timer != 0) {
            if (t.penState == 0) {
                if (t.hit) { t.hit = false; t.penAlpha = 1.f; t.penTimer = 0x5A; ++t.penState; }
            } else if (t.penState == 1) {
                if (--t.penTimer == 0) { t.penTimer = 0; t.penSteps = 5; t.penState = 2; }
            } else if (t.penState == 2) {
                t.penAlpha = t.penAlpha < 0.f ? 0.f : t.penAlpha - kFadeStep;
                if (++t.penTimer == 3) {
                    t.penTimer = 0;
                    if (t.penSteps == 0) { t.penAlpha = 0.f; t.penState = 0; }
                    else {
                        if (t.timer < 0x3C) { t.timer = 5; t.penState = 0; }
                        else t.timer -= 0x3C;
                        --t.penSteps;
                    }
                }
            }
            if (t.penAlpha >= 0.f && !t.timeup) w.TypingSprite(0xB7D, 320, 100, t.penAlpha, .1f, 0xA, 0x4A3360);
        }
        // 0x4A30D0: HUD fade (0xA34D60 = shown), the countdown, its three digits
        if (!w.tutorial.toggle) {
            if (t.hudAlpha >= 0.f) t.hudAlpha -= kFadeStep;
            if (t.hudAlpha <= 0.f) t.hudAlpha = 0.f;
        } else {
            if (t.hudAlpha < 1.f) t.hudAlpha += kFadeStep;
            if (t.hudAlpha >= 1.f) t.hudAlpha = 1.f;
        }
        if (t.timeup) t.timer = t.hold == 0 ? 1 : 2;
        if (w.tutorial.flagA && t.timer != 0 && id != 2) --t.timer;
        const int s = t.timer / 60, h = s / 100, tens = (s / 10) % 10;
        if (h) w.TypingSprite(0xB9E + h, 280, 45, t.hudAlpha, .1f, 0xA, 0x4A30D0);
        if (tens || h) w.TypingSprite(0xB9E + tens, 320, 45, t.hudAlpha, .1f, 0xA, 0x4A30D0);
        w.TypingSprite(0xB9E + s % 10, 360, 45, t.hudAlpha, .1f, 0xA, 0x4A30D0);
    };
    if (id != 0) {
        switch (t.state) {
        case 0:  // fade in
            t.alpha += kFadeStep;
            if (!(t.alpha < 1.f)) { t.alpha = 1.f; t.state = 1; }
            break;
        case 1:  // hold; Enter skips every banner except time-up / id 2
            --t.hold;
            if ((w.pressed & 0x80008) && id != 1 && id != 2) t.hold = 0;
            if (t.hold == 0) {
                t.alpha = 1.f;
                t.state = 2;
                if (id == 2) w.tutorial.toggle = 0;
                else if (id == 0xF) { id = 0; hud(); return; }  // "GO!!" ends without a fade-out
            }
            break;
        case 2:  // fade out
            t.alpha -= kFadeStep;
            if (t.alpha <= 0.f) {
                t.alpha = 0.f;
                if (!t.timeup) { id = 0; hud(); return; }
                t.state = 3;
            }
            break;
        case 3:  // time up: the voice stream clears (0x4B1370 counts 60 frames), the HUD fades, 30 frames more
            if (++t.waitFrames > 0x3C) {
                w.tutorial.toggle = 0;
                t.hold = 0x1E;
                t.state = 4;
            }
            break;
        case 4:
            if (--t.hold == 0) {
                id = 0;
                t.finished = true;
                hud();
                if (w.gameMode == 6 && w.subState == 2) w.subState = 5;  // 0x482C70: 0xA37288 = 5 (the stage end)
                t.running = false;
                return;
            }
            break;
        default: break;
        }
        drawBanner();
    }
    hud();
}

}  // namespace

// op 0x69 (Tod_e 0x420740) in traevtbl: sub-command 1 creates the task, 0 ends it, 2 starts the counter, 3 toggles the HUD
void World::Impl::TrainingCommand(int id, int sub) {
    auto& t = training;
    if (sub < 0) { tutorial.id = id; return; }
    switch (sub) {
    case 1:
        t = {};
        t.active = t.running = true;
        tutorial.id = 0;
        tutorial.flagA = 0;
        tutorial.toggle = 0;
        NewTask<TrainingTask>(TrainingFrame, 0x4A3470);
        break;
    case 0: t.unload = true; break;
    case 2: tutorial.flagA = 1; break;
    case 3: tutorial.toggle ^= 1; break;
    default: break;
    }
}

}  // namespace game
