// game::World - the stage-1 boss: actor 0x22 variant 1 (0x0049B0D0 -> 0x0049B620, behaviour table 0x00598008:
// 0x0049B640 intro, 0x0049B850 first phase, 0x0049C190 second phase, 0x0049C910 death) riding actor 0x23
// (0x0048FD90 -> 0x0048FE90, behaviour table 0x00597268: 0x0048FEB0 intro, 0x00490150 attacks, 0x00490B00 down,
// 0x00490C50 lying); the name card 0x00437A70 / 0x00437AC0, the health bar 0x00435E50 / 0x00435C80, the dust ring
// 0x00491700, the landing flash 0x0049DEA0 and the sound repeat task 0x00435EE0 / 0x00435E90.
// See the old stage1b note (removed). CONFIRMED / CODE as in world_st1b.cpp.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "game/mstack.h"
#include "game/shoot_camera.h"
#include "game/typing_boss_rules.h"
#include "game/world_internal.h"

namespace game {

bool StartTypingChapterChoice(World::Impl& world);
bool StartTypingCoinScreen(World::Impl& world);

namespace {

float F32(const ExeImage& exe, uint32_t va) {
    float f = 0;
    exe.Read(va, &f, 4);
    return f;
}

float Bits(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

int SourceBossRank(World::Impl& w) {
    // Source4376D0 mutates the campaign rank when a boss reads it.
    if (w.typingReferenceActive && w.cfg.gameType!=3) {
        if (w.cfg.eventMode==0) w.rank=std::min(w.rank,12);
        else if (w.cfg.eventMode==1) w.rank=std::min(w.rank,14);
    }
    return w.rank;
}

void TypingJudgmentInstructions(World::Impl& w, int age, int sprite) {
    // PC424CB0/424D30: thirty-frame fade, two-second instruction hold,
    // then thirty frames restoring the scene. Sprites keep their white tint.
    const float fade = std::clamp(float(std::min(age, 180-age))/30.f, 0.f, 1.f);
    w.typingInstructionFade = fade;
    if (age < 30 || age > 150) return;
    if (age == 30) w.TypingSound(0x000436A9u);
    for (int i=0;i<4;++i) w.TypingSprite(sprite+i,128.f*float(i+1),334,1,1,0xA,0x00424D30);
}

template <class T> T* AliveTask(World::Impl& w, T* p, uint32_t serial) {
    if (!p) return nullptr;
    for (Task* t : w.ts.Live())
        if (t->serial == serial) return t->data.get() == p ? p : nullptr;
    return nullptr;
}

// Actor 0x22 variant 1 fields beyond Actor22Task (+0x1324 = talk, +0x1338 / +0x133C = mouth there)
struct BossState : TaskData {
    int phase = 0;          // +0x1320 (1 once hp <= P s16 0xC: faster paths / attacks)
    int timer1328 = 0;      // +0x1328 letterbox timer of the taunt lines
    int damage = 0;         // +0x132C hits on the mount this frame (taken in 0x0049D220)
    int count = 0;          // +0x1330
    int steps = 0;          // +0x1334
    float pathT = 0;        // +0x1340 tick on path +0x1350
    float pathStep = 0;     // +0x1344
    float f1348 = 0;        // +0x1348
    int path = 0;           // +0x1350 (camera path 0x104 + path / 0x140 + path)
    int level = 8;          // +0x1354 aggression 0..15
    int hit1358 = 0;        // +0x1358
    int mountHits = 0;      // +0x135C
    int attack1360 = 0;     // +0x1360 the mount's attack landed
    int hits1364 = 0;       // +0x1364
    int landed1368 = 0;     // +0x1368
    int flag136C = 0;       // +0x136C
    float dist = 0;         // +0x1370 the mount's distance to the players (written by the mount)
    float off[3] = {};      // +0x13C0
    float saved[3] = {};    // +0x13CC
    EnemyTask* mount = nullptr;  // +0x1394
    uint32_t mountSerial = 0;
    unsigned typingWordPhase = 0;
    float typingPathFraction = 0;
    int typingInstructions = 0;
    bool zealFlown = false;   // TOD: the second phase has shown no word box before its first flight (TOD-DIFFERENCES 8)
};

}  // namespace

// Actor 0x23 (0x0048FD90): the mount (skeleton 0x44)
struct MountTask : EnemyTask {
    int phase = 0;          // +0x1320
    int saved1350 = 0;      // +0x1350 sub-state before a stagger
    float f13C0[3] = {};    // +0x13C0
    int count1330 = 0;      // +0x1330 (variant-1 intro 0x00490D00)
    Actor22Task* rider = nullptr;  // +0x1394
    uint32_t riderSerial = 0;
};

namespace {

BossState& Boss(Actor22Task& a) { return *static_cast<BossState*>(a.boss.get()); }

int JudgmentPath(const World::Impl& w, int native) {
    // Reference rider paths125/126/166/1A1 correspond to103/104/144/17F.
    return PathKey(true, native);  // Tod_e camera path id = Hod2 + 0x22
}

// 0x00409B70(dy): view position of the body point, hit target, body point + dy, lock-on candidate
void ViewPos(World::Impl& w, EnemyTask& e, float dy) {
    mx::Transform(w.cam.view, e.body, e.viewPos);
    w.RegisterTarget(&e);
    e.body[1] = dy + e.body[1];
    w.SyncLock(e);
    w.lockOn.Register(e.lock, w.playerPos);  // 0x00408EC0
    static const bool dbg = getenv("TOD_BODYDBG") != nullptr;
    if (dbg)
        fprintf(stderr, "%d body fn %X body %.6f %.6f %.6f bv %.6f %.6f %.6f pos %.6f %.6f %.6f\n", w.frame, e.fn, e.body[0], e.body[1], e.body[2], e.bodyView[0], e.bodyView[1], e.bodyView[2],
                e.pos[0], e.pos[1], e.pos[2]);
}

// 0x0049DE60(x, z, px, pz, &yaw): yaw facing away from (px, pz) (Cam_DirToAngles of the difference)
int FaceYaw(float x, float z, float px, float pz) {
    int pitch = 0, yaw = 0;
    mx::DirToAngles(x - px, 0.0f, z - pz, &pitch, &yaw);
    return yaw & 0xFFFF;
}

void ReleaseSlots(World::Impl& w, EnemyTask& e) {
    if (e.slot120 != -1 && e.lock) {  // 0x004092B0
        w.lockOn.Remove(e.lock);
        e.slot120 = -1;
    }
    if (e.actorSlot != -1) {  // 0x004092D0
        if (e.actorSlot >= 0 && e.actorSlot < 14) w.actorSlots[e.actorSlot] = nullptr;
        e.actorSlot = -1;
    }
}

// 0x0049DB90(path, t): the rider's offset on camera path `path` (y - 3) in the mount's frame
void PathPlace(World::Impl& w, BossState& b, int path, float t) {
    path = JudgmentPath(w, path);
    float p[3] = {}, tg[3] = {};
    int roll = 0;
    if (!w.cameraBank.Evaluate(path, t, p, tg, &roll, false)) w.Note("boss path " + std::to_string(path) + " missing");
    b.off[0] = p[0];
    b.off[1] = p[1] - 3.0f;
    b.off[2] = p[2];
}

// 0x0049DBE0(path, t): target point = camera path point in the players' frame (10 in front)
void PathTarget(World::Impl& w, BossState& b, int path, float t) {
    path = JudgmentPath(w, path);
    float p[3] = {}, tg[3] = {};
    int roll = 0;
    if (!w.cameraBank.Evaluate(path, t, p, tg, &roll, false)) w.Note("boss path " + std::to_string(path) + " missing");
    Mat4 m = Mat4::Identity();
    mx::Translate(m, w.playerPos[0], w.playerPos[1], w.playerPos[2]);
    mx::RotY(m, w.runner->camera.playerYaw + 0x8000);  // 0x009C71F0
    mx::Translate(m, 0.0f, 0.0f, -10.0f);
    mx::Transform(m, p, b.off);
}

float PathLen(const World::Impl& w, int path) { return F32(w.exe, 0x0058AB08 + static_cast<uint32_t>(path % 0x21) * 8); }

// 0x0049DC90: next path by aggression (table 0x00570D64), the distance to the players (60) and rand
void PickPath(World::Impl& w, BossState& b) {
    const int r1 = w.Rand(0x0049DC98);
    const bool near = b.dist <= 60.0;
    const int th = w.exe.S16(0x0058AC60 + static_cast<uint32_t>(b.level) * 2);
    const int r2 = w.Rand(0x0049DCDA);
    const int idx = r2 % 10 + ((near ? 1 : 0) + (th <= r1 % 100 ? 2 : 0)) * 10;
    const int s = w.exe.S16(0x0058AC10 + static_cast<uint32_t>(idx) * 2);
    const int r3 = w.Rand(0x0049DCFE) & 1;
    b.pathT = 0;
    b.path = s + r3 * 0x21;
}

// 0x0049DD90: 20 steps back to the nearer end of the path's middle section
void StepBack(World::Impl& w, BossState& b) {
    const uint32_t i = static_cast<uint32_t>(b.path % 0x21) * 8;
    const float a = F32(w.exe, 0x0058AB0C + i), l = F32(w.exe, 0x0058AB08 + i);
    float f;
    if (a <= b.pathT) {
        if (b.pathT < (a + l) * 0.5f) {
            b.steps = 0x14;
            b.pathStep = (b.pathT - a) * -0.05f;
            return;
        }
        f = l;
    } else {
        if (b.pathT < a * 0.5f) {
            b.steps = 0x14;
            b.pathStep = b.pathT * -0.05f;
            return;
        }
        f = a;
    }
    b.steps = 0x14;
    b.pathStep = (f - b.pathT) * 0.05f;
}

void Stagger(World::Impl& w, Actor22Task& a, uint32_t site) {
    a.flags34 |= 0x40000100;
    const int r = w.Rand(site) & 1;
    w.AnimBlendTo(a, w.exe.S16(0x0058AAF4 + static_cast<uint32_t>(r) * 2), 0, 3);
    if (a.variant == 1) w.Sound(0x2A18A9);
    else if (a.variant == 2) w.Sound(0x2F23A9);
}

// 0x0049D640: shots of this frame: points (node 2: 120, else 10), node blood, 30 damage (25 with two players);
// returns the player (2: both, -1: none)
int BossShots(World::Impl& w, Actor22Task& a, BossState& b) {
    int res = -1;
    for (int p = 0; p < 2; ++p) {
        const uint32_t bit = 1u << (p + 1);
        const int node = (a.flags34 & bit) ? a.hitNode[p] : 0;
        if (node != 0) {
            res = res + 1 + p;
            w.AddScore(p, node == 2 ? 0x78 : 10);
            w.SpawnNodeBlood(a, node);  // 0x00407200
            int dmg = w.playersInGame != 2 ? 30 : 25;
            if (w.cfg.portTyping && a.typingStrike) {
                a.typingStrike = false;
                dmg = int(TypingJudgmentWordDamage(w.playersInGame == 2));
            } else dmg = static_cast<int>(TypingDamage(a, static_cast<float>(dmg)));
            a.hp = static_cast<int16_t>(a.hp - dmg);
            ++b.hit1358;
            ++b.hits1364;
        }
        a.hitNode[p] = 0;
        a.anim.nodes[node & 31].flags &= ~bit & ~8u;
    }
    return res;
}

void BossDraw(World::Impl& w, Actor22Task& a, BossState& b);

// 0x0049D220: first-phase damage (also the mount's relayed hits +0x132C); at P s16 0xE the second phase starts
void BossHits1(World::Impl& w, Actor22Task& a, BossState& b) {
    static const bool kHandled[12] = { false, true, false, false, false, true, false, true, false, false, false, true };
    if (a.sub < 1 || a.sub > 11 || !kHandled[a.sub]) return;
    a.hp = static_cast<int16_t>(a.hp - b.damage);
    const int thrE = a.record.ParamS16(0xE), thrC = a.record.ParamS16(0xC);
    auto nextPhase = [&](uint32_t site) {
        Stagger(w, a, site);
        ++a.behaviour;
        a.sub = 0;
        a.rot[1] = FaceYaw(a.pos[0], a.pos[2], w.playerPos[0], w.playerPos[2]);
        a.hp = static_cast<int16_t>(thrE);
        w.bossBar = static_cast<float>(a.hp) / static_cast<float>(a.hpMax);
    };
    if (!(a.flags34 & 8) || (a.flags34 & 0x40000000)) {
        if (thrE < a.hp) return;
        nextPhase(0x0049D3E7);
    } else {
        BossShots(w, a, b);
        if (thrE < a.hp) {
            if (b.phase == 0 && a.hp <= thrC) b.phase = 1;
            Stagger(w, a, 0x0049D372);
            ++a.sub;
            return;
        }
        nextPhase(0x0049D2AD);
    }
    BossDraw(w, a, b);
    ++a.anim.counter[0];
}

// 0x0049D4B0: second-phase damage; at 0 hp the boss dies (1500 points)
void BossHits2(World::Impl& w, Actor22Task& a, BossState& b) {
    const int s = a.sub;
    if (!(s == 3 || s == 5 || s == 7 || s == 9 || s == 10)) return;
    if (!(a.flags34 & 8) || (a.flags34 & 0x40000000)) return;
    const int res = BossShots(w, a, b);
    // TOD: the original dies only at hp < 1 (0x0049D4F8): Zeal (hp 90, 40 per word; 35 with two players) takes three kills (90 -> 50 -> 10 -> -30)
    if (a.hp < 1) {
        w.bossActive = 0;  // 0x009CA0EA
        const int p = res == 2 ? (w.Rand(0x0049D51F) & 1) : res;
        if (p >= 0) w.AddScore(p, 0x5DC);
        if (w.cfg.portTyping) w.TypingController(std::clamp(p,0,1)).addBasePoints(500);
        BossRecords(w);  // 0x00425F40: boss-mode (game type 3) records (world_modes_boss.cpp)
        const int r = w.Rand(0x0049D542) & 1;
        w.AnimBlendTo(a, w.exe.S16(0x0058AAF4 + static_cast<uint32_t>(r) * 2), 0, 3);
        if (a.variant == 1) w.Sound(0x2818A9);
        else if (a.variant == 2) w.Sound(0x2D23A9);
        a.behaviour = 3;
        a.flags34 |= 0x40000100;
        a.sub = 0;
        BossDraw(w, a, b);
        ++a.anim.counter[0];
        return;
    }
    Stagger(w, a, 0x0049D5C3);
    ++a.sub;
    b.level -= 2;
}

// 0x0049D770 (variants 1 / 2): both skeletons; the second object's motion by the path speed (rank, phase)
void BossDraw(World::Impl& w, Actor22Task& a, BossState& b) {
    w.AnimDraw(a);
    w.EnemyShadow(a);
    EnemyTask& s = *a.second;
    const Mat4 n1 = (a.anim.nodes[1].world * w.cam.view) * w.cam.inverse;
    s.pos[0] = n1.m[12];
    s.pos[1] = n1.m[13];
    s.pos[2] = n1.m[14];
    mx::MatrixToAngles(n1, &s.rot[0], &s.rot[1], &s.rot[2]);  // 0x004019E0
    w.AnimDraw(s);
    w.EnemyShadow(s);
    if (a.hp < 1) return;
    if (w.typingReferenceActive) SourceBossRank(w);
    const float v = TypingJudgmentFirstPhaseStep();  // Tod_e has no rank x phase table (Hod2 0x00570D84)
    int idx;
    if (v > 2.5) idx = 4;
    else if (v > 2.0) idx = 3;
    else if (v > 1.5) idx = 2;
    else if (v > 1.0) idx = 1;
    else idx = 0;
    a.secondWant = idx;
    if (a.secondHave != a.secondWant) w.AnimSetMotion(s, w.exe.S16(0x0058AAF8 + static_cast<uint32_t>(idx) * 2));
    a.secondHave = a.secondWant;
    ++s.anim.counter[0];
}

// ---------------------------------------------------------------------------------------------------------------------
// Tasks
// ---------------------------------------------------------------------------------------------------------------------

// A 2D sprite of a world task (Spr_DrawSimple 0x0041C6D0 / Spr_Draw 0x0041C630; the retained list 0x0041C800 ->
// 0x0041C760 adds flags 0x700): alpha 1 unless given, blend -1
SpriteDef Sprite2D(int id, float x, float y, float depth, float sx, float sy, uint32_t flags, float alpha = 1.0f) {
    SpriteDef d;
    d.id = id;
    d.x = x;
    d.y = y;
    d.depth = depth;
    d.sx = sx;
    d.sy = sy;
    d.rot = 0;
    d.alpha = alpha;
    d.blend = -1;
    d.flags = flags;
    return d;
}

// 0x00435C80 (0x00435E50(x, y)): the boss health bar (0x009C8E10), 2D only; ends 120 frames after 0 or at -1
struct BarTask : WTask {
    float x = 0, y = 0;  // +0x34 / +0x38
    float cur = 0;       // +0x40
    float lag = 1.0f;    // +0x44
    int counter = 0;     // +0x48
};

void TaskBar(Task& t) {
    World::Impl& w = *CurrentWorld();
    BarTask& k = t.As<BarTask>();
    const float v = w.bossBar;
    if (v == -1.0f) {
        w.ts.KillCurrent();
        return;
    }
    if (v <= k.cur) {
        k.cur = v;
    } else {
        const float c = k.cur + (w.typingReferenceActive ? .01f : static_cast<float>(0.01));
        k.cur = c;
        if (v <= c) k.cur = v;
        k.lag = k.cur;
    }
    const float l = k.lag - (w.typingReferenceActive ? .001f : static_cast<float>(0.001));
    k.lag = l;
    if (l < k.cur) k.lag = k.cur;
    if (k.counter == 0 && v == 0.0f) k.counter = 1;
    if (k.counter != 0) {
        const int c = k.counter;
        k.counter = c + 1;
        if (c == 0x78) {
            w.ts.KillCurrent();
            return;
        }
        if ((c + 1) % 10 < 5) return;
    }
    // 0x0041C800(id, x, y, depth, sx, sy, 0, flags, layer 2): the lag, the difference, the current value, the frame
    const float sy = Bits(0x3F4CCCCD);
    if (w.typingReferenceActive) {
        // Source423600/4237C0: the smaller typing bar is eight pixels below
        // its supplied y. TypingSprite also makes its prepared texture resident.
        const auto bar = [&](int id, float x, float depth, float sx, uint32_t flags) {
            w.TypingSprite(id,x,k.y+8.0f,1,depth,flags,0x00423600);
            w.hudSprites.back().sx = sx;
            w.hudSprites.back().sy = sy;
        };
        bar(0xCA,k.x-(1.0f-2.0f*k.lag)*86.4f,Bits(0x3C185F07),(1.0f-k.lag)*10.8f,0x29);
        bar(0xCB,k.x-(1.0f-2.0f*k.cur)*86.4f,Bits(0x3C16BB99),(k.lag-k.cur)*10.8f,0x29);
        bar(0xC9,k.x-86.4f,Bits(0x3C15182B),k.cur*10.8f,0x29);
        bar(0xCC,k.x,Bits(0x3C1A0275),.72f,0xA);
        return;
    }
    auto bar = [&](int id, float x, float depth, float sx, uint32_t flags) {
        w.hudSprites.push_back(Sprite2D(id, x, k.y, depth, sx, sy, flags | 0x700));
    };
    bar(0xB6, k.x - (1.0f - (k.lag + k.lag)) * 144.0f, Bits(0x3F804189), (1.0f - k.lag) * 18.0f, 0x29);  // 0x004C4380 / 0x005308E8 / 0x0055D178
    bar(0xB7, k.x - (1.0f - (k.cur + k.cur)) * 144.0f, Bits(0x3F8020C5), (k.lag - k.cur) * 18.0f, 0x29);
    bar(0xB5, k.x - 144.0f, 1.0f, k.cur * 18.0f, 0x29);
    w.hudSprites.push_back(Sprite2D(0xB8, k.x, k.y, Bits(0x3F80624E), Bits(0x3F99999A), sy, 10 | 0x700));
}

// 0x00491700: dust ring (model 0x17C8) scaled / faded by camera path 0x147, 80 frames
struct RingTask : WTask {
    float pos[3] = {};  // +0x40
    int yaw = 0;        // +0x68
    int t = 1;          // +0x1320
};

void TaskRing(Task& t) {
    World::Impl& w = *CurrentWorld();
    RingTask& k = t.As<RingTask>();
    Mat4 m = Mat4::Identity();
    mx::Translate(m, k.pos[0], k.pos[1], k.pos[2]);
    k.yaw += 8;
    mx::RotY(m, k.yaw);
    float s[3] = {}, tg[3] = {};
    int roll = 0;
    w.cameraBank.Evaluate(0x147, static_cast<float>(k.t), s, tg, &roll, false);
    mx::Scale(m, s[0], s[1], s[2]);
    w.Draw(0x187C, m, 8, 1.0f - tg[0]);  // 0x004185A0
    if (0x50 < ++k.t) w.ts.KillCurrent();
}

// 0x0049DEA0: models 0x94 + n at a point for 15 frames
struct FlashTask : WTask {
    float pos[3] = {};  // +0x40
    int n = 0;          // +0x1320
};

void TaskFlash(Task& t) {
    World::Impl& w = *CurrentWorld();
    FlashTask& k = t.As<FlashTask>();
    Mat4 m = Mat4::Identity();
    mx::Translate(m, k.pos[0], k.pos[1], k.pos[2]);
    w.Draw(k.n + 0x94, m);
    if (0xE < ++k.n) w.ts.KillCurrent();
}

// 0x00435E90 (0x00435EE0(id, count, interval)): the sound again every `interval` frames, count - 1 more times
struct RepeatTask : WTask {
    uint32_t id = 0;     // +0x34
    int16_t left = 0;    // +0x38
    int16_t interval = 0;  // +0x3A
    int16_t timer = 1;   // +0x3C
};

void TaskRepeat(Task& t) {
    World::Impl& w = *CurrentWorld();
    RepeatTask& k = t.As<RepeatTask>();
    if (k.left != 0 && !w.runner->skipping && w.skip2230 == 0) {
        if (k.timer == k.interval) {
            k.timer = 0;
            w.Sound(k.id);
            --k.left;
        }
        ++k.timer;
        return;
    }
    w.ts.KillCurrent();
}

// 0x00437AC0 (0x00437A70(record 0x0058ADC0)): the boss name card: waits for event flag rec+0; then for rec s16 2
// ticks the camera position / target follow path rec s16 1 (camera hold 0x009CA094) while 8 letters (models 0x7ED /
// 0x7EE, rec s16 3 for letter 6) turn in and fly off; from tick 0x50 the two title sprites of the record fade in
struct CardTask : WTask {
    uint32_t rec = 0;    // +0x130C
    int state = 0;       // c+0x00
    int tick = 0;        // c+0x04
    float l[8][5] = {};  // c+0x08 letters {x, y, z, angle (int), scale}
    int ang[8] = {};
    int model[8] = {};   // c+0xA8
    float savedPos[3] = {}, savedTarget[3] = {};  // c+0xC8 / c+0xD4
};

void TaskCard(Task& t) {
    World::Impl& w = *CurrentWorld();
    CardTask& k = t.As<CardTask>();
    const ExeImage& exe = w.exe;
    const uint32_t r = k.rec;  // Tod_e name-card record (0x0058ADC0, 0x005B32F8 ...): s16 flag, camera, end tick, model; floats at +8..
    const int cover = 0x81E;   // the letter models (Hod2 0x7ED / 0x7EE)
    const int page = 0x81F;
    const auto integer = [&](uint32_t offset) {
        const int v = exe.S16(r + offset);
        return v;
    };
    const auto scalar = [&](uint32_t offset) { return F32(exe, r + offset); };
    CameraContext& c0 = w.runner->camera.ctx[0];
    auto camFromPath = [&] {  // Cam_Evaluate 0x004041E0 -> 0x009A60C0 / 0x009A60D8
        int roll = 0;
        w.cameraBank.Evaluate(integer(2), static_cast<float>(k.tick), c0.pos, c0.target, &roll, false);
    };
    auto drawLetter = [&](int i) {
        Mat4 m = Mat4::Identity();  // view space (0x004A9E10 on the model-view stack)
        mx::Translate(m, k.l[i][0], k.l[i][1], k.l[i][2]);
        mx::RotY(m, k.ang[i]);
        const float s = k.l[i][4];
        mx::Scale(m, s, s, s);
        w.Draw(k.model[i], m, 8, -1.0f, false, -1, true);
    };
    bool common = true;
    if (k.state == 0) {
        k.state = 999;  // 0x0041D5D0(0x7ED / 0x7EE): model load requests (not resident in stage 5)
        if (w.residency) {
            w.resQueue.push_back({0x50,uint32_t(cover)});
            w.resQueue.push_back({0x50,uint32_t(page)});
            w.resQueue.push_back({0x50,uint32_t(integer(6))});
        }
    }
    if (k.state == 999) {
        if (w.runner->flags[integer(0) & 0xFF] != 0) k.state = 1;
    } else if (k.state == 1) {
        w.runner->camera.forceState6 = true;  // 0x009CA094
        memcpy(k.savedPos, c0.pos, 12);
        memcpy(k.savedTarget, c0.target, 12);
        k.tick = 1;
        for (int i = 0; i < 8; ++i) {
            k.l[i][0] = scalar(8);
            k.l[i][1] = scalar(0xC);
            k.l[i][2] = scalar(0x10) - static_cast<float>(i) * 0.01f;
            k.ang[i] = 0;
            k.l[i][4] = Bits(0x3CF5C28F);
            k.model[i] = i == 0 ? cover : (i == 6 ? integer(6) : page);
        }
        ++k.state;
    } else if (k.state == 2 && k.tick != 0x50) {
        camFromPath();
        for (int i = 0; i < 8; ++i) {
            if (i < 6 && i * 5 + 0xF <= k.tick) {
                k.ang[i] -= i == 0 ? 0x300 : 0x200;
                if (k.ang[i] < -0x7FFF) k.ang[i] = -0x8000;
                if (k.ang[i] == -0x4200) k.l[i][2] = scalar(0x10) - static_cast<float>(8 - i) * 0.01f;
            }
            w.PageBend(k.ang[i]);  // 0x004759C0: page model 0x7EE bent by this letter's angle
            drawLetter(i);
        }
    } else if (k.state == 2 || k.state == 3) {
        k.state = 3;
        if (k.tick == integer(4)) {
            w.letterbox = 1;
            w.runner->camera.forceState6 = false;
            memcpy(c0.pos, k.savedPos, 12);
            memcpy(c0.target, k.savedTarget, 12);
            w.modelEdits.erase(page);  // 0x0041D610(0x7ED / 0x7EE): the models are released (a reload is unbent)
            w.ts.KillCurrent();
            return;
        }
        camFromPath();
        for (int i = 0; i < 8; ++i) {
            float* p = k.l[i];
            if (i == 6) {
                if (p[4] < 0.06f) {
                    const float s = p[4] + 0.001f;
                    p[4] = s;
                    if (s <= 0.06f) {
                        p[0] = (scalar(0x14) - scalar(8)) * 0.033333335f + p[0];
                        p[1] = (scalar(0x18) - scalar(0xC)) * 0.033333335f + p[1];
                    } else {
                        p[4] = 0.06f;
                        p[0] = scalar(0x14);
                        p[1] = scalar(0x18);
                    }
                }
            } else {
                const float s = p[4] - 0.005f;
                p[4] = s;
                if (s <= 0.0f) p[4] = 0.0f;
            }
            drawLetter(i);
        }
    }
    if (common && 1 < k.state && k.state < 4 && 0x4F < k.tick) {  // 0x00437E4D: Spr_Draw 0x0041C630 x 2
        float a = static_cast<float>(k.tick - 0x50) * 0.016666668f;
        if (1.0f <= a) a = 1.0f;
        for (uint32_t o : { 0x20u, 0x30u })
            w.hudSprites.push_back(Sprite2D(static_cast<int>(exe.U32(r + o)), F32(exe, r + o + 4), F32(exe, r + o + 8), F32(exe, r + o + 0xC), 1.0f, 1.0f, 0, a));
    }
    ++k.tick;
}

// ---------------------------------------------------------------------------------------------------------------------
// The mount (actor 0x23)
// ---------------------------------------------------------------------------------------------------------------------

void MountDraw(World::Impl& w, MountTask& m) {  // 0x004916D0
    w.AnimDraw(m);
    w.EnemyShadow(m);
}

void SoundV(World::Impl& w, const EnemyTask& e, uint32_t v0, uint32_t v1) {
    if (e.variant == 0) w.Sound(v0);
    else if (e.variant == 1) w.Sound(v1);
}

void Shake(World::Impl& w) {
    if (w.shakeTimer == 0) w.shakeTimer = 0x18;
}

// 0x00491420: shots on the mount: pushed back (first phase, walking), 10 points, sparks (0x00407BC0 0x5A / 0x5C),
// one point of damage relayed to the rider (+0x132C) per hit
void MountShots(World::Impl& w, MountTask& m, Actor22Task* rider) {
    if (!(m.flags34 & 8)) return;
    const int gt = w.runner->cfg.gameType;
    // Tod_e 0x0048AB30 has no rank push-back (Hod2's 0x0057041C[rank] table is gone)
    float dmg = 0.0f;
    for (int p = 0; p < 2; ++p) {
        int node = m.hitNode[p];
        // PC48AB54 maps the typing head hit onto the mount's armored node9.
        if (w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2 && node == 2) node = 9;
        if (node != 0) {
            if (gt == 2) {
                if (!(w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2)) --m.hp;
            } else {
                w.AddScore(p, 10);
                if (m.behaviour == 1 && rider) {
                    ++Boss(*rider).mountHits;
                    dmg = dmg + 1.0f;
                }
            }
            const EnemyNode& n = m.anim.nodes[node & 31];
            const float hp[3] = { n.hit[0], n.hit[1], n.hit[2] + n.radius };
            float pt[3];
            mx::Transform(w.cam.inverse, hp, pt);
            switch (node) {
            case 1: case 2: case 3: case 4: case 6: case 7: case 9: case 0xB: case 0xE:
                w.SpawnEffectScaled(pt, 0x5A, p);
                w.Sound(0x1216A9);
                break;
            default:
                w.SpawnEffectScaled(pt, 0x5C, p);
                w.Sound(0x1316A9);
                break;
            }
        }
        m.hitNode[p] = 0;
        const uint32_t bit = 1u << (p + 1);
        m.anim.nodes[node & 31].flags &= ~bit & ~8u;
        m.flags34 &= ~bit;
    }
    if (gt != 2 && rider) Boss(*rider).damage += static_cast<int>(dmg);
    if (w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2) {
        // PC 0x48AC89: a word interrupts the charge, without taking HP.
        if (m.flags34 & 0x1000u) m.flags34 &= ~0x1000u;
        else m.sub = 6;
    }
}

void TaskMount(Task& t);

// 0x0048FEB0: the mount's entrance (camera 0x2F)
void MountBeh0(World::Impl& w, MountTask& m) {
    const CameraDirector& c = w.runner->camera;
    switch (m.sub) {
    case 0:
        if (w.runner->cfg.gameType == 3) {  // boss mode: no entrance, standing at once (sub-state 4)
            w.AnimSetMotion(m, 0x3B8);
            m.pos[0] = Bits(0xC482599A);
            m.pos[1] = w.ground;
            m.pos[2] = Bits(0xC3EDD99A);
            m.rot[1] = 0xC6DD;
            m.rot[2] = 0;
            m.rot[0] = 0;
            m.sub = 4;
            MountDraw(w, m);
            ++m.anim.counter[0];
            return;
        }
        if (c.camId == (w.typingReferenceActive ? 0x3F : 0x2F) && c.tick < 0x203) return;
        m.pos[0] = Bits(0xC484A000);
        m.pos[1] = w.ground;
        m.pos[2] = Bits(0xC3EE0000);
        m.rot[1] = 0xC6DD;
        m.rot[2] = 0;
        m.rot[0] = 0;
        ++m.sub;
        [[fallthrough]];
    case 1:
        if (c.camId == (w.typingReferenceActive ? 0x3F : 0x2F) && 600 < c.tick) {
            w.AnimBlendTo(m, 0x3B1, 0, 2);
            ++m.sub;
        }
        break;
    case 2:
        if (m.anim.tick[0] == 0x32) SoundV(w, m, 0x18A9, 0x2423A9);
        if (m.anim.tick[0] == 0x46) {
            RingTask* r = w.NewTask<RingTask>(TaskRing, 0x00491700);
            memcpy(r->pos, m.pos, 12);
            r->t = 1;
            w.shakeTimer = 0x30;
            w.Sound(0x2316A9);
            w.Sound(0x2B16A9);
        }
        if (m.anim.tick[0] == w.MotionTicks(m.anim.motion[0]) - 0x19) {
            w.AnimBlendTo(m, 0x3B9, 0, 5);
            w.Sound(0x417A9);
            ++m.sub;
        }
        break;
    case 3:
        if (c.camId == (w.typingReferenceActive ? 0x3F : 0x2F) && c.tick == static_cast<int32_t>(w.exe.U32(0x0059329C))) {
            w.AnimSetMotion(m, 0x3B8);
            m.pos[0] = Bits(0xC482599A);
            m.pos[1] = w.ground;
            m.pos[2] = Bits(0xC3EDD99A);
            ++m.sub;
        }
        break;
    case 4:
        if (m.rider && m.rider->behaviour == 1) {
            m.f13C0[0] = m.pos[0] - 5e+01f;
            m.f13C0[1] = m.pos[1];
            m.f13C0[2] = m.pos[2];
            ++m.behaviour;
            m.sub = 0;
        }
        break;
    default:
        break;
    }
    MountDraw(w, m);
    ++m.anim.counter[0];
}

// 0x00490150: walk at the players, attack in range (0x005703E0 rows {motion, hit tick, range, sound tick, kind}),
// back off, stagger with the rider; down when the rider's hp reaches the mount's (90)
void MountBeh1(World::Impl& w, MountTask& m, Actor22Task* rider) {
    const ExeImage& exe = w.exe;
    const float dz = m.pos[2] - w.playerPos[2], dx = m.pos[0] - w.playerPos[0];
    const float d = std::sqrt(dz * dz + dx * dx);
    if (rider) Boss(*rider).dist = d;
    MountShots(w, m, rider);
    if (rider && rider->hp <= m.hp) {
        --w.liveEnemies;
        w.AnimBlendTo(m, 0x3B5, 0, 3);
        ++m.behaviour;
        m.sub = 0;
        MountDraw(w, m);
        ++m.anim.counter[0];
        m.flags34 &= ~8u;
        w.RegisterTarget(&m);
        w.SyncLock(m);  // the camera reads +0x100 directly (no 0x00409B70 lift this frame)
        return;
    }
    const uint32_t ph = static_cast<uint32_t>(m.phase) * 2;
    if (rider && (rider->flags34 & 0x40000000) && !(m.flags34 & 0x40000000)) {
        m.flags34 |= 0x40000000;
        w.AnimBlendTo(m, exe.S16(0x00513D18 + ph), 0, 3);
        m.saved1350 = m.sub;
        m.sub = 6;
    }
    auto row = [&] { return static_cast<uint32_t>(m.phase + m.attack131A * 2) * 12; };
    auto hitPlayers = [&](int kind) {  // Player_TakeHit 0x00415300 for the players in game
        if (w.playersInGame == 0) w.PlayerTakeHit(0, 1, kind);
        else if (w.playersInGame == 1) w.PlayerTakeHit(1, 1, kind);
        else if (w.playersInGame == 2) {
            w.PlayerTakeHit(0, 1, kind);
            w.PlayerTakeHit(1, 1, kind);
        }
    };
    if (static const bool atk = std::getenv("TOD_ATKLOG") != nullptr; atk && w.frame % 10 == 0)
            std::fprintf(stderr, "mount f%d x=%.3f z=%.3f d=%.3f rot=%d motion=%x tick=%d sub=%d\n", int(w.frame), m.pos[0], m.pos[2], d, int(m.rot[1]), int(m.anim.motion[0]), int(m.anim.tick[0]), int(m.sub));
    const int tick = m.anim.tick[0], mo = m.anim.motion[0];
    switch (m.sub) {
    case 0:
        m.attack131A = static_cast<int8_t>(w.Rand(0x0049025F) & 1);
        w.AnimBlendTo(m, exe.S16(0x00513D04 + ph), 0, 5);
        ++m.sub;
        [[fallthrough]];
    case 1: {
        m.rot[1] = FaceYaw(m.pos[0], m.pos[2], w.playerPos[0], w.playerPos[2]);
        if (w.typingReferenceActive) {
            // Source48981E/489848 adds this typing-specific approach to the
            // animation's movement. The original uses double coefficients.
            Mat4 frame=Mat4::Identity();
            mx::RotY(frame,m.rot[1]+0x8000);
            const float forward[3]={0,0,-1}; float direction[3];
            mx::Transform(frame,forward,direction);
            const double speed=double(5-SourceBossRank(w))*.005+.1;
            m.pos[0]=float(double(direction[0])*speed+double(m.pos[0]));
            m.pos[2]=float(double(direction[2])*speed+double(m.pos[2]));
        }
        const int t2 = m.anim.tick[0], m2 = m.anim.motion[0];
        if ((m2 == 0x3BE && (t2 == 0x37 || t2 == 0x81 || t2 == 0xCF || t2 == 0x11A)) ||
            (m2 == 0x3BF && (t2 == 0x2D || t2 == 0x67 || t2 == 0xA7 || t2 == 0xE1))) {
            Shake(w);
            SoundV(w, m, 0x218A9, 0x2523A9);
        }
        const uint32_t e = row();
        if (F32(exe, 0x00513D24 + e) < d || (m.flags34 & 0x40000000)) break;
        w.AnimBlendTo(m, exe.S16(0x00513D20 + e), 0, 5);
        Shake(w);
        SoundV(w, m, 0x218A9, 0x2523A9);
        ++m.sub;
        m.flags34 |= 0x10000000;
        break;
    }
    case 2: {
        const uint32_t e = row();
        if (tick == exe.S16(0x00513D28 + e) && !(m.flags34 & 0x40000000)) SoundV(w, m, 0x18A9, 0x2423A9);
        if (tick == exe.S16(0x00513D22 + e) && !(m.flags34 & 0x40000000)) {
            if (rider) ++Boss(*rider).attack1360;
            uint8_t kb = 0;
            exe.Read(0x00513D2A + e, &kb, 1);
            hitPlayers(static_cast<int8_t>(kb));
        }
        if (m.anim.ended) {
            m.flags34 &= ~0x10000000u;
            w.AnimBlendTo(m, exe.S16(0x00513D0C + ph), exe.S16(0x00513D54 + ph), 5);
            ++m.sub;
        }
        break;
    }
    case 3:
        if (w.typingReferenceActive) {
            // Todus.exe 0x48A810..0x48A878: the retreat adds 0.1 * the unit vector (0,0,-1) rotated by rot + 0x8000 (the same transform as the
            // approach in case 1, scale 0.1 instead of (5 - rank) * 0.005 + 0.1) to x and z every frame.
            Mat4 frame=Mat4::Identity();
            mx::RotY(frame,m.rot[1]+0x8000);
            const float forward[3]={0,0,-1}; float direction[3];
            mx::Transform(frame,forward,direction);
            m.pos[0]=float(double(direction[0])*0.1+double(m.pos[0]));
            m.pos[2]=float(double(direction[2])*0.1+double(m.pos[2]));
        }
        if ((mo == 0x3BB && (tick == 0x4B || tick == 0xA6)) || (mo == 0x3BC && (tick == 0x3C || tick == 0x84))) {
            Shake(w);
            SoundV(w, m, 0x418A9, 0x2723A9);
        }
        if (7e+01f <= d && !(m.flags34 & 0x40000000)) {
            w.AnimBlendTo(m, exe.S16(0x00513D10 + ph), 0, 5);
            w.Sound(0x417A9);
            ++m.sub;
        }
        break;
    case 4:
        if (mo == 0x3B9) {
            if (tick == 0x72) ++m.sub;
        } else if (mo == 0x3BA && tick == 0x5B) {
            ++m.sub;
        }
        break;
    case 5:
        if (w.playersInGame < 0) break;
        m.attack131A = static_cast<int8_t>(w.Rand(0x0049064E) & 1);
        if (rider && Boss(*rider).phase == 1) m.phase = 1;  // 0x004913F0
        w.AnimBlendTo(m, exe.S16(0x00513D04 + static_cast<uint32_t>(m.phase) * 2),
                      exe.S16(0x00513D50 + static_cast<uint32_t>(m.phase) * 2), 0xF);
        m.sub = 1;
        break;
    case 6: {
        const int a = exe.S16(0x00513D18 + ph), b2 = exe.S16(0x00513D1C + ph);
        if (mo == a) {
            if ((mo == 0x3B3 && (tick == 0x39 || tick == 0x5A)) || (mo == 0x3B4 && (tick == 0x2F || tick == 0x48))) {
                Shake(w);
                SoundV(w, m, 0x418A9, 0x2723A9);
            }
        }
        if (mo == b2) {
            if ((mo == 0x3B6 && (tick == 0xF || tick == 0x1E || tick == 0x28)) ||
                (mo == 0x3B7 && (tick == 0xD || tick == 0x18 || tick == 0x1E)))
                w.Sound(0x3C16A9);
        }
        if (mo == a && tick == w.MotionTicks(mo) - 1) w.AnimBlendTo(m, b2, 0, 5);
        if (m.anim.motion[0] != b2 || m.anim.tick[0] != w.MotionTicks(m.anim.motion[0]) - 1) break;
        const uint32_t f = m.flags34;
        m.flags34 = f & ~0x40000000u;
        switch (m.saved1350) {
        case 1:
            if (w.typingReferenceActive) {
                // PC489DCE: a completed phrase makes the mount retreat even
                // when interrupted during its approach, before the next word.
                m.flags34 = f & 0xAFFFFFFFu;
                w.AnimBlendTo(m, exe.S16(0x00513D0C + ph), exe.S16(0x00513D58 + ph), 0x14);
                m.sub = 3;
                break;
            }
            [[fallthrough]];
        case 5:
            w.AnimBlendTo(m, exe.S16(0x00513D00 + static_cast<uint32_t>(m.phase + m.saved1350 * 2) * 2), 0, 5);
            m.sub = static_cast<int16_t>(m.saved1350);
            break;
        case 2: case 3:
            m.flags34 = f & 0xAFFFFFFFu;
            w.AnimBlendTo(m, exe.S16(0x00513D0C + ph), exe.S16(0x00513D58 + ph), 0x14);
            m.sub = 3;
            break;
        case 4:
            w.AnimBlendTo(m, exe.S16(0x00513D04 + ph), 0, 5);
            m.sub = 1;
            break;
        default:
            break;
        }
        break;
    }
    default:
        break;
    }
    if (m.variant == 0) {
        if (m.pos[0] < -1.04e+03f) m.pos[0] = Bits(0xC4820000);
        if (-462.0f < m.pos[2]) m.pos[2] = Bits(0xC3E70000);
        if (m.pos[2] < -5e+02f) m.pos[2] = Bits(0xC3FA0000);
    } else if (m.variant == 1) {
        if (m.pos[0] < 5.5e+02f) m.pos[0] = Bits(0x44098000);  // stage 5
        if (6.1e+02f < m.pos[0]) m.pos[0] = Bits(0x44188000);
        if (m.pos[2] < -1.2e+03f) m.pos[2] = Bits(0xC4960000);
    }
    MountDraw(w, m);
    ++m.anim.counter[0];
    m.flags34 &= ~8u;
    ViewPos(w, m, 6.0f);
}

// 0x00490B00: falls; at the motion end out of the counts, lock-on and actor slot; then lying
void MountBeh2(World::Impl& w, MountTask& m, Actor22Task* rider) {
    if (w.runner->cfg.gameType != 2) MountShots(w, m, rider);
    MountDraw(w, m);
    if (m.anim.tick[0] == 0x68) {
        w.shakeTimer = 0x18;
        w.Sound(0x2216A9);
    }
    if (m.anim.tick[0] == w.MotionTicks(m.anim.motion[0])) {
        --w.attackers;
        ReleaseSlots(w, m);
        m.sub = 0;
        ++m.behaviour;
        m.flags34 |= 0x8000;
        return;
    }
    ++m.anim.counter[0];
    if (w.runner->cfg.gameType != 2) {
        mx::Transform(w.cam.view, m.body, m.viewPos);
        m.flags34 &= ~8u;
        w.RegisterTarget(&m);
    }
}

// 0x00490C50: lying until camera P s16 6 reaches tick P s16 8
void MountBeh3(World::Impl& w, MountTask& m, Actor22Task* rider) {
    const CameraDirector& c = w.runner->camera;
    if (CameraIs(c.camId, m.record.ParamS16(6)) && m.record.ParamS16(8) <= c.tick) {
        w.EnemyDestroy(m);  // 0x00409CC0
        return;
    }
    MountDraw(w, m);
    if (m.sub == 0 && w.runner->cfg.gameType != 2 && rider && rider->behaviour == 3 && rider->sub == 2) {
        if (-1091.0f < m.pos[0]) m.pos[0] = Bits(0xC4886000);
        ++m.sub;
    }
}

// 0x00490D00 (mount variant 1, stage 5): placed after camera 0xCE tick 0xB4; at camera tick 0x00593520 a 700-frame
// wait, the roar motion 0x38E, then idle 0x38D; the fight when the rider's behaviour is 1
void MountBeh0V1(World::Impl& w, MountTask& m) {
    const CameraDirector& c = w.runner->camera;
    switch (m.sub) {
    case 0:
        if (c.camId == (w.typingReferenceActive ? 0xE0 : 0xCE) && c.tick < 0xB4) return;
        m.pos[0] = Bits(0x44120000);
        m.pos[1] = Bits(0xC28DCCCD);
        m.pos[2] = Bits(0xC4924000);
        m.rot[1] = 0x8000;
        m.rot[2] = 0;
        m.rot[0] = 0;
        ++m.sub;
        [[fallthrough]];
    case 1:
        if (c.tick == static_cast<int32_t>(w.exe.U32(0x00593520))) {
            ++m.sub;
            m.count1330 = 0;
        }
        break;
    case 2:
        if (++m.count1330 == 700) {
            w.AnimBlendTo(m, 0x3B9, 0, 2);
            w.Sound(0x417A9);
        }
        if (m.anim.motion[0] == 0x3B9 && m.anim.tick[0] == w.MotionTicks(0x3B9) - 1) {
            w.AnimBlendTo(m, 0x3B8, 0, 10);
            ++m.sub;
        }
        break;
    case 3:
        if (m.rider && m.rider->behaviour == 1) {
            m.f13C0[0] = m.pos[0] - 5e+01f;
            m.f13C0[1] = m.pos[1];
            m.f13C0[2] = m.pos[2];
            ++m.behaviour;
            m.sub = 0;
        }
        break;
    default:
        break;
    }
    MountDraw(w, m);
    ++m.anim.counter[0];
}

// 0x00490EB0 (mount variant 2, training lesson 4): placed at (0x0057045C[difficulty], 23, -1839) facing 0x4000; when
// the lesson runs (flag 0xF1) the health bar and the start motion 0x005703D0, then the charge (behaviour 1)
void MountBeh0V2(World::Impl& w, MountTask& m) {
    const ExeImage& exe = w.exe;
    const uint32_t ph = static_cast<uint32_t>(m.phase) * 2;
    if (m.sub == 0) {
        m.pos[0] = 35.0f;  // the lesson mount's x (Hod2's per-difficulty table 0x0057045C has no Tod_e counterpart)
        m.pos[1] = Bits(0x41B80000);
        m.pos[2] = Bits(0xC4E5E000);
        m.rot[1] = 0x4000;
        m.rot[2] = 0;
        m.rot[0] = 0;
        ++m.sub;
    } else if (m.sub != 1) {
        if (m.sub != 2) {
            MountDraw(w, m);
            ++m.anim.counter[0];
            return;
        }
    }
    if (m.sub == 1) {
        if (w.runner->flags[0xF1] == 0) {
            MountDraw(w, m);
            return;
        }
        if (w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2) {
            w.rank = 2;
            w.typing.setWordLimits(1500,100); // PC 0x48A58F -> 0x4B2830.
            w.TypingWords(-1,100);
            m.typingFlags = 0x30004402u;
        } else w.SpawnBossBar(320.0f, 35.0f);  // 0x00435E50
        w.AnimSetMotion(m, exe.S16(0x00513D10 + ph));  // 0x00411930
        ++m.sub;
    }
    if (m.anim.motion[0] == exe.S16(0x00513D10 + ph) && w.MotionTicks(m.anim.motion[0]) - 1 <= m.anim.tick[0]) {
        w.AnimBlendTo(m, exe.S16(0x00513D04 + ph), exe.S16(0x00513D50 + ph), 0xF);
        ++m.behaviour;
        m.sub = 0;
    }
    MountDraw(w, m);
    ++m.anim.counter[0];
}

// PC 0x48A670: Speed2 keeps the mount alive. A word makes it stagger;
// a low grade takes its real attack path and the accepted hit ends the course.
void MountDrill(World::Impl& w,MountTask& m) {
    if (w.runner->flags[0xF2]) { MountDraw(w,m); return; }
    MountShots(w,m,nullptr);
    const ExeImage& exe=w.exe;
    const uint32_t ph=static_cast<uint32_t>(m.phase)*2;
    const auto row=[&] {return static_cast<uint32_t>(m.phase+m.attack131A*2)*12;};
    const auto attack=[&] {
        w.AnimBlendTo(m,exe.S16(0x00513D20+row()),0,5);
        w.Sound(0x218A9);Shake(w);
        m.flags34|=0x10000000u;
        m.sub=2;
    };
    switch(m.sub) {
    case 0:
        m.attack131A=static_cast<int8_t>(w.Rand(0x0048A702)&1);
        w.AnimBlendTo(m,exe.S16(0x00513D10+ph),0,5);
        m.typingFlags&=~0x400u;
        w.TypingAttackTimer(2);
        m.sub=1;
        [[fallthrough]];
    case 1:
        m.rot[1]=FaceYaw(m.pos[0],m.pos[2],w.playerPos[0],w.playerPos[2]);
        if(w.typingAttackDelay==0)attack();
        break;
    case 2: {
        const uint32_t e=row();const int tick=m.anim.tick[0];
        if(tick==exe.S16(0x00513D28+e)&&!(m.flags34&0x40000000u))w.Sound(0x18A9);
        if(tick==exe.S16(0x00513D22+e)&&!(m.flags34&0x40000000u)) {
            uint8_t kind=0;exe.Read(0x00513D2A+e,&kind,1);
            w.PlayerTakeHit(w.typingPlayer,1,static_cast<int8_t>(kind));
        }
        if(m.anim.ended) {
            m.flags34&=~0x10000000u;
            w.AnimBlendTo(m,exe.S16(0x00513D14+ph),exe.S16(0x00513D54+ph),5);
            m.sub=3;
        }
        break;
    }
    case 6: {
        m.typingFlags|=0x400u;
        const int hits=++w.player[w.typingPlayer].hits;
        w.rank=hits<=3?2:hits<=6?3:std::min(15,hits/5+3);
        const auto& grades=w.typingDrillGame.rankCounts;
        if(grades[2]||grades[3]||grades[4]) {attack();break;}
        const int selector=hits<5?100:hits<35?(hits/5+1)*100:(hits/5)*100;
        w.TypingWords(-1,selector);
        w.AnimBlendTo(m,(w.frame&1)?0x3B4:0x3B3,0,3); // source motions 947/948 = Tod ids 0x3B3/0x3B4.
        m.sub=7;
        break;
    }
    case 7:
        if(m.anim.tick[0]>=w.MotionTicks(m.anim.motion[0])-1) {
            m.typingFlags&=~0x400u;
            w.AnimBlendTo(m,(w.frame&1)?0x3BA:0x3B9,0,5); // Tod ids 953/954.
            m.sub=1;w.TypingAttackTimer(2);
        }
        break;
    default:break;
    }
    m.pos[0]=std::clamp(m.pos[0],32.0f,38.0f);
    m.pos[2]=std::clamp(m.pos[2],-1842.0f,-1836.0f);
    MountDraw(w,m);++m.anim.counter[0];
    m.flags34&=~8u;
    ViewPos(w,m,6.0f);
}

// 0x00490FD0 (mount variant 2): the charge at the players; shots take its hp (0x00491420, game type 2), the health bar
// 0x009C8E10; the attack row (0x005703E0, by phase and the random attack) in range; down at hp 0
void MountBeh1V2(World::Impl& w, MountTask& m) {
    if(w.cfg.portTyping && w.cfg.eventMode==7 && w.cfg.gameType==2) { MountDrill(w,m); return; }
    const ExeImage& exe = w.exe;
    const float dz = m.pos[2] - w.playerPos[2], dx = m.pos[0] - w.playerPos[0];
    if (w.runner->flags[0xF2] != 0) {
        MountDraw(w, m);
        return;
    }
    MountShots(w, m, nullptr);
    if (m.hp < 1) {
        --w.liveEnemies;
        w.bossBar = 0.0f;
        w.AnimBlendTo(m, 0x3B5, 0, 3);
        ++m.behaviour;
        m.sub = 0;
        MountDraw(w, m);
        ++m.anim.counter[0];
        return;
    }
    const uint32_t ph = static_cast<uint32_t>(m.phase) * 2;
    auto row = [&] { return static_cast<uint32_t>(m.phase + m.attack131A * 2) * 12; };
    bool next = false;
    auto approach = [&] {  // LAB_004911D9
        m.rot[1] = FaceYaw(m.pos[0], m.pos[2], w.playerPos[0], w.playerPos[2]);  // 0x0049DE60
        const int t2 = m.anim.tick[0];
        if (t2 == 0x37 || t2 == 0x81 || t2 == 0xCF || t2 == 0x11A) {
            Shake(w);
            w.Sound(0x218A9);
        }
        const uint32_t e = row();
        if (F32(exe, 0x00513D24 + e) < std::sqrt(dz * dz + dx * dx)) return;
        w.AnimBlendTo(m, exe.S16(0x00513D20 + e), 0, 5);
        Shake(w);
        w.Sound(0x218A9);
        m.flags34 |= 0x10000000;
        next = true;
    };
    if (m.sub == 0) {
        m.attack131A = static_cast<int8_t>(w.Rand(0x004911A4) & 1);
        w.AnimBlendTo(m, exe.S16(0x00513D04 + ph), 0, 5);
        ++m.sub;
        approach();
    } else if (m.sub == 1) {
        approach();
    } else if (m.sub == 2) {
        const uint32_t e = row();
        const int tick = m.anim.tick[0];
        if (tick == exe.S16(0x00513D28 + e) && !(m.flags34 & 0x40000000)) w.Sound(0x18A9);
        if (tick == exe.S16(0x00513D22 + e) && !(m.flags34 & 0x40000000)) {
            uint8_t kb = 0;
            exe.Read(0x00513D2A + e, &kb, 1);
            const int kind = static_cast<int8_t>(kb);
            if (w.playersInGame == 0) w.PlayerTakeHit(0, 1, kind);
            else if (w.playersInGame == 1) w.PlayerTakeHit(1, 1, kind);
            else if (w.playersInGame == 2) {
                w.PlayerTakeHit(0, 1, kind);
                w.PlayerTakeHit(1, 1, kind);
            }
        }
        if (m.anim.ended) {
            m.flags34 &= ~0x10000000u;
            w.AnimBlendTo(m, exe.S16(0x00513D14 + ph), exe.S16(0x00513D54 + ph), 5);
            next = true;
        }
    }
    if (next) ++m.sub;
    if (m.hp != 0) w.bossBar = static_cast<float>(m.hp) / static_cast<float>(m.hpMax);
    MountDraw(w, m);
    ++m.anim.counter[0];
    m.flags34 &= ~8u;
    ViewPos(w, m, 6.0f);  // 0x00409B70
}

// 0x0048FE90
void TaskMount(Task& t) {
    World::Impl& w = *CurrentWorld();
    MountTask& m = t.As<MountTask>();
    if (m.lock) m.slot120 = static_cast<int8_t>(m.lock->slot);
    Actor22Task* rider = AliveTask(w, m.rider, m.riderSerial);
    switch (m.behaviour) {
    case 0:
        if (m.variant == 1) MountBeh0V1(w, m);  // 0x00597278[0] (stage 5)
        else if (m.variant == 2) MountBeh0V2(w, m);  // 0x00597288[0] (training lesson 4)
        else MountBeh0(w, m);
        break;
    case 1:
        if (m.variant == 2) MountBeh1V2(w, m);  // 0x00597288[1]
        else MountBeh1(w, m, rider);
        break;
    case 2: MountBeh2(w, m, rider); break;
    case 3: MountBeh3(w, m, rider); break;
    default: w.Note("boss mount behaviour " + std::to_string(m.behaviour) + " not ported"); break;
    }
    w.SyncLock(m);  // lock-on readers (camera 0x00403050) read +0x100 / +0x121 live
}

// 0x0048FD90: skeleton 0x44, motion 0x38D, node 2 hidden and not hittable, counted as live enemy and attacker,
// lock-on slot direct (0x00408E80)
void TaskMountCtor(Task& t) {
    World::Impl& w = *CurrentWorld();
    MountTask& m = t.As<MountTask>();
    m.behaviour = 0;
    m.sub = 0;
    m.actorSlot = -1;
    m.slot120 = -1;
    m.variant = m.record.ParamS8(1);
    m.anim.kind = 0x44;
    m.anim.motion[0] = 0x3B8;
    w.EnemyInitPose(m);  // 0x00410440
    m.anim.rotOrder = 1;
    m.anim.drawFlags |= 4;
    m.radius = F32(w.exe, 0x004E2438 + 0x44 * 4);
    m.anim.nodes[2].model = 0;
    m.anim.nodes[2].radius = 0;
    ++w.attackers;
    ++w.liveEnemies;
    m.target = -1;
    m.c131D = -1;
    w.SyncLock(m);
    w.lockOn.AddDirect(m.lock);
    m.slot120 = static_cast<int8_t>(m.lock->slot);
    m.phase = 0;
    if (m.variant > 2) w.Note("boss mount variant " + std::to_string(m.variant) + " not ported");
    t.fn = TaskMount;
    m.fn = m.variant == 1 ? 0x00490CE0 : m.variant == 2 ? 0x00490E90 : 0x0048FE90;
    TaskMount(t);
}

// ---------------------------------------------------------------------------------------------------------------------
// The rider (actor 0x22 variant 1)
// ---------------------------------------------------------------------------------------------------------------------

// The mount of record P word 0x10 (0x00408A20), linked both ways (+0x1394)
void SpawnMountOf(World::Impl& w, Actor22Task& a, BossState& b) {
    SpawnRecord r;
    const uint32_t addr = static_cast<uint32_t>(a.record.ParamS32(0x10));
    if (r.Read(w.mem, addr)) {  // 0x00408A20
        MountTask* m = w.NewTask<MountTask>(TaskMountCtor, w.actorType[r.type & 0x7F]);
        m->lock = &w.lockTargets[w.nextLockTarget++];
        m->flags34 = r.flags | 1;  // 0x00408970
        m->flags38 = 0;
        memcpy(m->pos, r.pos, 12);
        memcpy(m->rot, r.rot, 12);
        m->lo = static_cast<int16_t>(r.lo);
        m->hp = m->hpMax = static_cast<int16_t>(r.state);
        m->record = r;
        m->rider = &a;
        m->riderSerial = w.CurrentSerial();
        b.mount = m;
        b.mountSerial = w.ts.NextSerial() - 1;
        if (r.type != 0x23) w.Note("boss rider: mount record of actor type " + std::to_string(r.type));
    } else {
        w.Note("boss rider: mount record unreadable");
    }
}

// 0x0049B640: intro on path 0x103 (camera ticks), the mount spawned (record P word 0x10); at camera tick
// 0x0059329C event flag 2 (the name card), then after 0x005932A0 frames the fight
void BossBeh0(World::Impl& w, Actor22Task& a, BossState& b) {
    const CameraDirector& c = w.runner->camera;
    const ExeImage& exe = w.exe;
    bool place = false;
    if (a.sub == 0) {
        SpawnMountOf(w, a, b);
        if (w.runner->cfg.gameType == 3) {  // boss mode: no intro path; the name card flag, then the fight count
            w.AnimSetMotion(a, exe.S16(0x0058AADA));
            w.runner->flags[2] = 1;  // 0x009C7202
            a.pos[0] = Bits(0xC483C000);
            a.pos[1] = Bits(0x41F00000);
            a.pos[2] = Bits(0xC3EF8CCD);
            a.rot[1] = 0xC6DD;
            a.rot[2] = 0;
            a.rot[0] = 0;
            b.count = 0;
            a.sub = 2;
            BossDraw(w, a, b);
            ++a.anim.counter[0];
            return;
        }
        ++a.sub;
        place = true;
    } else if (a.sub == 1) {
        place = true;
    } else if (a.sub == 2) {
        if (static_cast<int32_t>(exe.U32(0x005932A0)) <= ++b.count) {
            a.hp = a.record.ParamS16(0xA);
            b.phase = 0;
            BarTask* bar = w.NewTask<BarTask>(TaskBar, 0x00435C80);  // 0x00435E50(320, 35)
            bar->x = 320.0f;
            bar->y = 35.0f;
            bar->cur = 0;
            bar->lag = 1.0f;
            bar->counter = 0;
            w.bossBar = 1.0f;
            ++w.attackers;
            ++w.liveEnemies;
            w.AnimBlendTo(a, exe.S16(0x0058AADC), 0, 3);
            w.bossActive = 1;  // 0x009CA0EA
            if (w.typingReferenceActive && w.cfg.gameType != 3) {
                a.sub = 3;
                b.typingInstructions = 0;
                a.typingFlags |= 0x400u;
            } else { ++a.behaviour; a.sub = 0; }
        }
    } else if (a.sub == 3 && w.typingReferenceActive) {
        if (++b.typingInstructions < 180) TypingJudgmentInstructions(w,b.typingInstructions,0xB85);
        else { a.typingFlags &= ~0x400u; ++a.behaviour; a.sub = 0; }
    }
    if (place) {
        float pos[3] = {}, tg[3] = {};
        int roll = 0;
        const float t = static_cast<float>(c.tick);
        if (w.cameraBank.Evaluate(JudgmentPath(w, 0x103), t, pos, tg, &roll, false)) {  // 0x0049DB40 -> 0x004042D0
            memcpy(a.pos, pos, 12);
            for (int k = 0; k < 3; ++k) a.rot[k] = static_cast<int>(tg[k]);
        }
        a.rot[1] = 0xC6DD;
        if (t == 3.1e+02f) w.AnimBlendTo(a, exe.S16(0x0058AADA), 0, 8);
        if (t == 4.1e+02f) {
            a.mouthMode = 1;
            a.mouthTick = 0;
        }
        if (t == 591.0f) a.mouthMode = 0;
        if (c.tick == static_cast<int32_t>(exe.U32(0x0059329C))) {
            w.runner->flags[2] = 1;
            a.pos[0] = Bits(0xC483C000);
            a.pos[1] = Bits(0x41F00000);
            a.pos[2] = Bits(0xC3EF8CCD);
            ++a.sub;
            b.count = 0;
        }
    }
    BossDraw(w, a, b);
    ++a.anim.counter[0];
}

// 0x0049D180: aggression from this frame's events
void BossCounts(BossState& b) {
    if (b.hit1358 != 0) {
        b.hit1358 = 0;
        --b.level;
    }
    if (7 < b.mountHits) {
        ++b.level;
        b.mountHits -= 8;
    }
    if (b.attack1360 != 0) {
        b.level += 3;
        b.attack1360 = 0;
        ++b.landed1368;
        b.flag136C = 1;
    }
    if (b.level < 0) b.level = 0;
    if (0xF < b.level) b.level = 0xF;
}

// 0x0049B850: first phase: the rider moves along paths 0x104 + n relative to the mount (speed by rank / phase),
// jumps back, attacks (taunts 0x1B / 0x1C after the mount hit a player)
void BossBeh1(World::Impl& w, Actor22Task& a, BossState& b) {
    const ExeImage& exe = w.exe;
    EnemyTask* m = AliveTask(w, b.mount, b.mountSerial);
    if (a.variant == 1 && a.talk != 0) {
        const int old = b.timer1328--;
        if (old < 1) {
            a.talk = 0;
            w.letterbox = 1;
        }
    }
    BossCounts(b);
    BossHits1(w, a, b);
    if (a.behaviour == 2) return;
    b.damage = 0;
    auto place = [&] { PathPlace(w, b, b.path + 0x104, b.pathT); };
    auto atEnd = [&] { return a.anim.tick[0] == w.MotionTicks(a.anim.motion[0]) - 1; };
    const int idle = exe.S16(0x0058AADC);
    switch (a.sub) {
    case 0:
        b.damage = 0;
        b.timer1328 = 0;
        a.talk = 0;
        b.path = 0;
        b.level = 8;
        b.hit1358 = b.mountHits = b.attack1360 = b.hits1364 = b.landed1368 = b.flag136C = 0;
        b.pathT = 0;
        PickPath(w, b);
        place();
        ++a.sub;
        [[fallthrough]];
    case 1:
        if (a.flags34 & 0x40000000) break;
        place();
        b.pathT += TypingJudgmentFirstPhaseStep();
        if (m && m->sub == 2) {
            if (b.pathT < PathLen(w, b.path)) {
                StepBack(w, b);
                a.sub = 5;
                b.flag136C = 0;
            } else {
                a.flags34 &= 0xBFFFFEFFu;
                b.pathT = 0;
                b.path = w.Rand(0x0049DD35) % 3 + 0x1B;  // 0x0049DD30
                a.sub = 7;
                b.flag136C = 0;
            }
        } else if (PathLen(w, b.path) <= b.pathT) {
            PickPath(w, b);
        }
        break;
    case 2:
        place();
        if (atEnd()) {
            a.flags34 &= ~0x40000000u;
            w.AnimBlendTo(a, idle, 0, 3);
            StepBack(w, b);
            a.sub = 3;
        }
        break;
    case 3:
        if (b.steps < 1) {
            PickPath(w, b);
            a.sub = 4;
            break;
        }
        place();
        --b.steps;
        b.pathT = b.pathStep + b.pathT;
        break;
    case 4:
        place();
        if (m && !(m->flags34 & 0x40000000)) {
            a.sub = 1;
            a.flags34 &= ~0x100u;
        }
        break;
    case 5:
        if (a.flags34 & 0x40000000) break;
        if (b.steps == 0) {
            a.flags34 &= 0xBFFFFEFFu;
            b.pathT = 0;
            b.path = w.Rand(0x0049DD35) % 3 + 0x1B;  // 0x0049DD30
            b.f1348 = 0;
            a.sub = 7;
            break;
        }
        place();
        --b.steps;
        b.pathT = b.pathStep + b.pathT;
        break;
    case 6:
        place();
        if (a.anim.ended && (a.flags34 & 0x40000000)) {
            a.flags34 &= ~0x40000000u;
            w.AnimBlendTo(a, idle, 0, 3);
            a.sub = 3;
        }
        break;
    case 7: {
        if (a.flags34 & 0x40000000) break;
        const uint32_t i = static_cast<uint32_t>(b.phase) * 4;
        if (b.f1348 == F32(exe, 0x0058ADB8 + i)) {
            w.AnimBlendTo(a, exe.S16(0x0058AAEC + i), 0, 3);
            if (a.variant == 1) w.Sound(0x2000019A);
            else if (a.variant == 2) w.Sound(0x200002A7);
        }
        if (a.anim.motion[0] == exe.S16(0x0058AAEC + i) && atEnd()) w.AnimBlendTo(a, idle, 0, 3);
        place();
        const float inc = b.phase == 0 ? 1.0f : 1.3f;
        b.pathT = b.pathT + inc;
        if (PathLen(w, b.path) <= b.pathT) {
            PickPath(w, b);
            a.sub = 10;
        }
        b.f1348 = b.f1348 + 1.0f;
        break;
    }
    case 8:
        place();
        if (!a.anim.ended || !(a.flags34 & 0x40000000)) break;
        a.flags34 &= ~0x40000000u;
        w.AnimBlendTo(a, idle, 0, 3);
        ++a.sub;
        break;
    case 9:
    case 13:
        if (b.pathT < PathLen(w, b.path)) {
            place();
            b.pathT = b.pathT + 2.0f;
            break;
        }
        PickPath(w, b);
        a.sub = 4;
        break;
    case 10:
        place();
        if (m && (m->flags34 & 0x10000000)) break;
        a.flags34 &= ~0x100u;
        if (b.flag136C == 0) {
            a.sub = 1;
            break;
        }
        w.AnimBlendTo(a, exe.S16(0x0058AAE4), 0, 3);
        if (a.variant == 1) w.Sound(0x3018A9);
        else if (a.variant == 2) w.Sound(0x3323A9);
        b.flag136C = 0;
        b.pathT = 0;
        b.path = w.Rand(0x0049DD65) % 3 + 0x1E;  // 0x0049DD60
        a.sub = 11;
        if (a.variant == 1 && b.hits1364 == 0) {
            if (b.landed1368 == 1 || b.landed1368 == 2) {
                a.talk = 1;
                b.timer1328 = 0x78;
                w.letterbox = 5;
                w.Voice(b.landed1368 == 1 ? 0x1B : 0x1C);  // 0x00435B80
            }
        }
        break;
    case 11:
        if (a.flags34 & 0x40000000) break;
        if (a.anim.motion[0] == exe.S16(0x0058AAE4) && atEnd()) w.AnimBlendTo(a, idle, 0, 3);
        place();
        b.pathT = b.pathT + 1.0f;
        if (b.pathT < PathLen(w, b.path)) break;
        w.AnimBlendTo(a, idle, 0, 3);
        PickPath(w, b);
        a.sub = 1;
        break;
    case 12:
        place();
        if (!a.anim.ended || !(a.flags34 & 0x40000000)) break;
        a.flags34 &= ~0x40000000u;
        w.AnimBlendTo(a, idle, 0, 3);
        ++a.sub;
        break;
    default:
        break;
    }
    a.rot[1] = FaceYaw(a.pos[0], a.pos[2], w.playerPos[0], w.playerPos[2]);
    if (m) {
        Mat4 q = Mat4::Identity();
        mx::Translate(q, m->pos[0], m->pos[1], m->pos[2]);
        mx::RotY(q, m->rot[1] + 0x8000);
        mx::Transform(q, b.off, a.pos);
    }
    w.bossBar = static_cast<float>(a.hp) / static_cast<float>(a.hpMax);
    BossDraw(w, a, b);
    ++a.anim.counter[0];
    mx::Transform(w.cam.view, a.body, a.viewPos);
    a.flags34 &= ~0xEu;
    w.RegisterTarget(&a);
}

// 0x0049C190: second phase (off the mount): rises, then jumps along paths 0x140 + n in the players' frame and
// attacks (Player_TakeHit kind 7 at the path's tick 0x00593728[n] - 5)
// The counter digit of the Zeal fight (see case 7 below); the original draws the 32x64 sprite about 1.55 times as large.
void ZealDigit(World::Impl& w, int digit, float alpha) {
    w.TypingSprite(2974 + digit, 320, 182, alpha, .1f, 0xA, 0);
    if (!w.hudSprites.empty()) { w.hudSprites.back().sx = 1.55f; w.hudSprites.back().sy = 1.55f; }
}

void BossBeh2(World::Impl& w, Actor22Task& a, BossState& b) {
    const ExeImage& exe = w.exe;
    if (b.level < 0) b.level = 0;
    if (0xF < b.level) b.level = 0xF;
    BossHits2(w, a, b);
    if (a.behaviour == 3) return;
    auto newPath = [&](uint32_t site) {
        const int r = w.Rand(site);
        const int group=exe.S16(0x0058AD00 + static_cast<uint32_t>(b.level)*2);
        const int index=r%10+group*10;
        const int s = exe.S16(0x0058AD20 + static_cast<uint32_t>(index)*2);
        b.path = s;
        PathTarget(w, b, s + 0x140, static_cast<float>(b.count));
    };
    auto lerpTo = [&](int n) {  // 0x00401E60
        a.pos[0] = Lerp(a.pos[0], b.off[0], 1, n - b.count);
        a.pos[1] = Lerp(a.pos[1], b.off[1], 1, n - b.count);
        a.pos[2] = Lerp(a.pos[2], b.off[2], 1, n - b.count);
        const int c = b.count++;
        if (n < c) {
            memcpy(a.pos, b.off, 12);
            return true;
        }
        return false;
    };
    switch (a.sub) {
    case 0:
        b.count = 0;
        a.acc[1] = Bits(0x3E19999A);
        a.vel[1] = 0;
        if (w.typingReferenceActive) {
            a.typingFlags &= ~0x04000000u;
            ++a.sub;
            break; // Source4B3F2C returns before the first rise update.
        }
        ++a.sub;
        [[fallthrough]];
    case 1: {
        const float v = a.acc[1] + a.vel[1];
        a.vel[1] = v;
        const float y = v + a.pos[1];
        a.pos[1] = y;
        if (6e+01f <= y) {
            a.acc[1] = Bits(0x3E19999A);
            a.vel[1] = 0;
            b.count = 0;
            newPath(0x0049C23B);
            ++a.sub;
        }
        break;
    }
    case 2:
        if (lerpTo(0x3C)) {
            w.AnimBlendTo(a, exe.S16(0x0058AAE6), 0, 3);
            a.flags34 &= ~0x40000000u;
            w.SyncLock(a);
            w.lockOn.AddDirect(a.lock);  // 0x00408E80
            a.slot120 = static_cast<int8_t>(a.lock->slot);
            b.count = 0;
            if (w.typingReferenceActive && w.cfg.eventMode == 0) {
                b.typingInstructions=0;
                a.sub=14;
            } else a.sub = 7;
        }
        break;
    case 3: {
        b.zealFlown = true;
        const float tick=w.typingReferenceActive ? TypingJudgmentAdvancePathClock(b.count,b.typingPathFraction,SourceBossRank(w)) :
            static_cast<float>(b.count);
        PathTarget(w, b, b.path + 0x140, tick);
        memcpy(a.pos, b.off, 12);
        const int c = w.typingReferenceActive ? b.count : ++b.count;
        if (w.typingReferenceActive && c < 40 && !w.paused)  // the 0 of the counter, fading as the bat sets off
            ZealDigit(w, 0, .6f * float(40 - c) / 40.f);
        const int len = static_cast<int32_t>(exe.U32(0x00593728 + static_cast<uint32_t>(b.path) * 4));
        if (c != (w.typingReferenceActive ? len : len-5)) {
            if (len < c) {
                b.count = 0;
                newPath(0x0049C42D);
                a.sub = 5;
            }
            break;
        }
        if (w.playersInGame == 0) w.PlayerTakeHit(0, 1, 7);
        else if (w.playersInGame == 1) w.PlayerTakeHit(1, 1, 7);
        else if (w.playersInGame == 2) {
            w.PlayerTakeHit(0, 1, 7);
            w.PlayerTakeHit(1, 1, 7);
        }
        b.level += 4;
        if (w.typingReferenceActive) {
            b.count=0; newPath(0x0049C42D); a.sub=5;
        }
        break;
    }
    case 4:
        b.count = 0;
        [[fallthrough]];
    case 6:
        PathTarget(w, b, 0x144, 0.0f);
        a.sub = 9;
        break;
    case 5:
        if (lerpTo(0x3C)) {
            w.AnimBlendTo(a, exe.S16(0x0058AAE8), 0, 3);
            b.count = 0;
            a.sub = 7;
        }
        break;
    case 7:
        // TOD: "Zeal will attack you when the counter reaches zero!" The original draws a big stencil digit (tod_time sprites
        // 2974..2983, 32x64, centre 320,182) in the 180-frame wait before each flight: 3, 2, 1 once per second, each fading
        // out within its second (measured against the original at 0.5 s steps); the 0 follows when the bat starts (case 3).
        if (w.typingReferenceActive && b.count < 180 && !w.paused)
            ZealDigit(w, 3 - b.count / 60, .15f + .85f * float(59 - b.count % 60) / 59.f);
        if (w.typingReferenceActive && w.playersInGame >= 0 && b.count == 1) {
            w.typing.cancelSelection(); w.typing2.cancelSelection();
            w.typingCharacters.clear(); w.typingCharacters2.clear();
        }
        if (-1 < w.playersInGame && (w.typingReferenceActive ? 179 : 99) < b.count++) {
            w.AnimBlendTo(a, exe.S16(0x0058AADE), 0, 3);
            if (a.flags34 & 0x100) a.flags34 &= ~0x100u;
            b.count = 0;
            a.sub = 3;
            w.Sound(0x4317A9);
        }
        break;
    case 14:
        // Source4B40A4: chapter-one phase instructions precede its first
        // approach. The rematch skips this interlude; Boss Mode skips its wait.
        if (w.cfg.gameType != 3 && ++b.typingInstructions < 180) {
            TypingJudgmentInstructions(w,b.typingInstructions,0xB89);
            break;
        }
        b.count=0; newPath(0x0049C23B); a.sub=7;
        break;
    case 8:
        w.AnimBlendTo(a, exe.S16(0x0058AAE6), 0, 3);
        a.flags34 &= 0xBFFFFEFFu;
        b.count = 0;
        PathTarget(w, b, 0x144, 0.0f);
        a.sub = 10;
        break;
    case 9:
        if (lerpTo(0x3C)) {
            w.AnimBlendTo(a, exe.S16(0x0058AAE6), 0, 3);
            ++a.sub;
            a.flags34 &= 0xBFFFFEFFu;
            b.count = 0;
        }
        break;
    case 10:
        PathTarget(w, b, 0x144, static_cast<float>(b.count));
        memcpy(a.pos, b.off, 12);
        if (b.count++ < 0x3D) break;
        w.AnimBlendTo(a, exe.S16(0x0058AADE), 0, 3);
        a.flags34 |= 0x40000100;
        b.count = 0;
        newPath(0x0049C761);
        a.sub = 12;
        break;
    case 11:
        w.AnimBlendTo(a, exe.S16(0x0058AADE), 0, 3);
        b.count = 0;
        newPath(0x0049C761);
        a.sub = 12;
        break;
    case 12:
        if (lerpTo(10)) {
            b.count = 0;
            a.flags34 &= 0xBFFFFEFFu;
            a.sub = w.typingReferenceActive ? 7 : 3;  // TOD: after the hit reaction (62 + 62 + 12 frames) the counter runs 3-2-1 for 180 frames before he flies back
        }
        break;
    default:
        break;
    }
    if (w.typingReferenceActive) {
        if (a.sub==3) a.flags34 &= ~0x100u;
        else a.flags34 |= 0x100u;
    }
    a.rot[1] = FaceYaw(a.pos[0], a.pos[2], w.playerPos[0], w.playerPos[2]);
    w.bossBar = static_cast<float>(a.hp) / static_cast<float>(a.hpMax);
    BossDraw(w, a, b);
    ++a.anim.counter[0];
    const uint32_t f = a.flags34;
    a.flags34 = f & ~0xEu;
    if (!(f & 0x100)) ViewPos(w, a, 2.0f);
}

// 0x0049C910: death: out of the counts / lock-on; when the camera settles the falling motion, the camera circles
// the boss (+8 per frame) and the boss drops to the ground (landing flash 0x0049DEA0); after 300 frames the camera
// is restored and event flag 3 set
void BossBeh3(World::Impl& w, Actor22Task& a, BossState& b) {
    const ExeImage& exe = w.exe;
    CameraDirector& cd = w.runner->camera;
    if (CameraIs(cd.camId, a.record.ParamS16(6)) && a.record.ParamS16(8) <= cd.tick) {
        w.EnemyDestroy(a);  // 0x00409CC0
        return;
    }
    BossDraw(w, a, b);
    int& ctr = a.anim.counter[0];
    CameraContext& c0 = cd.ctx[0];
    switch (a.sub) {
    case 0:
        w.bossBar = 0.0f;
        w.SpawnNodeBlood(a, 2);  // 0x00407200
        --w.liveEnemies;
        --w.attackers;
        ReleaseSlots(w, a);
        ReleaseSlots(w, *a.second);
        ++a.sub;
        b.count = 0;
        [[fallthrough]];
    case 1:
        ++ctr;
        if (cd.settled) {  // 0x009C6F2D
            w.letterbox = 5;
            w.AnimSetMotion(a, exe.S16(0x0058AAE0));
            ++a.sub;
            if (a.variant == 1) {
                a.pos[0] = Bits(0xC4854666);
                a.pos[1] = Bits(0x42200000);
                a.pos[2] = Bits(0xC3F5199A);
            } else if (a.variant == 2) {  // stage 5 (the old stage5 note (removed))
                a.pos[1] = Bits(0x42200000);
                if (a.pos[2] < -1238.0f) a.pos[2] = Bits(0xC49AC000);
                else if (-1.18e+03f < a.pos[2]) a.pos[2] = Bits(0xC4938000);
            }
        }
        break;
    case 2:
        b.count = 0;
        cd.forceState6 = true;  // 0x009CA094
        memcpy(b.off, c0.pos, 12);
        memcpy(b.saved, c0.target, 12);
        ++a.sub;
        [[fallthrough]];
    case 3:
        if (0x1B < ctr) {
            if (a.variant == 1) w.Voice(0x1D);
            a.mouthMode = 2;
            a.vel[1] = 0;
            a.acc[1] = 0;
            ++a.sub;
        }
        ++ctr;
        break;
    case 4: {
        if (ctr < 0x84) ++ctr;
        if (w.ground + 7.4f < a.pos[1]) {
            const float acc = static_cast<float>(a.acc[1] - 0.0001361111111111111);
            a.acc[1] = acc;
            const float v = acc + a.vel[1];
            a.vel[1] = v;
            a.pos[1] = v + a.pos[1];
        } else {
            if (ctr < 0x8D) a.pos[1] = w.ground + F32(exe, 0x0058AB74 + static_cast<uint32_t>(ctr) * 4);
            const int c = ++ctr;
            if (c == 0x92) {
                FlashTask* f = w.NewTask<FlashTask>(TaskFlash, 0x0049DEA0);
                memcpy(f->pos, a.pos, 12);
                f->n = 0;
                w.Sound(0x2A16A9);
            }
            if (ctr == w.MotionTicks(a.anim.motion[0])) {
                ++a.sub;
                a.mouthMode = 0;
            }
        }
        if (a.pos[1] <= w.ground + 1.1f) a.pos[1] = w.ground + 1.1f;
        break;
    }
    case 5:
        if (299 < b.count) {
            cd.forceState6 = false;
            if (w.runner->cfg.gameType == 0) {
                memcpy(c0.pos, b.off, 12);
                memcpy(c0.target, b.saved, 12);
            }
            if (a.variant == 1) w.runner->flags[3] = 1;
            else if (a.variant == 2) w.runner->flags[0] = 1;
            ++a.sub;
        }
        break;
    default:
        break;
    }
    if (1 < a.sub && a.sub < 6) {
        ++b.count;
        Mat4 m = Mat4::Identity();
        mx::Translate(m, a.pos[0], a.pos[1], a.pos[2]);
        mx::RotY(m, a.rot[1] + b.count * 8);
        const float e[3] = { 10.0f, 0.0f, -20.0f }, z[3] = {};
        mx::Transform(m, e, c0.pos);
        mx::Transform(m, z, c0.target);
        if (a.variant == 1) c0.pos[1] = 30.0f;
        else if (a.variant == 2) c0.pos[1] = Bits(0xC2026666);
        ContextLookAngles(c0, c0.target, 0);  // 0x00403AC0
    }
}

// ---- stage 5: the rematch (rider variant 2 = 0x0049CDF0 -> table 0x00598018, mount variant 1 = 0x00490CE0 -> table
// 0x00597278); only the intros differ, the other behaviours are the shared ones above (the old stage5 note (removed))

// 0x0049CE10: the rider on camera path 0x17F (camera ticks) facing back, the mount spawned (record P word 0x10); from
// camera tick 0x00593520 a timed taunt (mouth, motion 0x412), then 60 frames onto the mount's path 0x104 start; at
// frame 0x348 the fight (hp P s16 0xA, health bar, counts)
void BossBeh0V2(World::Impl& w, Actor22Task& a, BossState& b) {
    const ExeImage& exe = w.exe;
    const CameraDirector& c = w.runner->camera;
    switch (a.sub) {
    case 0:
        SpawnMountOf(w, a, b);
        ++a.sub;
        [[fallthrough]];
    case 1: {
        float pos[3] = {}, tg[3] = {};
        int roll = 0;
        if (w.cameraBank.Evaluate(JudgmentPath(w, 0x17F), static_cast<float>(c.tick), pos, tg, &roll, false)) {  // 0x0049DB40
            memcpy(a.pos, pos, 12);
            for (int k = 0; k < 3; ++k) a.rot[k] = static_cast<int>(tg[k]);
        }
        a.rot[1] += 0x8000;
        if (c.tick == static_cast<int32_t>(exe.U32(0x00593520))) {
            ++a.sub;
            b.count = 0;
        }
        break;
    }
    case 2: {
        const int old = b.count;
        const int n = ++b.count;
        if (n < 0x191) {
            if (n == 400 || n == 0x78) {
                a.mouthMode = 1;
                a.mouthTick = 0;
            } else if (n == 0x17C) {
                a.mouthMode = 0;
            }
        } else if (old == 0x22F) {
            a.mouthMode = 0;
        } else if (n == 600) {
            a.mouthMode = 1;
            a.mouthTick = 0;
            w.AnimBlendTo(a, 0x44B, 0, 3);
        }
        if (a.anim.motion[0] == 0x44B && a.anim.tick[0] == w.MotionTicks(0x44B) - 1) {
            EnemyTask* m = AliveTask(w, b.mount, b.mountSerial);
            w.AnimBlendTo(a, exe.S16(0x0058AADA), 0, 8);
            PathPlace(w, b, 0x104, 0.0f);  // 0x0049DB90
            if (m) {
                Mat4 q = Mat4::Identity();
                mx::Translate(q, m->pos[0], m->pos[1], m->pos[2]);
                mx::RotY(q, m->rot[1] + 0x8000);
                const float o[3] = { b.off[0], b.off[1], b.off[2] };
                mx::Transform(q, o, b.off);
            }
            ++a.sub;
            b.path = 0;
        }
        break;
    }
    case 3: {
        ++b.count;
        const int n = 0x3C - b.path;
        a.pos[0] = Lerp(a.pos[0], b.off[0], 1, n);  // 0x00401E60
        a.pos[1] = Lerp(a.pos[1], b.off[1], 1, n);
        a.pos[2] = Lerp(a.pos[2], b.off[2], 1, n);
        if (0x3C < b.path++) {
            memcpy(a.pos, b.off, 12);
            ++a.sub;
            b.path = 0;
        }
        break;
    }
    case 4:
        if (++b.count == 0x348) {
            a.hp = a.record.ParamS16(0xA);
            b.phase = 0;
            BarTask* bar = w.NewTask<BarTask>(TaskBar, 0x00435C80);  // 0x00435E50(320, 35)
            bar->x = 320.0f;
            bar->y = 35.0f;
            bar->cur = 0;
            bar->lag = 1.0f;
            bar->counter = 0;
            w.bossBar = 1.0f;
            ++w.attackers;
            ++w.liveEnemies;
            w.AnimBlendTo(a, exe.S16(0x0058AADC), 0, 3);
            ++a.behaviour;
            b.count = 0;
            a.sub = 0;
        }
        break;
    default:
        break;
    }
    a.rot[1] = FaceYaw(a.pos[0], a.pos[2], w.playerPos[0], w.playerPos[2]);  // 0x0049DE60
    BossDraw(w, a, b);
    ++a.anim.counter[0];
}

// 0x0049B620 -> 0x00598008[behaviour]
void TaskBoss22(Task& t) {
    World::Impl& w = *CurrentWorld();
    Actor22Task& a = t.As<Actor22Task>();
    BossState& b = Boss(a);
    if (a.lock) a.slot120 = static_cast<int8_t>(a.lock->slot);
    switch (a.behaviour) {
    case 0:
        if (a.variant == 2) BossBeh0V2(w, a, b);  // 0x00598018[0] (stage 5)
        else BossBeh0(w, a, b);
        break;
    case 1: BossBeh1(w, a, b); break;
    case 2: BossBeh2(w, a, b); break;
    case 3: BossBeh3(w, a, b); break;
    default: w.Note("boss behaviour " + std::to_string(a.behaviour) + " not ported"); break;
    }
    if (w.cfg.portTyping && a.behaviour >= 1 && a.behaviour <= 2 && b.typingWordPhase != unsigned(a.behaviour)) {
        b.typingWordPhase = unsigned(a.behaviour);
        const bool rematch=w.typingReferenceActive && w.cfg.eventMode!=0;
        w.typing.setWordSelection(0, a.behaviour == 1 ? (rematch?700:500) : (rematch?500:400));
        w.typing2.setWordSelection(0, a.behaviour == 1 ? (rematch?700:500) : (rematch?500:400));
    }
    w.SyncLock(a);  // lock-on readers (camera 0x00403050) read +0x100 / +0x121 live
}

}  // namespace

// 0x0045ED90 (op 0x4F past the mode's last scene): 0x009C71C0 = 1, hits counted again (0x009A5C48 = 0); in game mode
// 6 (not sub-state 8) sub-state 5 (the next stage); 0x0041D350 (sounds)
void World::Impl::StageEnd() {
    if(cfg.portTyping&&cfg.eventMode==7&&cfg.gameType==2) {
        // Source 6D supervises the course after the common script halts.
        runner->globals[tod::g::kStageEnd]=1;
        return;
    }
    // The PC's last chapter has no actor61 report. Its HUD/ranking getter
    // still includes difficulty, accuracy and rescue bonuses (0x004843B0).
    if (cfg.portTyping && typingReferenceActive && cfg.eventMode == 5) {
        typing.finishChapter(static_cast<TypingDifficulty>(std::clamp(cfg.difficulty, 0, 4)),
                             static_cast<uint32_t>(std::max<int>(0, rescueCount[5])));
        if (player[1].state != 9) typing2.finishChapter(static_cast<TypingDifficulty>(std::clamp(cfg.difficulty,0,4)),
                             static_cast<uint32_t>(std::max<int>(0,rescueCount[5])));
    }
    VsCpuChapterEnd();
    runner->globals[tod::g::kStageEnd] = 1;
    runner->globals[tod::g::kHitsNotCounted] = 0;
    if (gameMode == 6 && subState != 8) {
        subState = 5;
        SoundStopAll();  // 0x0041D350
        // Training Mode (traevtbl) has no chapter result page: the stage end goes straight to sub-state 0xB and the report (Tod_e 0x4511EE)
        if (!(cfg.portTyping && cfg.eventMode == 6 && typingReferenceActive)) BeginStageResults();  // final chapter / boss routes without the rescue-page actor
    }
}

// Game mode 6 sub-states 5 (0x00460390) / 6 (0x004603B0): one more stage frame, then the next event mode with
// sub-state 1 (7 after stage 6); sub-state 1 for a later stage (0x0045FFF0 -> Stage_Start 0x00460030) is the
// mid-game start of world_st2.cpp (WorldConfig::carry), not chained inside one run
void World::Impl::Mode6StageEnd() {
    if(cfg.portTyping&&cfg.eventMode==7&&cfg.gameType==2) { StageFrame(); return; }
    auto notPlaying = [&](int p) { return exe.U32(0x005B459C + 0x14 * static_cast<uint32_t>(player[p].state)) != 0; };
    if (subState == 5) {
        stageEndCounter = 1;  // 0x007DCCCC
        ++subState;
    } else if (subState == 6) {
        if (--stageEndCounter == 0) {
            if (cfg.portTyping && cfg.eventMode == 6 && typingReferenceActive) {  // Training Mode: Tod_e 0x4511EE: no chapter after 6 -> sub-state 0xB (game over)
                subState = 0xB;
                return;
            }
            if (runner->cfg.gameType == 2 || runner->cfg.gameType == 3) {
                if (!modes) Note("stage end in game type " + std::to_string(runner->cfg.gameType) + " without the persistent data");
                else ModesStageEnd(*this);  // 0x004603B0 game types 2 / 3 (world_modes_end.cpp)
            } else {
                if (StartTypingCoinScreen(*this)) return;  // Original mode: the coin screen first (world_typing_coins.cpp)
                typingCoinScreen.done = false;
                if (StartTypingChapterChoice(*this)) return;
                nextEventMode = cfg.eventMode + 1;  // 0x009A1A08 (+ 0x00413160)
                subState = nextEventMode != 6 ? 1 : 7;
            }
            // 0x0049DFD0 (resources)
            return;
        }
    } else {
        Note("next stage start inside one run (mode 6 sub-state 1, 0x0045FFF0) not ported");
        StageFrame();
        return;
    }
    if (notPlaying(0) && notPlaying(1)) {
        if (gameMode == 6 && (runner->cfg.gameType < 2 || 3 < runner->cfg.gameType) && !CanContinue()) subState = 0xB;
        else subState = 3;
    }
    StageFrame();
    // 0x009A5C44 + 1
}
// 0x00435E50(x, y): the boss health bar task 0x00435C80, 0x009C8E10 = 1
void World::Impl::SpawnBossBar(float x, float y) {
    BarTask* bar = NewTask<BarTask>(TaskBar, 0x00435C80);
    if (vsCpuBossBarFrame < 0) vsCpuBossBarFrame = int(frame);   // VS CPU: the brain's chapter 3 window starts here
    bar->x = x;
    bar->y = y;
    bar->cur = 0;
    bar->lag = 1.0f;
    bar->counter = 0;
    bossBar = 1.0f;
}
// 0x00435EE0(id, count, interval): the sound now and count - 1 more times (task 0x00435E90)
void World::Impl::SpawnSoundRepeat(uint32_t id, int count, int interval) {
    RepeatTask* k = NewTask<RepeatTask>(TaskRepeat, 0x00435E90);
    k->left = static_cast<int16_t>(count - 1);
    k->id = id;
    k->interval = static_cast<int16_t>(interval);
    k->timer = 1;
    Sound(id);
}

// 0x00437A70(record): the boss name card task (also used by the stage-2 boss, world_st2c_boss.cpp)
void World::Impl::SpawnNameCard(uint32_t rec) {
    CardTask* c = NewTask<CardTask>(TaskCard, 0x00437AC0);
    c->rec = rec;
    c->state = 0;
}

// 0x0049B0D0 for variant 1 (the spawn task becomes the actor): Actor22 setup, the name card task, behaviour 0 now
bool World::Impl::SpawnBoss22(Task& t, const SpawnRecord& r) {
    auto d = std::make_unique<Actor22Task>();
    SetTypingSpawnOrigin(*d, r);
    d->record = r;
    d->flags34 = r.flags | 1;  // 0x00408A20
    memcpy(d->pos, r.pos, 12);
    memcpy(d->rot, r.rot, 12);
    d->hp = d->hpMax = static_cast<int16_t>(r.state);
    d->lo = static_cast<int16_t>(r.lo);
    d->behaviour = 0;
    d->sub = 0;
    d->actorSlot = -1;
    d->slot120 = -1;
    d->target = 0;  // +0x121 is not set by 0x0049B0D0 (cleared task memory)
    d->variant = r.ParamS8(1);
    d->anim.kind = 0x45;
    d->anim.motion[0] = r.ParamS16(2);
    EnemyInitPose(*d);  // 0x00410440
    d->anim.rotOrder = 5;
    d->nodeCb = 0x0049D980;
    d->anim.drawFlags |= 4;
    d->anim.counter[0] = r.ParamS16(4);
    d->radius = F32(exe, 0x004E2438 + 0x45 * 4);
    d->anim.nodes[2].model = 0x2DA;
    d->mouthMode = d->mouthTick = 0;
    d->lock = &lockTargets[nextLockTarget++];
    auto s = std::make_unique<EnemyTask>();  // 0x004A74E0(0x13F4): skeleton 0x46, motion 0x10
    s->actorSlot = -1;
    s->slot120 = -1;
    s->anim.kind = 0x46;
    s->anim.motion[0] = 0x10;
    EnemyInitPose(*s);
    s->anim.rotOrder = 5;
    s->nodeCb = 0x00411050;
    s->flags34 |= 0x88000;
    d->secondWant = d->secondHave = 1;
    d->second = std::move(s);
    d->boss = std::make_unique<BossState>();
    const bool v2 = d->variant == 2;  // stage 5: 0x0049CDF0, no name card here
    d->fn = v2 ? 0x0049CDF0 : 0x0049B620;
    t.data = std::move(d);
    t.fn = TaskBoss22;
    if (!v2) {
        CardTask* c = NewTask<CardTask>(TaskCard, 0x00437AC0);  // 0x00437A70(0x0058ADC0)
        c->rec = 0x0058ADC0;
        c->state = 0;
    }
    TaskBoss22(t);
    return true;
}

// Actor 0x23 from its own record (op 0x0B, 0x00408A20; training lesson 4 spawns the variant-2 mount without a rider)
bool SpawnMount23(World::Impl& w, Task& t, const SpawnRecord& r) {
    auto m = std::make_unique<MountTask>();
    w.SetTypingSpawnOrigin(*m, r);
    m->lock = &w.lockTargets[w.nextLockTarget++];
    m->flags34 = r.flags | 1;  // 0x00408970
    m->flags38 = 0;
    memcpy(m->pos, r.pos, 12);
    memcpy(m->rot, r.rot, 12);
    m->lo = static_cast<int16_t>(r.lo);
    m->hp = m->hpMax = static_cast<int16_t>(r.state);
    m->record = r;
    m->rider = nullptr;
    m->fn = 0x0048FD90;
    t.data = std::move(m);
    t.fn = TaskMountCtor;
    TaskMountCtor(t);
    return true;
}

// A phrase remains assigned while Judgment moves or staggers; completion waits
// for the native damage window, then enters its original shot/reaction path.
bool TypingBoss1(World::Impl& w, ActorTask& actor, TypingTargetSpec& out, bool complete) {
    if (auto* mount=dynamic_cast<MountTask*>(&actor)) {
        if(w.cfg.portTyping && w.cfg.eventMode==7 && w.cfg.gameType==2 && mount->variant==2) {
            if(mount->behaviour!=1 || (mount->typingFlags&0x400u))return true;
            out.node=9;out.danger=true;out.retain=true;out.token=0x230002u;
            memcpy(out.view,mount->anim.nodes[9].hit,12);
            if(complete){TypingDeliver(*mount,9);mount->typingStrike=false;}
        } else {
            // Arcade / Boss mode: Kuarl's mount is never a word target, but it belongs to the boss. TypingContinue asks for this
            // flag: without it a continue accepted after the knight's blow gave the mount the zombie's free strike (EnemyTask::hp = 1),
            // so the knight's "down" test rider.hp <= mount.hp could not fire until Zeal himself was dead.
            out.boss = true;
        }
        return true;
    }
    if (auto* a = dynamic_cast<Actor22Task*>(&actor)) {
        if (!a->boss) return false;
        out.boss = true;
        if (a->hp < 1 || a->behaviour < 1 || a->behaviour > 2 || (a->flags34 & 0x4000000u)) return true;
        BossState& b = Boss(*a);
        // The original gives Zeal no word box while the knight falls and the counter runs down: its first box appears when
        // the bat sets off (sub 3). The port assigned the first phrase the moment the second phase began.
        if (w.typingReferenceActive && a->behaviour == 2 && (!b.zealFlown || a->sub != 3)) return true;  // Zeal: a box only while he flies, never during the counter or his retreat
        // Original (measured on the running Todus.exe, docs/tod-parity/boss/CH1-BOSS.md): the prompt's owner is the rider, and its
        // gate (0x4B2C80) is "owner +0x194 bit 0x400 clear and owner +0x34 & 0x8100 clear". Bit 0x400 is set when the rider's sub
        // becomes 10 (the wait for the mount's blow) and on a word hit, and is cleared one frame after the mount starts its walk-in
        // (mount sub 1). So the box shows in rider sub 1 (walk), 5 (step back at the mount's attack start) and 7 (charge), and is
        // gone from the first frame of sub 10 (41 frames before the blow) until the next walk-in: never in sub 10, 11, 2-4.
        if (w.typingReferenceActive && a->behaviour == 1 && a->sub != 1 && a->sub != 5 && a->sub != 7) return true;
        // The word box exists only while the mount walks in / attacks (mount sub 1, 2), not during its stagger, retreat and
        // recovery (spec 13.8/13.9: with this the VS CPU boss cycle is 520-600 frames vs the original's 605-660, was 350-450;
        // not yet confirmed by an original screenshot of the recovery phase).
        if (w.typingReferenceActive && a->behaviour == 1)
            if (const EnemyTask* mt = AliveTask(w, b.mount, b.mountSerial); mt && mt->sub != 1 && mt->sub != 2) return true;
        if (w.typingReferenceActive && (a->flags34 & 0x40008100u)) return true;
        out.retain = true;
        out.token = 0x100000u | (static_cast<uint32_t>(a->behaviour) << 12) | (static_cast<uint32_t>(b.phase) << 8);
        memcpy(out.view, a->anim.nodes[2].hit, 12);
        const int s = a->sub;
        const bool first = a->behaviour == 1 && (s == 1 || s == 5 || s == 7 || s == 11);
        const bool second = a->behaviour == 2 && (s == 3 || s == 5 || s == 7 || s == 9 || s == 10);
        if ((!first && !second) || (a->flags34 & 0x40008100u)) return true;
        out.node = 2;
        if (complete) TypingDeliver(*a, out.node);
        return true;
    }
    // Kuarl's armored mount is not Judgment's weak point.
    return dynamic_cast<MountTask*>(&actor) != nullptr;
}

}  // namespace game
