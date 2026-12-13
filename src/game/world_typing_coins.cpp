// game::World - the Original mode's coin screen after a chapter (Todus.exe 0x004A09C0..0x004A1790, English PC).
// After the chapter result book the original shows the five achievements of the chapter with the coins earned, the instructor
// and a speech box ("You have N coin(s)!"); every fifth coin overall adds one unlock scroll ("You can now select Life x 5!").
// Layout and animation read from the code (sprite draw 0x004940B0 / 0x00494020, digits 0x00494140), see
// docs/tod-parity/original-mode/COIN-SCREEN.md. Only the Original entry of the TOD front shows it (OriginalInventory()).
#include "game/world_internal.h"
#include "game/sound_table.h"
#include "game/world_typing_drill_visuals.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace game {
namespace {
constexpr uint32_t kSource = 0x004A09C0;

// Todus tables 0x005E8CB8 (points), 0x005E8CC4 (accuracy %), 0x005E8CCC (Rank A count), 0x005E8CD4 (scroll sprite per tier).
constexpr int kPoints[6] = {3000, 4000, 3500, 3500, 4000, 4000};
constexpr int kAccuracy[6] = {80, 85, 90, 90, 93, 95};
constexpr int kRankA[6] = {20, 30, 30, 30, 30, 30};
constexpr int kScroll[6] = {0xE1C, 0xE1B, 0xE18, 0xE17, 0xE19, 0xE1A};

void Sprite(World::Impl& w, int id, float x, float y, float depth, uint32_t flags, float sx = 1.f, float sy = 1.f) {
    const size_t before = w.hudSprites.size();
    w.TodSprite(id, x, y, depth, flags);
    if (w.hudSprites.size() != before) { w.hudSprites.back().sx = sx; w.hudSprites.back().sy = sy; }
}

// 0x00494140: zero-padded number from sprite `base`, `spacing` pixels apart, left to right.
void Digits(World::Impl& w, int value, int count, int base, float x, float y, float depth) {
    for (int i = 0; i < count; ++i) {
        int divisor = 1;
        for (int k = i + 1; k < count; ++k) divisor *= 10;
        Sprite(w, base + (value / divisor) % 10, x + 13.f * float(i), y, depth, 5);
    }
}

// 0x004A1350: the speech box. mode 0 = "Here's a present for you!", 3 = "You have _ coin(s)!" (the digit is drawn into the blank).
void Bubble(World::Impl& w, int mode, int gained) {
    Sprite(w, 0xDFA + mode, 210, mode == 2 ? 373.f : 359.f, 30.98f, 9);
    Sprite(w, 0xEBE, 144, 365, 31.f, 9);
    if (mode == 3) Sprite(w, 0xDFE + gained % 10, 314, 353, 30.f, 5);
}

void Background(World::Impl& w) {
    // 0x004A10A0: the brick wall, 5 x 4 tiles of 128 px (sprites 0xE83..0xE96), depth 200.
    for (int i = 0; i < 20; ++i) Sprite(w, 0xE83 + i, float(i % 5) * 128.f, float(i / 5) * 128.f, 200.f, 0);
}

void Agent(World::Impl& w, int age) {
    const size_t before = w.draws.size();
    const bool residency = w.residency;  // the select screens draw with residency off (every model resident); the stage keeps it on
    const bool shown = w.stageResults.shown;  // World::Impl::Draw draws nothing while the result page is up
    w.residency = false;
    w.stageResults.shown = false;
    TodSelectAgent(w, age);
    w.stageResults.shown = shown;
    w.residency = residency;
    for (size_t i = before; i < w.draws.size(); ++i) {  // the stage's light is dark; light him like the chapter select's backdrop
        auto& light = w.draws[i].light;
        light.table = false;
        light.pitch = 9410; light.yaw = 39558; light.intensity = 1.f;
        for (float& color : light.color) color = .85f;
    }
}
}  // namespace

bool StartTypingCoinScreen(World::Impl& w) {
    auto& s = w.typingCoinScreen;
    if (s.done || !w.cfg.portTyping || !w.typingReferenceActive || !w.typingReference.Available() || w.cfg.gameType != 0 ||
        !w.OriginalInventory() || !w.TodFront() || w.cfg.eventMode < 0 || w.cfg.eventMode > 5) return false;
    const auto& controller = w.TypingController(0);
    if (!controller.inventory() || !controller.originalMode()) return false;
    const int chapter = w.cfg.eventMode;
    const auto& progress = controller.originalProgress();
    s = {};
    s.active = true;
    s.chapter = chapter;
    s.earned = progress.chapterCoins[size_t(chapter)] & 31u;
    s.fresh = controller.original().newlyEarnedCoins() & 31u;
    s.total = int(progress.coins());
    s.gained = std::popcount(unsigned(s.fresh));
    // Tod_e 0x0049F800: the count of coins newly earned this run (0x0049FD40) goes to 0x0083412C, and with 0 the screen is never
    // opened (0x0049FD10 jumps straight to the next state): no "You have 0 coin(s)!" page when a chapter earned nothing new.
    if (s.gained == 0) { s = {}; return false; }
    // 0x004A0A01: one scroll, for the highest tier the chapter's new coins reach (total / 5, at most 6).
    const int before = s.total - s.gained;
    s.tier = s.total / 5 > before / 5 ? std::min(s.total / 5, 6) : 0;
    s.savedFlags = w.flags5900;  // (the life marks stay: the original draws them in front of the instructor)
    w.typingResultsActive = true;
    w.typing.syncTargets({});
    w.typing2.syncTargets({});
    w.typingCharacters.clear();
    w.typingCharacters2.clear();
    w.typingQuestion.clear(); w.typingQuestionSeconds = 0;
    w.targets.clear(); w.targetCopy.clear();
    w.hud.menuText.clear(); w.hud.menuPanels.clear();
    w.attackers = 1;
    w.Sound(0x2000013Cu | kTypingSoundFlag);  // 0x004A0AA1
    return true;
}

