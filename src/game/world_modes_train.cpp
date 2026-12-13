// game::World - the Drill's training actors (game type 2): the lesson actors 0x1A / 0x1B (Tod 0x004A9B80 / 0x004A9FB0) and
// komono kind 67 (Tod 0x00461BA0 board, 0x00461EC0 barrel), with TypingDrillProp.

#include <cmath>
#include <cstring>

#include "game/mstack.h"
#include "game/world_modes.h"
#include "game/world_menu_sprites.h"

namespace game {

bool TypingDrillCoin(World::Impl&,ActorTask&,TypingTargetSpec&,bool);

namespace {

float Bits(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

// Spr_DrawSimple 0x0041C6D0(id, x, y, depth, sx, sy, rot, flags) (+ the tint 0x004AA0A0 for flags 0x2000)
void Spr(World::Impl& w, uint32_t src, int id, float x, float y, float depth, float sx = 1, float sy = 1, int rot = 0,
         uint32_t flags = 0, const float* tint = nullptr) {
    SpriteDef d;
    d.id = id;
    d.x = x;
    d.y = y;
    d.depth = depth;
    d.sx = sx;
    d.sy = sy;
    d.rot = rot;
    d.flags = flags;
    d.source = src;
    if (tint) {
        d.tinted = true;
        d.tint[0] = tint[0];
        d.tint[1] = tint[1];
        d.tint[2] = tint[2];
    }
    w.hudSprites.push_back(d);
}

// ---- lesson actors 0x1A (0x00498FF0 -> 0x004991B0) / 0x1B (0x00499420 -> 0x00499530) ----

// the object just created by World::Impl::Spawn (the newest live task)
WTask* Newest(World::Impl& w) {
    Task* best = nullptr;
    for (Task* t : w.ts.Live())
        if (t->data && (!best || best->serial < t->serial)) best = t;
    return best ? static_cast<WTask*>(best->data.get()) : nullptr;
}

// 0x00408A20 (op 0x0B style) / 0x00408BC0 (op 0x0C style) of a record, the created object
EnemyTask* CreateFromRecord(World::Impl& w, uint32_t record, bool civStyle) {
    const uint32_t serial = w.ts.NextSerial();
    w.Spawn(civStyle ? 0x0C : 0x0B, record);
    if (w.ts.NextSerial() == serial) return nullptr;
    return dynamic_cast<EnemyTask*>(Newest(w));
}

bool Alive(World::Impl& w, const ActorTask* a) {
    if (!a) return false;
    for (Task* t : w.ts.Live())
        if (t->data.get() == a) return true;
    return false;
}

uint32_t Word(World::Impl& w, uint32_t a) {
    uint32_t v = 0;
    w.mem.Read(a, &v);
    return v;
}

// 0x0045BC10(rot, a, b): b - a turned by -rot (Y, Z, X) lies in front (z > 0)
bool InFront(const int rot[3], const float a[3], const float b[3]) {
    Mat4 m = Mat4::Identity();
    mx::RotY(m, -rot[1]);
    mx::RotZ(m, -rot[2]);
    mx::RotX(m, -rot[0]);
    const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float o[3];
    mx::Transform(m, d, o);
    return 0.0f < o[2];  // _DAT_004C436C
}

struct Lesson1A : EnemyTask {  // the 0x38-byte block +0x1310
    float point[3] = {};       // +0x00
    int count = 0;             // +0x0C spawned
    int civRun = 0;            // +0x10 civilians in a row
    int left = 0;              // +0x14 still to come
    int civLeft = 0;           // +0x18
    int enemyLeft = 0;         // +0x1C
    uint32_t listA = 0, listB = 0;  // +0x20 / +0x24 {record, resource list} pairs
    std::vector<int> orderA, orderB;  // +0x28 / +0x2C
    int state = 0;             // +0x30
    int timer = 0;             // +0x34
};

void TaskLesson1A(Task& t) {  // 0x004991B0: one enemy or civilian at a time, in a shuffled order
    World::Impl& w = *CurrentWorld();
    Lesson1A& a = t.As<Lesson1A>();
    const ExeImage& exe = w.exe;
    auto spawnEnemy = [&] {  // 0x004993F0
        --a.enemyLeft;
        if (0 <= a.enemyLeft && a.enemyLeft < static_cast<int>(a.orderA.size()))
            CreateFromRecord(w, Word(w, a.listA + static_cast<uint32_t>(a.orderA[a.enemyLeft]) * 8), false);
        a.civRun = 0;
    };
    auto spawnCiv = [&] {  // 0x004993C0
        --a.civLeft;
        if (0 <= a.civLeft && a.civLeft < static_cast<int>(a.orderB.size()))
            CreateFromRecord(w, Word(w, a.listB + static_cast<uint32_t>(a.orderB[a.civLeft]) * 8), true);
        ++a.civRun;
    };
    auto release = [&](uint32_t list) {  // 0x0041D690 for each pol of the list (ring type 4)
        for (uint32_t v; (v = Word(w, list)) != 0xFFFFFFFFu; list += 4) w.resQueue.push_back({ 0x53, v });
    };
    switch (a.state) {
    case 0:
        if (a.timer-- != 0) break;
        if (a.count == 0 || a.civLeft == 0) {
            spawnEnemy();
        } else if ((a.civLeft < 3 || a.civLeft + 1 < a.left) && 0 < a.enemyLeft) {
            if (1 < a.civRun || w.Rand(0x0049920D) % 3 != 0) spawnEnemy();
            else spawnCiv();
        } else {
            spawnCiv();
        }
        --a.left;
        ++a.count;
        a.state = 1;
        break;
    case 1:
        if (w.actor8E4C) a.state = 2;
        break;
    case 2: {
        if (w.liveEnemies == 0 && w.countA0E8 == 0) {
            if (a.left != 0) {
                a.state = 0;
                a.timer = static_cast<uint8_t>(exe.U32(0x005E4B30 + static_cast<uint32_t>(w.modes->lessonDiff)) & 0xFF);
            } else {
                a.state = 3;
            }
            break;
        }
        ActorTask* x = w.actor8E4C;
        if (!x || !Alive(w, x)) break;  // (the original reads the last updated actor's block)
        const EnemyTask* xe = dynamic_cast<const EnemyTask*>(x);
        // The leech uses the second skeleton system, not EnemyTask. It still
        // has to cross the same visibility and escape planes as the others.
        const float* pos = xe ? xe->pos : TrainBatPosition(*x);
        if (!pos) break;
        if (!(x->flags34 & 0x10000)) {
            if (InFront(a.rot, pos, a.pos)) {
                if (w.liveEnemies == 0) {
                    release(Word(w, a.listB + 4 + static_cast<uint32_t>(a.civLeft) * 8));
                } else {
                    release(Word(w, a.listA + 4 + static_cast<uint32_t>(a.enemyLeft) * 8));
                    w.runner->globals[tod::g::kCoinDrillResult] = 1;  // an enemy got through: the lesson is failed
                    a.state = 4;
                }
            }
        } else if (InFront(a.rot, pos, a.point)) {
            x->flags34 &= ~0x10000u;
        }
        break;
    }
    case 3:
        if (w.attackers == 0 && w.countA0E8 == 0) {
            w.runner->flags[0x02] = 1;  // 0x009C7202
            w.ts.KillCurrent();
        }
        break;
    default:
        w.ts.KillCurrent();
    }
    w.actor8E4C = nullptr;
}

struct Lesson1B : EnemyTask {
    int16_t until = 0;  // +0x11C camera tick
    int drillLimit = 240; // PC source 0x877064.
};

// 0x004995B0: the time left (minutes digit, the mark, two digits of hundredths)
void TimeDigits(World::Impl& w, int t) {
    const int cs = ((t % 0x3C) * 100) / 0x3C;
    Spr(w, 0x004995B0, (t / 0x3C) % 10 + 0xACF, 280.0f, 40.0f, Bits(0x3F4CCCCD), 1, 1, 0, 10);
    Spr(w, 0x004995B0, 0x643, 302.0f, 58.0f, Bits(0x3F4CCCCD), 1, Bits(0x3F19999A), 0, 10);
    Spr(w, 0x004995B0, cs / 10 + 0xACF, 324.0f, 40.0f, Bits(0x3F4CCCCD), 1, 1, 0, 10);
    Spr(w, 0x004995B0, cs % 10 + 0xACF, 352.0f, 40.0f, Bits(0x3F4CCCCD), 1, 1, 0, 10);
}

void TaskLesson1B(Task& t) {  // 0x00499530: the time left until camera tick +0x11C; enemies still up then: failed
    World::Impl& w = *CurrentWorld();
    Lesson1B& a = t.As<Lesson1B>();
    const int fail = static_cast<int16_t>(w.GlobalInt(tod::g::kCoinDrillResult, 0) & 0xFFFF);
    if (w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2) {
        // PC actor 1B shares the authored spawn/shuffle, while source 6D owns
        // the clock and failure display. The gun lesson's timer is unrelated.
        if (w.runner->camera.tick >= a.until) {
            ++w.typingDrillGame.reflexWaves; // source 0x834248, 0x4AA1C3.
            if (w.liveEnemies > 0) w.runner->globals[tod::g::kCoinDrillResult] = 1;
            w.ts.KillCurrent();
        } else if (fail == 1 || fail == 2) w.ts.KillCurrent();
        else {
            const int remaining=w.runner->waitCounter;
            if(remaining>a.drillLimit)w.runner->waitCounter=a.drillLimit;
            const float color=std::clamp((float(w.runner->waitCounter)-10.0f)/300.0f,0.0f,1.0f);
            for(void* target:w.actorSlots)if(target)static_cast<ActorTask*>(target)->typingFrameColor=color;
        }
        return;
    }
    if (w.runner->camera.tick < a.until) {
        if (fail != 1) {
            // (HOTD2's per-difficulty time limits {78, 72, 66, 60, 48}: no Tod_e table, the Tod drill computes its limit from the wave, above)
            static constexpr int kLimit[5] = { 0x4E, 0x48, 0x42, 0x3C, 0x30 };
            const int limit = kLimit[w.modes->lessonDiff < 0 || w.modes->lessonDiff > 4 ? 0 : w.modes->lessonDiff];
            int v = w.runner->waitCounter;  // 0x009C8904
            if (v < 0) v = limit;
            else if (limit < v) w.runner->waitCounter = v = limit;
            TimeDigits(w, v);
            return;
        }
    } else if (0 < w.liveEnemies) {
        w.runner->globals[tod::g::kCoinDrillResult] = 1;
    }
    w.ts.KillCurrent();
}

}  // namespace

// actor types 0x1A / 0x1B (trnevtbl): the lesson's spawners
bool SpawnLessonActor(World::Impl& w, Task& t, SpawnTask& s) {
    const SpawnRecord& r = s.rec;
    const uint32_t params = r.addr + 0x24;  // +0x130C (op 0x0C) / +0x1390 (op 0x0B): the record's parameter block
    if (r.type == 0x1A) {  // 0x00498FF0
        auto d = std::make_unique<Lesson1A>();
        Lesson1A& a = *d;
        memcpy(a.pos, r.pos, 12);
        memcpy(a.rot, r.rot, 12);
        a.listA = params;
        int nA = 0;
        while (Word(w, a.listA + static_cast<uint32_t>(nA) * 8) != 0xFFFFFFFFu && nA < 256) ++nA;
        a.listB = a.listA + 8 + static_cast<uint32_t>(nA) * 8;
        int nB = 0;
        while (Word(w, a.listB + static_cast<uint32_t>(nB) * 8) != 0xFFFFFFFFu && nB < 256) ++nB;
        a.enemyLeft = nA;
        a.civLeft = nB;
        a.left = nA + nB;
        const uint32_t pt = a.listB + 8 + static_cast<uint32_t>(nB) * 8;
        for (int k = 0; k < 3; ++k) {
            const uint32_t v = Word(w, pt + 4 * static_cast<uint32_t>(k));
            memcpy(&a.point[k], &v, 4);
        }
        a.orderA.resize(static_cast<size_t>(nA));
        for (int i = 0; i < nA; ++i) a.orderA[i] = i;
        if (1 < nA)
            for (int i = 1; i < nA; ++i) {
                const int k = w.Rand(0x004990C0) % (nA - 1);
                std::swap(a.orderA[i - 1], a.orderA[k]);
            }
        a.orderB.resize(static_cast<size_t>(nB));
        for (int i = 0; i < nB; ++i) a.orderB[i] = i;
        if (1 < nB)
            for (int i = 1; i <= nB; ++i) {
                const int k = w.Rand(0x00499120) % nB;
                std::swap(a.orderB[i - 1], a.orderB[k]);
            }
        // the pol files of the enemies' resource lists (0x0041D650, ring type 3), all but the first one in the order
        for (int i = nA - 2; i >= 0; --i)
            for (uint32_t l = Word(w, a.listA + static_cast<uint32_t>(a.orderA[i]) * 8 + 4), v;
                 (v = Word(w, l)) != 0xFFFFFFFFu; l += 4)
                w.resQueue.push_back({ 0x52, v });
        a.state = 0;
        a.timer = 0;
        w.rank = static_cast<uint8_t>(w.exe.U32(0x005E4B28 + static_cast<uint32_t>(w.modes->lessonDiff)) & 0xFF);  // 0x009C8E96
        w.actor8E4C = nullptr;
        d->fn = 0x004991B0;
        t.data = std::move(d);
        t.fn = TaskLesson1A;
        return true;
    }
    if (r.type == 0x1B) {  // 0x00499420
        auto d = std::make_unique<Lesson1B>();
        Lesson1B& a = *d;
        a.until = static_cast<int16_t>(r.state);
        d->fn = 0x00499530;
        t.data = std::move(d);
        t.fn = TaskLesson1B;
        const int failed = static_cast<int16_t>(w.GlobalInt(tod::g::kCoinDrillResult, 0) & 0xFFFF);
        const bool pcDrill = w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2;
        if (failed == 1 || (pcDrill && failed == 2)) {
            w.ts.KillCurrent();
            return true;
        }
        const uint32_t n = Word(w, params);
        int pick = 0;
        if (n != 0) pick = w.Rand(0x00499452) % static_cast<int>(n + 1);
        uint32_t list = Word(w, params + 4 + static_cast<uint32_t>(pick) * 4);
        std::vector<EnemyTask*> objs;
        for (uint32_t v; (v = Word(w, list)) != 0xFFFFFFFFu && objs.size() < 16; list += 4) objs.push_back(CreateFromRecord(w, v, false));
        list += 4;
        for (uint32_t v; (v = Word(w, list)) != 0xFFFFFFFFu && objs.size() < 16; list += 4) objs.push_back(CreateFromRecord(w, v, true));
        const int cnt = static_cast<int>(objs.size());
        for (int i = 0; i < cnt; ++i) {  // the positions shuffled
            const int k = w.Rand(0x004994BA) % cnt;
            EnemyTask* x = objs[i];
            EnemyTask* y = objs[k];
            if (!x || !y) continue;
            float keep[3];
            memcpy(keep, x->pos, 12);
            memcpy(x->pos, y->pos, 12);
            memcpy(y->pos, keep, 12);
        }
        if (pcDrill) { // PC 0x4AA098: authored wave difficulty and its word length.
            const int wave = w.typingDrillGame.reflexWaves;
            int limit = wave < 4 ? 240 : wave < 8 ? 200 : wave < 16 ? 180 : wave < 24 ? 160 : wave < 48 ? 140 : 120;
            const int selector = wave < 4 ? 50 : wave < 24 ? 100 : wave < 48 ? 200 : 300;
            const int phase = wave % 8;
            if (phase == 2 || (phase == 4 && pick == 0) || ((phase == 6 || phase == 7) && pick == 1))
                limit += wave < 24 ? 60 : wave < 36 ? 40 : wave < 48 ? 20 : 10;
            a.drillLimit = limit;
            w.runner->waitCounter = limit;
            w.TypingWords(-1,selector);
        }
        TaskLesson1B(t);
        return true;
    }
    return false;
}

// 0x00453B30 -> 0x00453AE0: the node model only (alt model / the actor's alpha as 0x004534A0 does)
void TrainPlainNode(World::Impl& w, EnemyTask& e, int idx, const Mat4& m) {
    const int model = e.anim.nodes[idx].model;
    if ((e.flags136C & 0x20) && w.altModels != 0) w.Draw(model, m, 8, -1.0f, true, idx);
    else if (e.flags1368 & 0x20) w.Draw(model, m, 8, e.alpha138C, false, idx);
    else w.Draw(model, m, 8, -1.0f, false, idx);
}

// =====================================================================================================================
// Komono kind 67 (generic ctor 0x00461CF0 case 0x43, training lesson 2): a swinging board (model 0x1A36, index 2:
// 0x1A35) carried along camera path 0x00595778[index] (0x196..0x198), with three barrels on it (task 0x004702E0,
// positions 0x00595780[index][3] * 0.25). The barrels are one-shot training barrels (skeleton 6, model 0x1A0F) or,
// for the middle one and by the difficulty 0x009C9118, normal two-shot barrels.
// =====================================================================================================================

namespace {

struct Komono67Task : ActorTask {  // 0x378 block (board and barrels)
    int8_t area = 0, areaCount = 0;  // +0x196 / +0x197
    int8_t group = 0;                // +0x194 (a broken barrel: 0x63)
    float pos[3] = {};               // +0x19C
    int rot[3] = {};                 // +0x1CC / +0x1D0 / +0x1D4
    int swayX = 0, swayZ = 0;        // +0x1D8 / +0x1E0
    int16_t model = 0;               // +0x28C
    int16_t idx = 0;                 // +0x290 board index
    int swing = 0;                   // +0x298
    float t = 0;                     // +0x2C0 path time
    int16_t hp = 0;                  // +0x11C
    int skel = 0;                    // +0x324
    float wpos[3] = {};              // +0x40 (barrels: world position)
    Mat4 mv = Mat4::Identity();      // +0x2E4 the last model-view
};

// 0x007DCD08[index]: the boards. A board removed by the area change keeps its block readable (the barrels read the
// freed block in the same frame), so the barrels read this copy.
struct Board67 {
    Mat4 mv = Mat4::Identity();
    int rotY = 0;
};
Board67 g_board67[3];

int8_t TabS8(const ExeImage& exe, uint32_t va) {
    int8_t b = 0;
    exe.Read(va, &b, 1);
    return b;
}

void Kill67(World::Impl& w, Komono67Task& k) {  // Actor_Destroy 0x00409CC0
    k.flags34 = (k.flags34 & ~1u) | 0x80018000u;
    for (World::Impl::Target& tg : w.targetCopy)
        if (tg.obj == &k) tg.obj = nullptr;
    w.ts.KillCurrent();
}

// 0x00470080
void TaskBoard67(Task& t) {
    World::Impl& w = *CurrentWorld();
    Komono67Task& k = t.As<Komono67Task>();
    if (w.runner->variant != k.area) {
        ++k.areaCount;
        w.ts.KillCurrent();  // Task_Kill 0x004A7040
        return;
    }
    float tg[3] = {};
    int roll = 0;
    float p[3] = { k.pos[0], k.pos[1], k.pos[2] };
    constexpr int sourceStart[3] = {64,116,320}; // PC 0x5B2548
    constexpr float sourceSpeed[3] = {269.0f,330.0f,240.0f}; // PC 0x5B2554
    const float pathTime = sourceStart[k.idx] + k.t;  // Tod_e 0x005B2548
    if (pathTime > 600.0f) { w.ts.KillCurrent(); return; }
    const int path = 0x1B8 + k.idx;  // Tod_e 0x005B2230[idx]
    if (!w.cameraBank.Evaluate(path, pathTime, p, tg, &roll, false))
        w.Note("komono 67: camera path not evaluated (0x004042D0)");
    k.pos[0] = p[0];
    k.pos[1] = p[1];
    k.pos[2] = p[2];
    {  // Tod_e 0x00461BA0: successful barrels accelerate the next pass.
        const int hits = static_cast<int16_t>(w.player[w.typingPlayer].hits);
        float divisor = 210.0f;
        if (hits + w.typingDrillGame.barrelsPassed >= 21) {
            if (hits < 180) {
                const float blend = hits * (1.0f / 180.0f);
                divisor = 200.0f * (1.0f - blend) + 130.0f * blend;
            } else divisor = 130.0f * (1.0f - (hits - 180) * (1.0f / 819.0f));
        }
        k.t += sourceSpeed[k.idx] / divisor;
    }
    k.swing += 0x180;
    k.swayX += 0x100;
    k.swayZ += 0x100;
    const float c = 0.15f;  // Tod_e 0x004DA4EC
    const double ang = static_cast<double>(static_cast<float>(static_cast<double>(k.swing) * mx::kToRad));
    const float sx = static_cast<float>(std::sin(ang) * c);
    const float cz = static_cast<float>(std::cos(ang) * c);
    const double amp = 640.0;  // Tod_e 0x004F4580
    const double ax = static_cast<double>(static_cast<float>(static_cast<double>(k.swayX) * mx::kToRad));
    k.rot[0] = static_cast<int>(static_cast<float>(std::sin(ax) * amp));  // __ftol
    const double az = static_cast<double>(static_cast<float>(static_cast<double>(k.swayZ) * mx::kToRad));
    k.rot[2] = static_cast<int>(static_cast<float>(std::cos(az) * amp));
    Mat4 r = Mat4::Identity();
    mx::RotY(r, k.rot[1]);
    mx::RotZ(r, k.rot[2]);
    mx::RotX(r, k.rot[0]);
    const float v[3] = { sx, 0.0f, cz };
    float off[3];
    mx::Transform(r, v, off);
    auto build = [&](Mat4 m) {
        mx::Translate(m, sx + k.pos[0], k.pos[1], cz + k.pos[2]);
        mx::RotY(m, k.rot[1]);
        mx::RotZ(m, k.rot[2]);
        mx::RotX(m, k.rot[0]);
        mx::Translate(m, -off[0], -off[1], -off[2]);
        mx::Scale(m, 2.5f, 2.5f, 2.5f);
        return m;
    };
    w.Draw(k.model, build(Mat4::Identity()));
    Mat4 mv = build(w.cam.view);
    mx::Scale(mv, 0.4f, 0.4f, 0.4f);
    k.mv = mv;
    if (k.idx >= 0 && k.idx < 3) {
        g_board67[k.idx].mv = mv;
        g_board67[k.idx].rotY = k.rot[1];
    }
}

// 0x004702E0
void TaskBarrel67(Task& t) {
    World::Impl& w = *CurrentWorld();
    Komono67Task& k = t.As<Komono67Task>();
    const Board67& b = g_board67[k.idx >= 0 && k.idx < 3 ? k.idx : 0];
    if (w.runner->variant != k.area) {
        ++k.areaCount;
        w.ts.KillCurrent();
        return;
    }
    const bool pcDrill = w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2;
    if (pcDrill) { // PC 0x461EC0 uses last frame's view x, before rebuilding its matrix.
        constexpr float wordRight[3] = {30.0f,45.0f,45.0f};
        constexpr float passedAt[3] = {40.0f,-55.0f,-55.0f};
        if (k.viewPos[0] > -40.0f && k.viewPos[0] < wordRight[k.idx])
            k.typingFlags = (k.typingFlags & ~0x400u) | 0x8000u;
        else k.typingFlags = (k.typingFlags & ~0x8000u) | 0x400u;
        if (std::fabs(k.viewPos[0] - passedAt[k.idx]) <= 1.0f) {
            ++w.typingDrillGame.barrelsPassed;
            Kill67(w,k);
            return;
        }
    }
    const uint32_t f = k.flags34;
    if (f & 8) {
        w.SpawnSmoke(k.viewPos[2], k.pos[2]);  // 0x00465860
        if (k.hp == 1) {
            w.Sound(0x1A16A9);
            k.group = 0x63;
            SpawnBarrelPiecesFrom(w, k.idx, k.group, k.skel, k.mv);  // 0x00465170
            int p;                                                   // 0x004650F0(flags, 0)
            if ((f & 2) && (f & 4)) p = w.Rand(0x00465106) & 1;
            else p = (f & 2) ? 0 : 1;
            if (w.GlobalInt(tod::g::kHitsNotCounted, 0) == 0 || w.runner->cfg.gameType == 2) ++w.player[p].hits;
            Kill67(w, k);
            return;
        }
        if (k.hp == 2) {
            k.flags34 &= ~8u;
            w.Sound(0x1A16A9);
            --k.hp;
            k.model = 0x1A9A;  // Tod_e id (HOTD2 0x19E6)
            k.rot[1] = b.rotY + 0x8000;
        }
    }
    k.flags34 &= ~6u;
    Mat4 top = w.cam.inverse;  // 0x004A9230(camera matrix 0x009A6040)
    mx::MulLeft(top, b.mv);    // x the board's model-view
    mx::Translate(top, k.pos[0], k.pos[1], k.pos[2]);
    mx::RotZ(top, k.rot[2]);
    mx::RotY(top, k.rot[1]);
    mx::RotX(top, k.rot[0]);
    mx::GetTranslation(top, k.wpos);  // +0x40
    w.Draw(k.model, top);
    Mat4 mv = w.cam.view;
    mx::MulLeft(mv, top);
    k.mv = mv;
    const float p[3] = { k.wpos[0], k.wpos[1] + 5.0f, k.wpos[2] };  // Tod_e 0x004DA6BC
    mx::Transform(w.cam.view, p, k.viewPos);
    w.RegisterTarget(&k);  // 0x00405160 (+0x32C == 0)
}

}  // namespace

// 0x00461CF0 case 0x43
void SpawnKomono67(World::Impl& w, const SpawnRecord& r) {
    const ExeImage& exe = w.exe;
    Komono67Task* k = w.NewTask<Komono67Task>(TaskBoard67, 0x00470080);
    memcpy(k->pos, r.pos, 12);
    memcpy(k->rot, r.rot, 12);
    k->area = static_cast<int8_t>(w.runner->variant);
    k->hp = static_cast<int16_t>(r.state);
    k->flags34 = 0x80000001u;
    k->swing = w.Rand(0x0046252F) & 0xFFFF;  // +0x298
    k->swayX = w.Rand(0x00462548) & 0xFFFF;  // +0x1D8
    k->swayZ = w.Rand(0x00462561) & 0xFFFF;  // +0x1E0
    const int idx = r.ParamS8(0);             // +0x1F4
    k->rot[1] = idx == 0 ? 0x4000 : 0xC000;
    k->idx = static_cast<int16_t>(idx);
    k->model = idx == 2 ? 0x1AE9 : 0x1AEA;  // Tod_e ids (HOTD2 0x1A35 / 0x1A36)
    if (idx < 0 || idx > 2) {
        w.Note("komono 67 index " + std::to_string(idx) + " out of the table");
        return;
    }
    g_board67[idx] = Board67{};
    const float s = 0.25f;  // Tod_e 0x004DA55C
    const int d = w.runner->cfg.playerVariant;  // 0x009C9118
    const bool pcDrill = w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2;
    // Tod_e 0x004F4448: barrels per board {4, 5, 3}; 0x005B2238: five local slots {s8 x, y, z} per board (Tod_e ctor 0x004543E0 case 0x43).
    const int count = TabS8(exe, 0x004F4448 + static_cast<uint32_t>(idx));
    for (int i = 0; i < count; ++i) {
        Komono67Task* c = w.NewTask<Komono67Task>(TaskBarrel67, 0x004702E0);
        c->area = static_cast<int8_t>(w.runner->variant);
        c->idx = static_cast<int16_t>(idx);
        const uint32_t e = 0x005B2238 + static_cast<uint32_t>(i + idx * 5) * 3;
        for (int axis=0;axis<3;++axis)
            c->pos[axis] = static_cast<float>(TabS8(exe,e+axis)) * s;
        c->radius = 5.0f;
        c->flags34 = 1;
        (void)d;  // (HOTD2's two-shot "normal" barrels by difficulty: Tod_e's barrels are all one-hit, skeleton 6)
        const bool normal = false;
        if (pcDrill) {
            c->typingOriginType = 0x41;
            c->typingOriginKind = 67;
            c->typingFlags = 0x14;
            c->typingWordStyle = 0;
        }
        c->hp = normal ? 2 : 1;
        c->skel = normal ? 0 : 6;
        c->model = normal ? 0x1A9C : 0x1AC3;  // Tod_e ids (HOTD2 0x19E8 / 0x1A0F)
    }
}

// Source training barrels are independent one-key actors, not generic scenery.
bool TypingDrillProp(World::Impl& w, ActorTask& actor, TypingTargetSpec& out, bool complete) {
    if(TypingDrillCoin(w,actor,out,complete))return true;
    if(auto* citizen=dynamic_cast<CivTask*>(&actor)) {
        if(!(w.cfg.portTyping&&w.cfg.eventMode==7&&w.cfg.gameType==2) || w.typingDrillGame.exercise!=4)return false;
        if(citizen->flags34&0x04008100u)return true;
        out.node=2;out.retain=true;out.token=0x1B0010u;
        memcpy(out.view,citizen->viewPos,12);
        if(complete) {
            TypingDeliver(*citizen,2);citizen->typingStrike=false;
            w.runner->globals[tod::g::kCoinDrillResult]=2;
            TypingDrillGameCivilianHit(w);
        }
        return true;
    }
    auto* barrel = dynamic_cast<Komono67Task*>(&actor);
    if (!barrel || barrel->fn != 0x004702E0 ||
        !(w.cfg.portTyping && w.cfg.eventMode == 7 && w.cfg.gameType == 2)) return false;
    if (barrel->hp < 1 || (barrel->flags34 & 0x8000u)) return true;
    out.node = 1;
    out.projectile = true;
    out.token = 0x674300u;
    memcpy(out.view,barrel->viewPos,12);
    if (complete) { TypingDeliver(*barrel,1); barrel->typingStrike = false; }
    return true;
}

}  // namespace game
