// game::World - the generic komono kinds 67 / 68 / 73..76 of the stage scripts (0x00461CF0): kinds 74..76 remove
// themselves (74 / 75 set the event flags 0x13 / 0x14 first), kind 73 is a target at the start of camera path 0x179.

#include <cmath>
#include <cstring>

#include "game/camera_ids.h"
#include "game/mstack.h"
#include "game/world_modes.h"

namespace game {

namespace {

struct KomonoTask : ActorTask {  // the 0x378-byte komono block
    int8_t state = 0;              // +0x192
    int8_t slot = 0;               // +0x194
    int8_t area = 0, areaCount = 0;  // +0x196 / +0x197
    float pos[3] = {};             // +0x19C
    int rot[3] = {};               // +0x1CC / +0x1D0 / +0x1D4
    int16_t model = 0;             // +0x28C
    float vy = 0;                  // +0x2C0 (kind 73: the position along camera path 0x179)
    int16_t life = 0;              // +0x11C
    int kind = 0;
};

void Destroy(World::Impl& w, ActorTask& a) {  // Actor_Destroy 0x00409CC0
    a.flags34 = (a.flags34 & ~1u) | 0x80018000u;
    for (World::Impl::Target& tg : w.targetCopy)
        if (tg.obj == &a) tg.obj = nullptr;
    w.ts.KillCurrent();
}

void TaskKomonoModes(Task& t) {
    World::Impl& w = *CurrentWorld();
    KomonoTask& k = t.As<KomonoTask>();
    if (k.kind == 74 || k.kind == 75 || k.kind == 76) {
        if (k.kind == 74) {
            if (w.runner->variant != k.area) {
                if (k.life < ++k.areaCount) {
                    Destroy(w, k);
                    return;
                }
                k.area = static_cast<int8_t>(w.runner->variant);
            }
            w.runner->flags[0x13] = 1;  // 0x009C7213
        }
        if (k.kind == 75) w.runner->flags[0x14] = 1;  // 0x009C7214
        Destroy(w, k);
        return;
    }
    // kind 73 (0x00470B70)
    if (w.gameMode == 5) {
        Destroy(w, k);
        return;
    }
    if (w.runner->variant != k.area) {
        if (k.life < ++k.areaCount) {
            w.ts.KillCurrent();  // Task_Kill 0x004A7040
            return;
        }
        k.area = static_cast<int8_t>(w.runner->variant);
    }
    k.flags34 &= ~6u;
    float tg[3] = {};
    int roll = 0;
    if (w.cameraBank.Evaluate(PathKey(w.typingReferenceActive, 0x179), k.vy, k.pos, tg, &roll, false)) {  // 0x004042D0(0x179, +0x2C0)
        for (int i = 0; i < 3; ++i) k.rot[i] = static_cast<int>(tg[i]);
    }
    Mat4 m = Mat4::Identity();
    mx::Translate(m, k.pos[0], k.pos[1], k.pos[2]);  // (+0x1C8 = 0 added to z)
    mx::RotZ(m, k.rot[2]);
    mx::RotY(m, k.rot[1]);
    mx::RotX(m, k.rot[0]);
    w.Draw(0x1925, m, 8, -1.0f, w.altModels != 0);
    const float p[3] = { k.pos[0], k.pos[1] + 8.0f, k.pos[2] };
    mx::Transform(w.cam.view, p, k.viewPos);  // 0x004A8A80 on the camera
    w.RegisterTarget(&k);                     // 0x00405160
}

}  // namespace

// 0x00461CF0 for the generic komono kinds 67 / 68 / 73..76 (false: another kind)
bool SpawnKomonoModes(World::Impl& w, const SpawnRecord& r, int kind) {
    if (kind == 67) {  // 0x00461CF0 case 0x43 (world_modes_train.cpp)
        SpawnKomono67(w, r);
        return true;
    }
    if (kind != 73 && kind != 74 && kind != 75 && kind != 76) return false;
    static const uint32_t kFn[4] = { 0x00470B70, 0x00470E20, 0x004710C0, 0x00471330 };
    KomonoTask* k = w.NewTask<KomonoTask>(TaskKomonoModes, kFn[kind - 73]);
    k->kind = kind;
    memcpy(k->pos, r.pos, 12);
    memcpy(k->rot, r.rot, 12);
    k->model = static_cast<int16_t>(r.state);
    k->life = static_cast<int16_t>(r.state);
    k->area = static_cast<int8_t>(w.runner->variant);
    k->flags34 = 0x80000001u;
    k->radius = kind == 73 ? 12.0f : kind == 74 ? 9.0f : 3.0f;  // +0x124 (cases 0x49 / 0x4A / 0x4B / 0x4C)
    return true;
}

}  // namespace game