bool TypingCoinScreenFrame(World::Impl& w) {
    auto& s = w.typingCoinScreen;
    if (!s.active) return false;
    ++s.age;
    // Enter of either player (the chapter chooser's confirm: buttons 4 / 8); the first 20 ticks are ignored (counter +0x1334 < 0x14).
    const uint32_t buttons = (w.pressed & 0xffffu) | (w.pressed >> 16);
    const bool confirm = (buttons & 0xCu) && s.age > 20 && s.age - s.since > 1;

    Background(w);
    Agent(w, s.age);
    for (int player = 0; player < 2; ++player) {  // the life marks (TypingWordHud's LifeHud, 0x004871F0) stay in front of the instructor
        if (w.player[player].state != 5 && w.player[player].state != 4) continue;
        w.TypingSprite(player ? 0x62C : 0x62B, player ? 584.f : 28.f, 412, 1, 1, 0, 0x004871F0);
        for (int life = 0; life < w.player[player].lives; ++life) {
            const int phase = ((w.frameCounter2BAC + life * 4) / 3) % 7;
            w.TypingSprite((player ? 0x73E : 0x736) + phase, player ? 548.f - life * 32 : 60.f + life * 32, 412, 1, 1, 0, 0x004871F0);
        }
    }
    Sprite(w, 0xE20 + s.chapter, 63, 47, 10.f, 5);  // 0x004A1400: CHAPTER n
    if (s.state == 0) {
        // 0x004A1430: green band behind five rows of circles, coin counter, achievement texts with their numbers, the coins.
        Sprite(w, 0xDF6, 0, 124, 20.f, 5, 80.f, 18.875f);
        Sprite(w, 0xDF7, 64, 103, 10.f, 5);
        Sprite(w, 0xDF8, 64, 154, 10.f, 5);
        Sprite(w, 0xDF5, 482, 91, 10.f, 5);
        const float rows[5] = {138, 165, 191, 218, 244};
        for (int i = 0; i < 5; ++i) Sprite(w, 0xE12 + i, 287, rows[i], 10.f, 5);
        Digits(w, s.total, 2, 0xE08, 529, 104, 5.f);
        Digits(w, kPoints[s.chapter], 4, 0xE08, 479, 166, 5.f);
        Digits(w, kAccuracy[s.chapter], 2, 0xE08, 534, 192, 5.f);
        Digits(w, kRankA[s.chapter], 2, 0xE08, 480, 219, 5.f);
        for (int i = 0; i < 5; ++i) {
            if (!(s.earned & (1u << i))) continue;
            const float x = 68.f + 37.f * float(i), y = 132.f + 26.f * float(i);
            if (s.fresh & (1u << i)) {
                // a coin earned now turns on its axis: 90 ticks a turn, width = sin (negative = seen from behind)
                const float turn = std::sin(float(w.frame % 90) * 6.2831853f / 90.f);
                Sprite(w, 0xDF4, x + 16.f, y + 16.f, 5.f, 0xA, turn, 1.f);
            } else {
                Sprite(w, 0xDF4, x, y, 5.f, 5);
            }
        }
        Bubble(w, 3, s.gained);
        if (confirm) {
            s.state = s.tier ? 1 : 3;
            s.since = s.age;
        }
    } else if (s.state == 1 || s.state == 2) {
        if (s.state == 1) { w.Sound(0x20000144u | kTypingSoundFlag); s.state = 2; }
        // 0x004A1790: the paper scroll with the unlocked feature, "Congratulations! Here's a present for you!"
        Sprite(w, kScroll[std::clamp(s.tier - 1, 0, 5)], 64, 151, 10.f, 5);
        Sprite(w, 0xE1D, 64, 119, 20.f, 5);
        Bubble(w, 0, 0);
        if (confirm) s.state = 3;
    }
    if (s.state == 3) {
        w.flags5900 = s.savedFlags;
        w.attackers = 0;
        w.typingResultsActive = false;
        s.active = false;
        s.done = true;
        w.stageEndCounter = 1;  // Mode6StageEnd runs its hand-over again (chapter select / credits)
    }
    return true;
}
}  // namespace game
