// game::World - vehicle (actor type 0x13, world_st3_vehicle.cpp) motions first reached in stage 4 (Tod_e dispatcher table):
// mode 2 = 0x0042DBD0 (the boss's truck on camera path 0x197, its doors 0x983 / 0x984 swinging open), mode 3 =
// fade out to 0.7 and back (draw mode 9), mode 4 = 0x0042DF70 (path 0x198 with a fire), mode 5 = 0x0042E1E0 (path 0x199).
// Verification: the old stage4b note (removed).

#include <cmath>
#include <cstring>

#include "game/mstack.h"
#include "game/world_internal.h"

namespace game {

namespace {

float F32(const ExeImage& exe, uint32_t va) {
    float f = 0;
    exe.Read(va, &f, 4);
    return f;
}

// the running camera as the Tod_e script id (the bank may run a camera as 0x4000 + id)
int TodCamId(int running) { return running >= 0x4000 ? running - 0x4000 : running; }

float Bits(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

int AsInt(float f) {
    int i;
    memcpy(&i, &f, 4);
    return i;
}
float AsFloat(int i) {
    float f;
    memcpy(&f, &i, 4);
    return f;
}

// 0x00440130(obj, path, tick): Cam_Evaluate 0x004042D0 into the position and angles (+0x40 / +0x64)
void PathPose(World::Impl& w, EnemyTask& v, int path, int tick) {
    float p[3] = {}, tg[3] = {};
    int roll = 0;
    if (!w.cameraBank.Evaluate(path, static_cast<float>(tick), p, tg, &roll, false)) {  // 0x0042D460
        w.Note("camera path " + std::to_string(path) + " not evaluated (0x004042D0)");
        return;
    }
    memcpy(v.pos, p, 12);
    for (int k = 0; k < 3; ++k) v.rot[k] = static_cast<int>(tg[k]);
}

Mat4 Frame(const EnemyTask& v) {  // translate, RotX(+0x64), RotZ(+0x6C), RotY(+0x68)
    Mat4 m = Mat4::Identity();
    mx::Translate(m, v.pos[0], v.pos[1], v.pos[2]);
    mx::RotX(m, v.rot[0]);
    mx::RotZ(m, v.rot[2]);
    mx::RotY(m, v.rot[1]);
    return m;
}

// 0x0042DBD0 (mode 2): data {door yaw 0x983, door yaw 0x984, step}
void Motion2(World::Impl& w, EnemyTask& v, int mode, int16_t& state, int* d) {
    const CameraDirector& cd = w.runner->camera;
    switch (state) {
    case 0:
        if (mode == 9) {
            PathPose(w, v, 0x197, 0x168);
            d[0] = w.exe.S16(0x0059CA1C) + 0xC000;
            d[1] = 0xC000 - w.exe.S16(0x0059CA1C);
            if (TodCamId(cd.camId) == 0xCD) v.rot[1] += 0x8000;
            state = 4;
            break;
        }
        d[1] = 0xC000;
        d[0] = 0xC000;
        d[2] = 0;
        ++state;
        [[fallthrough]];
    case 1:
        if (cd.tick < 0xBE) {
            PathPose(w, v, 0x197, 0xBE);
        } else if (cd.tick < 0x169) {
            if (cd.tick == 0x15E) w.Sound(0xB16A9);
            PathPose(w, v, 0x197, cd.tick);
        } else {
            PathPose(w, v, 0x197, 0x168);
            ++state;
        }
        if (TodCamId(cd.camId) == 0xCB) v.rot[1] += 0x8000;
        break;
    case 2:
        if ((TodCamId(cd.camId) == 0xC4 || TodCamId(cd.camId) == 0xCC) && 0xFA <= cd.tick) {
            w.Sound(0x2316A9);
            ++state;
        }
        break;
    case 3: {
        const int i = d[2];
        const int a = w.exe.S16(0x0059C9A8 + static_cast<uint32_t>(i) * 2);
        d[0] = a + 0xC000;
        d[1] = 0xC000 - a;
        d[2] = i + 1;
        if (0x3A < static_cast<unsigned>(i + 1)) ++state;
        break;
    }
    default:
        break;
    }
    const Mat4 f = Frame(v);
    Mat4 m = f;
    mx::Translate(m, Bits(0x41DDA3D7), Bits(0xC1F0A234), Bits(0xC1C6D326));
    mx::RotY(m, d[0]);
    w.Draw(0x983, m);
    m = f;
    mx::Translate(m, Bits(0x41DDA3D7), Bits(0xC1F0A234), Bits(0x41C96F69));
    mx::RotY(m, d[1]);
    w.Draw(0x984, m);
}

// (mode 3): data {counter 0x989.., timer}; fades (ctl +0x18) to 0.7, holds until camera tick 0x1DF + 0xB9
// frames, back to 1, then the task ends; draw mode 9 after the first frame
int Motion3(World::Impl& w, int16_t& state, float& alpha, uint8_t& drawMode, int* d) {
    drawMode = 9;
    switch (state) {
    case 0:
        d[0] = 0x989;
        ++state;
        alpha = 1.0f;
        w.Sound(0x2F1BA9);
        drawMode = 8;
        return 1;
    case 1:
        if (d[0] < 0x98E) {
            ++d[0];
            return 1;
        }
        break;
    case 2: {
        const float a = alpha - F32(w.exe, 0x004DBC78);
        alpha = a;
        if (a <= F32(w.exe, 0x004E2174)) {
            alpha = Bits(0x3F333333);
            ++state;
        }
        return 1;
    }
    case 3:
        if (0x1DE < w.runner->camera.tick) {
            d[1] = 0xB9;
            ++state;
        }
        return 1;
    case 4: {
        const int t = d[1];
        d[1] = t - 1;
        if (t == 0) ++state;
        return 1;
    }
    case 5: {
        const float a = alpha + F32(w.exe, 0x004DBC78);
        alpha = a;
        if (a < 1.0f) return 1;
        alpha = 1.0f;
        break;
    }
    case 6:
        if (0x989 < d[0]) {
            --d[0];
            return 1;
        }
        break;
    case 7:
        w.ts.KillCurrent();  // Task_Kill 0x004A7040
        return 2;
    default:
        drawMode = 8;
        return 1;
    }
    ++state;
    return 1;
}

// 0x0042DF70 (mode 4): path 0x198 with the fire (states 0 / 1); states 2..6 just count up (nothing else is run)
void Motion4(World::Impl& w, EnemyTask& v, int mode, int16_t& state, int16_t& model, int* d) {
    const int tick = w.runner->camera.tick;
    const int end = static_cast<int>(w.exe.U32(0x00593800));
    auto offset = [&] {
        v.pos[0] = v.pos[0] - F32(w.exe, 0x004E2184);
        v.pos[1] = v.pos[1] - F32(w.exe, 0x004E2180);
        v.pos[2] = v.pos[2] + F32(w.exe, 0x004E217C);
    };
    switch (state) {
    case 0:
        d[0] = 0x15;
        d[1] = 500;
        d[0x15] = 0x1E36;
        if (mode == 7) {
            PathPose(w, v, 0x198, end);
            offset();
            state = 2;
            break;
        }
        w.Sound(0x1A1BA9);
        ++state;
        [[fallthrough]];
    case 1: {
        if (w.shakeTimer < 0x1E) w.shakeTimer = 0x28;  // 0x00A3702C
        PathPose(w, v, 0x198, tick);
        if (tick == end - 0x1E) {
            w.Sound(0x1B1BA9);
            w.Sound(0x1C1BA9);
        }
        if (end <= tick) ++state;
        offset();
        float s;
        if (tick < 100) s = static_cast<float>(tick) * F32(w.exe, 0x004DB158);
        else if (tick < 0x96) s = 10.0f;
        else s = (static_cast<float>(end - tick) / static_cast<float>(end - 0x96)) * F32(w.exe, 0x004E2178) + F32(w.exe, 0x004DA4C4);
        Mat4 m = Mat4::Identity();
        mx::Translate(m, Bits(0xC1C80000), Bits(0x422C0000), Bits(0xC4CB2000));
        mx::RotY(m, w.cam.yaw);  // 0x00A101D0[context]
        mx::Translate(m, 0.0f, s + s, 0.0f);
        mx::Scale(m, 30.0f, s, 1.0f);
        w.Draw(d[0x15], m);
        if (0x1E3F < ++d[0x15]) d[0x15] = 0x1E36;
        break;
    }
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
        ++state;
        break;
    default:
        break;
    }
    if (tick == 0x38E) model = 0x985;
}

// 0x0042E1E0 (modes 5 / 8; mode 8 = boss mode's stage-4 scene 29 start, at the path's end): path 0x199 with the fire;
// states 2..6 just count up
void Motion5(World::Impl& w, EnemyTask& v, int mode, int16_t& state, int* d) {
    const int tick = w.runner->camera.tick;
    const int end = static_cast<int>(w.exe.U32(0x00593804));
    auto offset = [&] {
        v.pos[0] = v.pos[0] + F32(w.exe, 0x004E218C);
        v.pos[2] = v.pos[2] + F32(w.exe, 0x004E2188);
    };
    switch (state) {
    case 0:
        d[0] = 0x18;
        d[1] = 499;
        d[0x15] = 0x1E36;
        if (mode == 8) {
            PathPose(w, v, 0x199, end);
            offset();
            state = 2;
            return;
        }
        w.Sound(0x1A1BA9);
        ++state;
        [[fallthrough]];
    case 1: {
        if (w.shakeTimer < 0x1E) w.shakeTimer = 0x28;  // 0x00A3702C
        PathPose(w, v, 0x199, tick);
        if (tick == end - 0x1E) {
            w.Sound(0x1B1BA9);
            w.Sound(0x1C1BA9);
        }
        if (end <= tick) ++state;
        offset();
        float s;
        if (tick < 100) s = static_cast<float>(tick) * F32(w.exe, 0x004DB158);
        else if (tick < 0x96) s = 10.0f;
        else s = (static_cast<float>(end - tick) / static_cast<float>(end - 0x96)) * F32(w.exe, 0x004E2178) + F32(w.exe, 0x004DA4C4);
        Mat4 m = Mat4::Identity();
        mx::Translate(m, Bits(0xC3B18000), Bits(0x422C0000), Bits(0xC4CB2000));
        mx::RotY(m, w.cam.yaw);  // 0x00A101D0[context]
        mx::Translate(m, 0.0f, s + s, 0.0f);
        mx::Scale(m, 30.0f, s, 1.0f);
        w.Draw(d[0x15], m);
        if (0x1E3F < ++d[0x15]) d[0x15] = 0x1E36;
        return;
    }
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
        ++state;
        return;
    default:
        return;
    }
}

}  // namespace

int World::Impl::VehicleMotionSt4(EnemyTask& v, int mode, int16_t& state, float& alpha, int16_t& model, uint8_t& drawMode,
                                  int* data) {
    (void)AsInt;
    (void)AsFloat;
    if (static const bool runLog = getenv("TOD_RUNLOG") != nullptr; runLog) {  // debug: first call per vehicle mode / state
        static std::set<std::pair<int, int>> seen;
        if (seen.insert({ mode, state }).second)
            fprintf(stderr, "VEHMODE mode %d state %d frame %d stage %d scene %d cam %X tick %d\n", mode, state, frame, cfg.eventMode, runner->scene,
                    runner->camera.camId, runner->camera.tick);
    }
    switch (mode) {
    case 2:
    case 9:
        Motion2(*this, v, mode, state, data);
        return 1;
    case 3:
        return Motion3(*this, state, alpha, drawMode, data);
    case 4:
    case 7:
        Motion4(*this, v, mode, state, model, data);
        return 1;
    case 5:
    case 8:
        Motion5(*this, v, mode, state, data);
        return 1;
    default:
        return 0;
    }
}

}  // namespace game
