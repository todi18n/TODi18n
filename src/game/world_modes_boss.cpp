// game::World - boss mode (game type 3): the boss select (actor type 0x6C, Tod_e 0x00408DD0, spawned by st1evtbl
// scene 0x10 variant 0), the game setup after the choice (Tod_e 0x00409DA0), the boss records and the boss-mode
// stage end. Phase 3: reads Tod_e.exe tables and uses Tod sprite / model / texture ids directly.

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/mstack.h"
#include "game/world_modes.h"
#include "game/credits_roll.h"
#include "game/world_tod_menu.h"

namespace game {

namespace {

// Tod_e.exe data (image base 0x400000)
constexpr uint32_t kBossTable = 0x004DA5E0;      // {s16 stage, s16 scene} x 12
constexpr uint32_t kPortraitIds = 0x004DA610;    // u32 sprite id x 12 (portraits; 10 / 11 = the staff rolls)
constexpr uint32_t kNameIds = 0x004DA640;        // u32 sprite id x 12 (boss names)
constexpr uint32_t kRingLen = 0x004DA670;        // f32 2520 = 12 x 210
constexpr uint32_t kRingMax = 0x004DA674;        // f32 2100
constexpr uint32_t kRingMin = 0x004DA688;        // f32 -420
constexpr uint32_t kSlideDx = 0x004DA68C;        // f32 21
constexpr uint32_t kBrightStep = 0x004DA690;     // f32 0.07
constexpr uint32_t kMirrorDx = 0x004DA694;       // f32 56
constexpr uint32_t kPortraitDx = 0x004DA698;     // f32 221
constexpr uint32_t kFrameDx = 0x004DA6A0;        // f32 216
constexpr uint32_t kMarkX0 = 0x004DA6A4;         // f32 83
constexpr uint32_t kMarkScale = 0x004DA6A8;      // f32 36
constexpr uint32_t kBlinkScale = 0x004DA678;     // f32 1/45
constexpr uint32_t kBlinkBase = 0x004DA67C;      // f32 45
constexpr uint32_t kStarFreq = 0x004DA510;       // f64
constexpr uint32_t kStarAmp = 0x004DA4E0;        // f32 0.05
constexpr uint32_t kStarBase = 0x004DA680;       // f64 1.0
constexpr uint32_t kRankByDiff = 0x004F137C;     // s8 x 5: the initial rank per difficulty
constexpr uint32_t kTitleBase = 0x004DBCE8;      // s16 first sprite of the stage's boss picture, per stage
constexpr uint32_t kTitleFlag = 0x004DBCF4;      // u8 event flag that ends the picture, per stage
constexpr uint32_t kPadBase = 0x005926A0;        // pad masks per player: up 0xA0, down 0xA8, left 0xB0, right 0xB8, ok 0xC0 / 0xC8, back 0xD0

float F32(const ExeImage& exe, uint32_t va) {
    float f = 0;
    exe.Read(va, &f, 4);
    return f;
}
double F64(const ExeImage& exe, uint32_t va) {
    double d = 0;
    exe.Read(va, &d, 8);
    return d;
}
float Bits(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

// The carousel has 12 slots (Tod_e 0x408DD0 idiv 0xC; 10 and 11 are the staff rolls)
constexpr int kStripN = 12;

// A prepared Tod sprite with scale (World::TodSprite has none); the sprite lands last in hudSprites
void TodSpriteScaled(World::Impl& w, int raw, float x, float y, float depth, float sx, float sy, uint32_t flags, uint32_t source = 0) {
    const size_t n = w.hudSprites.size();
    w.TodSprite(raw, x, y, depth, flags);
    if (w.hudSprites.size() == n) return;
    w.hudSprites.back().sx = sx;
    w.hudSprites.back().sy = sy;
    if (source) w.hudSprites.back().source = source;
}

}  // namespace

// The select screens' agent (0x00497F80, shared by the boss / training selects): camera matrix x T(-10, -22, -27) x
// RotX(0) RotZ(0xFD80) RotY(0x8E88) gives position and angles; drawn with its shadow (0x00411090)
void SelectAgentDraw(World::Impl& w, EnemyTask& a) {
    Mat4 m = w.cam.inverse;
    mx::Translate(m, -10.0f, -22.0f, -27.0f);
    mx::RotX(m, 0);
    mx::RotZ(m, 0xFD80);
    mx::RotY(m, 0x8E88);
    mx::GetTranslation(m, a.pos);
    MatrixToAnglesYAxis(m, &a.rot[0], &a.rot[1], &a.rot[2]);
    // 0x0041DC10(0x009A5C2C, context pitch / yaw, 0x009A5C20..): env block 1 from the camera (renderer state)
    w.LightCustom(w.env.block1.lightIntensity, w.cam.pitch, w.cam.yaw, w.env.block1.lightColor);
    w.animLight = 0;
    w.AnimDraw(a);
    w.animLight = 1;
    w.EnemyShadow(a);
    w.LightScene();  // 0x0041DCC0
    ++a.anim.counter[0];
}

// 0x00413CC0: the screens' dimming counter
void ModesDimCount(World::Impl& w) {
    if (w.held == 0 && w.pressed == 0) {
        if (18000 < ++w.front.dimCounter && w.front.dimCounter > 0x468C) w.front.dimCounter = 0x468C;
    } else {
        w.front.dimCounter = 0;
    }
}

namespace {

struct BossSelect : EnemyTask {  // 0x00425010 object (0x13F4)
    int16_t step = 0;            // +0x1310
    int sel = 0;                 // +0x1350
    int prevSel = 0;             // +0x136C
    int diff = 0;                // +0x1354 difficulty chosen (<= the boss's grade, < 5)
    int open = 7;                // +0x1330 last selectable entry (9 once all eight grades are set)
};

// Tod_e 0x00409CF0: a grade mark (model 0x1D10, view space, translucent alpha), turning on the current entry
void GradeMark(World::Impl& w, int entry, int i, float x, int spin, float alpha) {
    ModesState& m = *w.modes;
    const ExeImage& exe = w.exe;
    const float k = F32(exe, kMarkScale);
    Mat4 t = Mat4::Identity();
    mx::Translate(t, ((x - F32(exe, kMarkX0)) / w.focal) * k, (static_cast<float>(i * 0x20 - 2) / w.focal) * k, -36.0f);
    if (entry != m.bossCur) spin = 0;
    mx::RotY(t, static_cast<int16_t>(spin));
    w.Draw(0x1D10, t, 8, alpha, false, -1, true);  // 0x004185A0
}

// the grade-5 marks' light 0x0041DC10(0x009A378C, 0x009A3558, 0x009A355C, 1.0, 0, 0)
void RedLight(World::Impl& w) {
    const float red[3] = { 1.0f, 0.0f, 0.0f };
    w.LightCustom(w.env.lightIntensity, w.env.lightPitch, w.env.lightYaw, red);
}

// Tod_e 0x00409AB0: one carousel entry (frame 0xEA9, portrait kPortraitIds[k] tinted by its brightness, grade marks)
void BossEntry(World::Impl& w, BossSelect& b, int k, float x, float bright) {
    ModesState& m = *w.modes;
    const ExeImage& exe = w.exe;
    w.LightColor(bright, bright, bright);  // 0x004AA0A0: the portrait tint and the grade marks' light colour
    if (740.0f < x + F32(exe, kFrameDx)) return;  // 0x004DA69C: off the right edge
    w.TodSprite(0xEA9, x + F32(exe, kFrameDx), 90.0f, 100.0f, 0);
    if (b.open >= k) {
        uint32_t flags = 0x2000;
        float px = x + F32(exe, kPortraitDx);
        if (k == 2 || k == 4 || k == 6) {  // the second boss of a stage: the first one's portrait, mirrored
            flags = 0x2010;
            px = px - F32(exe, kMirrorDx);
        }
        const size_t first = w.hudSprites.size();
        w.TodSprite(static_cast<int>(exe.U32(kPortraitIds + static_cast<uint32_t>(k) * 4)), px, 130.0f, 90.0f, flags);
        for (size_t i = first; i < w.hudSprites.size(); ++i) {
            w.hudSprites[i].tinted = true;
            w.hudSprites[i].tint[0] = w.hudSprites[i].tint[1] = w.hudSprites[i].tint[2] = bright;
        }
    }
    if (b.open < k) return;
    const int grade = k < 10 ? m.bossGrades[k] : -1;
    if (grade < 0) return;
    if (k == m.bossCur) {
        m.bossSpin = static_cast<int16_t>(m.bossSpin + 0x1FE);
        for (int i = 0; i < grade + 1; ++i) {
            if (grade == 5) RedLight(w);  // 0x0041DC10(0x009A378C, 0x009A3558, 0x009A355C, 1, 0, 0)
            if (i < b.diff + 1) GradeMark(w, k, i, x, m.bossSpin, 1.0f);
            else if (i < 5) GradeMark(w, k, i, x, 0, 0.3f);
            if (grade == 5) w.LightScene();  // 0x0041DCC0
        }
    } else {
        for (int i = 0; i < grade + 1; ++i) {
            if (grade == 5) RedLight(w);
            if (i < 5) GradeMark(w, k, i, x, m.bossSpin, 1.0f);
            if (grade == 5) w.LightScene();
        }
    }
}

// Tod_e 0x00409670: background, title, carousel (slides 10 frames on a change), cursor star, boss name, arrows, captions
void BossSelectDraw(World::Impl& w, BossSelect& b) {
    ModesState& m = *w.modes;
    const ExeImage& exe = w.exe;
    int id = 0xE83;
    for (int y = 0; id < 0xE97; y += 0x80)
        for (int x = 0; x < 0x280; x += 0x80) w.TodSprite(id++, static_cast<float>(x), static_cast<float>(y), 200.0f, 0);
    w.TodSprite(0xEC1, 320.0f, 54.0f, 1.0f, 10);
    if (m.bossAnim == 1 || m.bossAnim == 2) {
        ++m.bossAnimCount;
        const float da = F32(exe, kBrightStep), dx = F32(exe, kSlideDx);
        const float ring = F32(exe, kRingLen);
        const float maxX = F32(exe, kRingMax);
        for (int k = 0; k < kStripN; ++k) {
            ModesState::Slot& s = m.bossSlots[k];
            if (k == m.bossCur) s.a = s.a + da;
            if (k == m.bossPrev) s.a = s.a - da;
            if (m.bossAnim == 1) {
                s.x = s.x - dx;
                if (s.x < F32(exe, kRingMin)) s.x = s.x + ring;
            } else {
                s.x = s.x + dx;
                if (maxX < s.x) s.x = s.x - ring;
            }
        }
        if (m.bossAnimCount == 10) m.bossAnim = m.bossAnimCount = 0;
    }
    for (int k = 0; k < kStripN; ++k) BossEntry(w, b, m.bossSlots[k].id, m.bossSlots[k].x, m.bossSlots[k].a);
    // 0x004AA0A0(1, 1, 0.2) for the star, then back to the env light colour
    for (int c = 0; c < 3; ++c) w.light.color[c] = w.env.lightColor[c];
    {  // the cursor star pulses (x87 sin of 0x00A0D228 % 60)
        // the FPU runs at 24-bit precision (Direct3D): every x87 step rounds to a float
        const float arg = static_cast<float>(static_cast<double>(static_cast<int>(w.seedCounter % 0x3C) * 0x444) * F64(exe, kStarFreq));
        const float s = static_cast<float>(std::sin(static_cast<double>(arg)));
        const float sc = static_cast<float>(s * F32(exe, kStarAmp)) + static_cast<float>(F64(exe, kStarBase));
        const size_t n = w.hudSprites.size();
        TodSpriteScaled(w, 0xEA8, 322.0f, 194.0f, Bits(0x42006666), sc, sc, 0x200A);
        if (w.hudSprites.size() > n) {
            SpriteDef& d = w.hudSprites.back();
            d.tinted = true;
            d.tint[0] = d.tint[1] = 1.0f;
            d.tint[2] = Bits(0x3E4CCCCD);
        }
    }
    if (b.sel <= b.open) w.TodSprite(static_cast<int>(exe.U32(kNameIds + static_cast<uint32_t>(b.sel) * 4)), 321.0f, 100.0f, 65.0f, 10);
    const uint32_t u = w.seedCounter % 0x3C;
    if (u < 0x2D) {
        const float alpha = u < 8 ? 1.0f : (F32(exe, kBlinkBase) - static_cast<float>(u)) * F32(exe, kBlinkScale);
        w.TodSprite(0xEBA, 100.0f, 136.0f, 2.0f, 0, alpha);
        w.TodSprite(0xEBA, 542.0f, 136.0f, 2.0f, 0x17, alpha);
    }
    w.TodSprite(0xEBE, 144.0f, 365.0f, 31.0f, 9);
    w.TodSprite(b.open < b.sel ? 0xEBD : 0xEBC, 219.0f, 361.0f, Bits(0x41F7D70A), 9);  // "You can't select this yet!" / "You can fight any boss ..."
}

// pad masks per player (Tod_e 0x005926A0.., one table per button, 8 bytes apart: 4 bytes per player, 2 players)
uint32_t Mask(World::Impl& w, uint32_t table) {
    return w.exe.U32(table + static_cast<uint32_t>(w.playersInGame) * 4);
}

void TaskBossSelect(Task& tk) {
    World::Impl& w = *CurrentWorld();
    BossSelect& b = tk.As<BossSelect>();
    ModesState& m = *w.modes;
    const ExeImage& exe = w.exe;
    m.bossSelectFrame = w.frame;
    if (b.step == 0) {
        // Returning to the chooser begins a fresh attempt. Players retained
        // by the retry/result flow already own their slots; the other player
        // can join here or after the fight starts.
        m.bossJoinedPlayers = 0;
        for (int p = 0; p < 2; ++p)
            if (w.player[p].state != 9 && w.player[p].state != 6)
                m.bossJoinedPlayers |= static_cast<uint8_t>(1u << p);
        // textures 0x16B / 0x1AE / 0x1B2, pol 0xC5, model 0x1D10, motion file 0x30, flush, BGM BOSS_MOD (Tod_e 0x00408DD0)
        for (const World::Impl::Request& r : { World::Impl::Request{ 0x54, 0x16B }, World::Impl::Request{ 0x54, 0x1AE },
                                               World::Impl::Request{ 0x54, 0x1B2 }, World::Impl::Request{ 0x52, 0xC5 },
                                               World::Impl::Request{ 0x50, 0x1D10 }, World::Impl::Request{ 0x56, 0x30 } })
            w.ProcessRequest(r);  // queued and flushed at once (0x0041D970)
        w.front.dimCounter = 0;
        w.Sound(0x10000024);
        b.actorSlot = -1;
        b.slot120 = -1;
        b.anim.kind = 0x3A;
        b.anim.motion[0] = 0x343;
        w.EnemyInitPose(b);  // 0x00410440
        b.nodeCb = 0x00411050;
        b.postRootFn = [](World::Impl&, EnemyTask&) {};
        b.anim.rotOrder = 1;
        b.anim.nodes[5].model = 0x162D;  // +0x4E0: the keyboard-holding agent
        b.anim.drawFlags &= ~2u;
        w.attackers = 1;  // 0x009C7006: the scene script waits (op 0x43)
        b.sel = b.prevSel = m.bossIndex;  // after the rush's last boss bossIndex is 9
        m.a2bbc = 0;
        w.flags5900 |= 0x18;
        m.bossRecord = 0;  // 0x009A34C0
        b.diff = b.sel < 10 ? m.bossGrades[b.sel] : 0;
        if (b.diff == 5) b.diff = 4;
        int graded = 0;  // all ten grade bytes are counted: 10 -> 11 (the staff rolls), >= 8 -> 9, else 7
        for (int i = 0; i < 10; ++i)
            if (m.bossGrades[i] != 0) ++graded;
        b.open = graded > 9 ? 11 : (graded >= 8 ? 9 : 7);
        m.bossCur = static_cast<int16_t>(m.bossIndex);
        m.bossRepeat = 0;
        m.bossRepeatDir = 0;
        m.bossAnim = m.bossAnimCount = 0;
        m.bossPrev = 0;
        m.bossSpin = 0;
        const int N = kStripN;
        const float ring = F32(exe, kRingLen);
        const float maxX = F32(exe, kRingMax);
        for (int i = 0; i < N; ++i) {
            const int k = (m.bossIndex + i) % N;
            ModesState::Slot& s = m.bossSlots[k];
            s.id = static_cast<int16_t>(k);
            const float x = static_cast<float>(i * 0xD2);
            s.x = maxX < x ? x - ring : x;
            s.a = i == 0 ? 1.0f : 0.3f;
        }
        b.step = 2;
    } else if (b.step > 0 && b.step < 5) {
        ++b.step;
    }
    // L / R held 60 frames: auto repeat (0x009C9020 held)
    const uint32_t mR = Mask(w, kPadBase + 0x18), mL = Mask(w, kPadBase + 0x10);
    if ((w.held & mR) == 0 && (w.held & mL) == 0) {
        m.bossRepeat = 0;
        m.bossRepeatDir = 0;
    } else if (++m.bossRepeat == 0x3C) {
        m.bossRepeat = 0;
        if (w.held & mR) m.bossRepeatDir = 1;
        else if (w.held & mL) m.bossRepeatDir = 2;
    }
    if (static const bool dbg = getenv("TOD_RUNLOG") != nullptr; dbg && (w.pressed || w.held || w.frame % 120 == 0))  // debug
        fprintf(stderr, "BOSSSEL pig %d players %d st0 %d st1 %d frame %d step %d anim %d sel %d cur %d pressed %X held %X maskR %X maskL %X repeat %d dir %d\n", w.playersInGame, w.players, w.player[0].state, w.player[1].state, w.frame, b.step, m.bossAnim, b.sel, m.bossCur,
                w.pressed, w.held, Mask(w, kPadBase + 0x18), Mask(w, kPadBase + 0x10), m.bossRepeat, m.bossRepeatDir);
    const int N = kStripN;
    auto setDiff = [&] {
        b.diff = b.sel < 10 ? m.bossGrades[b.sel] : 0;
        if (b.diff == 5) b.diff = 4;
    };
    if (m.bossAnim == 0) {
        if ((w.pressed & mR) || m.bossRepeatDir == 1) {
            w.Sound(0xA9);
            if (N - 1 < ++b.sel) b.sel = 0;
            setDiff();
            m.bossAnim = 1;
            m.bossPrev = m.bossCur;
            if (N - 1 < ++m.bossCur) m.bossCur = 0;
            m.bossSpin = 0;
            m.bossAnimCount = 0;
        } else if ((w.pressed & mL) || m.bossRepeatDir == 2) {
            w.Sound(0xA9);
            if (--b.sel < 0) b.sel = N - 1;
            setDiff();
            m.bossAnim = 2;
            m.bossPrev = m.bossCur;
            if (--m.bossCur < 0) m.bossCur = N - 1;
            m.bossSpin = 0;
            m.bossAnimCount = 0;
        }
    }
    if (b.sel <= b.open) {  // difficulty up / down within the boss's grade
        if (w.pressed & Mask(w, kPadBase)) {
            if (b.diff < m.bossGrades[b.sel] && b.diff < 4) {
                w.Sound(0x700A9);
                ++b.diff;
            }
        } else if ((w.pressed & Mask(w, kPadBase + 8)) && 0 < b.diff) {
            w.Sound(0x600A9);
            --b.diff;
        }
    }
    // the agent's motion: 0x343 (walk in) -> 0x345, 0x349 (shake head at a locked entry) -> 0x34A
    if (b.sel == b.prevSel) {
        if (b.anim.motion[0] == 0x343 && b.anim.tick[0] == w.MotionTicks(0x343) - 1) w.AnimBlendTo(b, 0x345, 0, 2);
        else if (b.anim.motion[0] == 0x349 && b.anim.tick[0] == w.MotionTicks(0x349) - 1) w.AnimBlendTo(b, 0x34A, 0, 2);
    } else if (b.open < b.prevSel) {
        w.AnimSetMotion(b, b.sel <= b.open ? 0x343 : 0x349);
    } else if (b.open < b.sel) {
        w.AnimSetMotion(b, 0x349);
    }
    {
        const size_t first = w.hudSprites.size();
        BossSelectDraw(w, b);
        for (size_t i = first; i < w.hudSprites.size(); ++i) w.hudSprites[i].source = 0x00425780;
    }
    const bool forcedEntry = w.cfg.portBossEntry >= 0 && 4 < b.step;  // --boss N: confirm that entry once, locked or not
    if (forcedEntry) {
        b.sel = std::min(w.cfg.portBossEntry, 9);
        b.diff = 0;
        w.cfg.portBossEntry = -1;
    }
    if ((forcedEntry || (w.pressed & (Mask(w, kPadBase + 0x20) | Mask(w, kPadBase + 0x28)))) && 4 < b.step) {
        if (forcedEntry || b.sel <= b.open) {
            if (b.sel >= 10) {
                // Staff roll AC / DC (Tod_e 0x409707: game mode 7 = the end program, then 0x41EBA0 scrolls the credits from the exe's name
                // lists over the capsule hall; nobody types; afterwards the boss select again): credits_roll.cpp
                w.Sound(0x80000000);
                w.Sound(0x121A9);
                StartStaffRoll(w, b.sel);
                w.ts.KillCurrent();
                return;
            }
            w.Sound(0x80000000);
            w.Sound(0x121A9);
            const int stage = exe.S16(kBossTable + static_cast<uint32_t>(b.sel) * 4);
            const int scene = BossTableScene(w, b.sel);
            m.bossIndex = b.sel;
            m.bossDiff = b.diff;  // 0x009C8FB0
            if (b.sel == 9) {
                m.bossIndex = 0;
                m.a2bbc = 1;  // boss rush
            }
            BossGameSetup(w);  // 0x00425E90
            w.runner->camera.args[0] = 1;  // 0x009A6184: the select's held camera preset ends next camera frame
            w.runner->yield = false;       // 0x009C8EA0: the VM's wait op restarts (one more frame)
            if (stage != 0 || scene != 0x10) BossSwitchScene(w, stage, scene);
            w.ts.KillCurrent();
            return;
        }
        w.Sound(0x200A9);
    }
    if ((w.pressed & (Mask(w, kPadBase + 0x30) | 0x20002u)) && 4 < b.step) {  // back to the mode select (Typing of the Dead: Escape / Backspace)
        w.Sound(0x500A9);
        w.FrontAfterStart();  // 0x00406FD0 credits, 0x0049DFD0, 0x0040AC10
        w.front.modeRequest = 4;
        w.ts.KillCurrent();
        return;
    }
    ModesDimCount(w);
    SelectAgentDraw(w, b);
    b.prevSel = b.sel;
}

}  // namespace

// 0x00425E90: the game after a boss choice (pause allowed again, records cleared, rank from the chosen difficulty)
void BossGameSetup(World::Impl& w) {
    ModesState& m = *w.modes;
    w.flags5900 = (w.flags5900 & ~0x38u) | 2;
    w.bossActive = 0;  // 0x009CA0EA
    m.bossTime = 0;    // 0x009C7060
    w.attackers = 0;
    w.rankTimerOn = true;
    w.rank = static_cast<int8_t>(w.exe.S16(kRankByDiff + static_cast<uint32_t>(m.bossDiff)) & 0xFF) + w.players * 4;  // Tod_e 0x00409DA0
    w.rankAdj = 0;
    w.rankTimer = 1;
    for (auto& P : w.player) {
        P.streak = 0;
        P.shots = 0;
        P.hits = 0;
    }
    // 0x0041D440, 0x004040A0, 0x00412FD0, flush 0x0041D970
    memset(w.komono40Intact, 1, sizeof(w.komono40Intact));  // 0x00463680
    w.canShoot = 0;
}

void BossRecords(World::Impl& w) {  // 0x00425F40
    if (!w.modes || w.runner->cfg.gameType != 3) return;
    ModesState& m = *w.modes;
    int rec = 0;
    m.bossRecord = 0;
    auto fives = [&] {
        int n = 0;
        for (int8_t g : m.bossGrades) n += g == 5;
        return n;
    };
    const int before = fives();
    if (m.a2bbc == 0) {
        if (!(m.bossDiff < m.bossGrades[m.bossIndex]) && m.bossDiff <= 4) {
            ++m.bossGrades[m.bossIndex];
            rec = 1;
        }
    } else if (m.a2bbc == 1 && m.bossIndex == 8 && !(m.bossDiff < m.bossGrades[9]) && m.bossDiff <= 4) {
        ++m.bossGrades[9];
        rec = 1;
    }
    const int after = fives();
    if (after != before && after == 10) {  // every boss at the top grade: three items
        for (int i : { 6, 0x13, 0x1D })
            if (m.items[i] < 99) ++m.items[i];
        ++rec;
    }
    // grades / items copied into the save block (0x009C9F33.., 0x009C9F3D..): ModesState::Store
    int graded = 0;
    for (int8_t g : m.bossGrades) graded += 0 < g;
    if (graded == 10) {
        m.save.SetU8(SaveData::kFlags, static_cast<uint8_t>(m.save.U8(SaveData::kFlags) | 4));
        ++rec;
    }
    if (rec != 0) m.bossRecord = 1;
    if (rec != 0 && w.cfg.portTyping) m.Store(w);  // the typing build keeps just the grades (ModesState::Store)
}

// 0x004157F0(p) in boss mode: the player qualifies for the boss's time table (its 10th time not beaten: -1)
int BossRankCheck(World::Impl& w, int p) {
    ModesState& m = *w.modes;
    int t = m.bossIndex + 2;  // 0x009A32C0.. = tables 2.. of 0x0057A354
    if (m.bossIndex == 8 && m.a2bbc != 0) t = 11;
    else if (m.bossIndex >= 9) t = 11;
    if (w.players == 2) return -1;  // 0x007C211C
    if (m.tables[t][9].score < m.bossTime) return -1;
    return w.player[p].state != 9 ? 1 : -1;
}

// {stage, scene} of the boss table, Tod_e 0x004DA5E0 (entry 9, the rush, is {0, 0x10}, the select)
int BossTableScene(World::Impl& w, int index) {
    return w.exe.S16(kBossTable + 2 + static_cast<uint32_t>(index) * 4);
}

// 0x00425010 for a boss outside stage 1 (original: the stage changes inside the running stage tasks). Here, like the end of a boss fight in game type 3 (ModesStageEnd) this hands the next event mode
// and scene to the stage chain (World::Impl::Step -> ChainStage -> StartStage), which loads the stage table, the
// stage's motion list (Tod_e 0x00500184[stage] in boss mode), models and textures, and starts the stage afresh.
void BossSwitchScene(World::Impl& w, int stage, int scene) {
    w.nextEventMode = stage;
    w.runner->scene = scene;
    w.subState = 1;
}

namespace {

struct BossTitle : WTask {   // actor 0x60 in boss mode: 0x004342E0 -> 0x00434920 (+0x1312 step, +0x1330 count)
    int16_t step = 0;
    int count = 0;
};

// Tod_e 0x00422DA0: the boss picture until the stage's event flag (kTitleFlag), then the fight timer (0x009C7060: the
// original measures wall-clock time, GetTickCount 0x0049DF00 / 0x0049DF20 x 0.06; here game frames), blinking after the
// boss is down
void TaskBossTitle(Task& tk) {
    World::Impl& w = *CurrentWorld();
    BossTitle& t = tk.As<BossTitle>();
    ModesState& m = *w.modes;
    const ExeImage& exe = w.exe;
    const int stage = w.runner->mode;
    switch (t.step) {
    case 0:
        w.ProcessRequest({ 0x54, static_cast<uint32_t>(stage + 0x1F7) });  // the picture's texture, released again in step 2 + flush
        w.rankAdj = 0;
        w.rankTimerOn = true;
        w.rankTimer = 1;
        {   // Tod_e 0x00422DA0 case 0: the rank of the fight by difficulty (a table built on the stack)
            static const int kRank[5] = { 0, 4, 7, 10, 12 };
            w.rank = kRank[std::clamp(m.bossDiff, 0, 4)];
        }
        t.step = 1;
        [[fallthrough]];
    case 1: {
        const int base = exe.S16(kTitleBase + static_cast<uint32_t>(stage) * 2);
        for (int r = 0, k = 0; r < 4; ++r)
            for (int c = 0; c < 5; ++c, ++k) {
                const size_t n = w.hudSprites.size();
                w.TodSprite(base + k, static_cast<float>(c * 0x80), static_cast<float>(r * 0x80), 2.0f, 0);
                if (w.hudSprites.size() > n) w.hudSprites.back().source = 0x00434920;
            }
        if (w.runner->flags[exe.U32(kTitleFlag + static_cast<uint32_t>(stage)) & 0xFF] == 1) ++t.step;
        break;
    }
    case 2:  // texture 0x18C + stage released
        w.flags5900 &= ~0x20u;
        ++t.step;
        break;
    case 3:
        if (w.bossActive == 0) break;
        t.step = 4;
        m.timerStart = w.frame;  // 0x0049DF00
        m.timerBase = 0;
        if (m.a2bbc == 1 && m.bossIndex != 0) m.timerBase = m.bossTime;  // 0x0049DF70 (boss rush: the time goes on)
        [[fallthrough]];
    case 4:
        if (w.bossActive == 0) {
            ++t.step;
            t.count = 0;
        } else {
            m.bossTime = m.Clock(w.frame);  // 0x0049DF20
        }
        break;
    case 5:
        if (0x78 < t.count++) t.step = 6;
        break;
    default: break;
    }
    if ((2 < t.step && t.step != 5) || (t.step == 5 && t.count % 0x1E < 0x14)) {
        const int v = m.bossTime;
        const int hi = static_cast<int>((static_cast<int64_t>(v) * 0x64A7C8C7) >> 32) - v;
        int f = v + ((hi >> 0x11) - (hi >> 0x1F)) * 0x34BC0;
        const int mins = f / 0xE10;
        f %= 0xE10;
        const int secs = f / 0x3C, cs = ((f % 0x3C) * 100) / 0x3C;
        // colon sprites 0x6AD / 0x6B5 (0.6 high), the digits trn_byo 0xE72 + digit (32x32)
        auto dig = [&](int id, float x, float y, float sy) { TodSpriteScaled(w, id, x, y, Bits(0x3F4CCCCD), 1.0f, sy, 10, 0x00434920); };
        auto num = [&](int digit, float x) { TodSpriteScaled(w, 0xE72 + digit, x, 420.0f, Bits(0x3F4CCCCD), 1.0f, 1.0f, 10, 0x00434920); };
        if (0 < mins / 10) num(mins / 10, 220.0f);
        num(mins % 10, 248.0f);
        dig(0x6AD, 270.0f, 438.0f, 0.6f);
        num(secs / 10, 292.0f);
        num(secs % 10, 320.0f);
        dig(0x6B5, 342.0f, 438.0f, 0.6f);
        num(cs / 10, 364.0f);
        num(cs % 10, 392.0f);
    }
}

}  // namespace

bool SpawnModes(World::Impl& w, Task& t, SpawnTask& s) {
    switch (s.rec.type) {
    case 0x60: {  // title card in boss mode (0x004342E0 -> 0x00434920)
        if (w.runner->cfg.gameType != 3) return false;
        w.flags5900 |= 0x20;
        auto d = std::make_unique<BossTitle>();
        d->fn = 0x00434920;
        t.data = std::move(d);
        t.fn = TaskBossTitle;
        TaskBossTitle(t);
        return true;
    }
    case 0x23:  // training lesson 4: the mount alone (variant 2, world_st1b_boss.cpp)
        if (w.runner->cfg.gameType != 2) return false;
        return SpawnMount23(w, t, s.rec);
    case 0x47:  // Enemy Sweep: one leech crossing the alley
        if (w.runner->cfg.gameType != 2) return false;
        SpawnTrainBat(w, s.rec);
        w.ts.KillCurrent();
        return true;
    case 0x48:  // Enemy Sweep: one flying enemy and its carried body
        if (w.runner->cfg.gameType != 2) return false;
        SpawnTrainBird(w, t, s.rec);
        return true;
    case 0x1A: case 0x1B:  // training: the lessons' spawners (world_modes_train.cpp)
        if (w.runner->cfg.gameType != 2) return false;
        return SpawnLessonActor(w, t, s);
    case 0x6C: {  // boss select: the spawn task becomes it (same block)
        auto d = std::make_unique<BossSelect>();
        d->fn = 0x00425010;
        memcpy(d->pos, s.rec.pos, 12);
        memcpy(d->rot, s.rec.rot, 12);
        t.data = std::move(d);
        t.fn = TaskBossSelect;
        TaskBossSelect(t);
        return true;
    }
    default:
        return false;
    }
}

}  // namespace game
