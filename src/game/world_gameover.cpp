// game::World - the game-over screen (game mode 7, 0x00460960) from the frame after the switch to the title switch.
// Spec and verification: the old twoplayer note (removed) section 5. CONFIRMED = code read + frame-exact against
// build\scene_capture_play1full.txt / play2full.txt (task list, draws, camera); CODE = read, not exercised.
//
// Sub-states (0x009C90A4):
//   0  setup: Mem_Init, resources (pol 0x4D, motions 0x25..0x27; pol 0x4E queued), players' point / angles 0,
//      Task_InitRoot(0x00460BB0): camera task 0x00460E60 (camera path 0x1F), rail + bodies 0x00414F20, player tasks
//      0x00414ED0, count task 0x00414FB0; players in state 4 -> state 6 (0x00414420: death motion 0x004EC8B4[p]);
//      timer 0x009CA0F8 = 200
//   1  tasks; reload (P1 bit 2 / P2 0x20000) with timer < 0xA5 skips; timer 0 -> 2
//   2  Task_InitRoot(0x00460CA0): camera reset + views, "GAME OVER" text task 0x00460CD0; timer 0xB4
//   3  tasks; reload with timer < 0xAF skips; timer 0 -> 4 (game types 2 / 3: back to mode 6, not modelled)
//   4  map screen setup 0x00460F00 (route record 0x009A5920), Task_InitRoot(0x00460FF0)
//   5  map screen 0x004610F0: tasks; reload or the walk's end (0x007DCCE4 = -1) -> Game_SetState(3) (title)

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/mstack.h"
#include "game/world_internal.h"
#include "game/world_tod_menu.h"
#include "game/typing_report.h"

namespace game {

namespace {

float F32(const ExeImage& exe, uint32_t va) {
    float f = 0;
    exe.Read(va, &f, 4);
    return f;
}

struct GoCameraTask : WTask {  // 0x00460E60 (task block 0x58)
    int tick = 0;              // +0x50
};
struct GoTextTask : WTask {    // 0x00460CD0 (block 0x38)
    int counter = 0;           // +0x34
};

}  // namespace

// Sprite effect task 0x00499CE0 (created by 0x00499C60): one 2D sprite with a scale / alpha animation; drawn through
// 0x00499F00 (HUD sprite, WorldHud::effects). The same update as the HUD port's game::SpriteFx (hud.h; the game library
// cannot use game_hud, which links it).
struct SpriteFxTask : WTask {
    WorldHud::Effect e;
    int counter = 0;           // +0x38
    int duration = 0;          // +0x3C
    int scaleMode = 0;         // +0x40
    int alphaMode = 0;         // +0x44
    float alphaStep = 0;       // +0x5C
};

// 0x00499C60(id, x, y, sx, sy, alpha, duration, scaleMode, alphaMode)
void World::Impl::SpawnSpriteFx(int id, float x, float y, float sx, float sy, float alpha, int duration, int scaleMode,
                                int alphaMode) {
    SpriteFxTask* t = NewTask<SpriteFxTask>(WorldTramp<&Impl::TaskSpriteFx>, 0x00499CE0);
    t->e.sprite = id;
    t->e.x = x;
    t->e.y = y;
    t->e.sx = sx;
    t->e.sy = sy;
    t->e.alpha = alpha;
    t->duration = duration;
    t->scaleMode = scaleMode;
    t->alphaMode = alphaMode;
    t->counter = 0;
    t->alphaStep = alphaMode == 0 ? alpha * F32(exe, 0x004DB32C) : alpha / static_cast<float>(duration);
}

// 0x00499CE0
void World::Impl::TaskSpriteFx(Task& t) {
    SpriteFxTask& s = t.As<SpriteFxTask>();
    WorldHud::Effect& e = s.e;
    if (typingReferenceActive) {  // Tod_e 0x004AAB00 -> 0x004AAD10: the sprite is a Tod sprite id, centred (flags 0xA), depth 1.0
        const size_t n = hudSprites.size();
        TodSprite(e.sprite, e.x, e.y, 1.0f, 0xA, e.alpha);
        if (hudSprites.size() > n) { hudSprites.back().sx = e.sx; hudSprites.back().sy = e.sy; }
    } else
    hudEffects.push_back(e);  // 0x00499F00(id, x, y, 1.0, sx, sy, alpha)
    const float dur = static_cast<float>(s.duration);
    const float k380 = F32(exe, 0x004DA4F0), kcc8 = F32(exe, 0x004DB158);
    switch (s.scaleMode) {
    case 1:
        e.sx = e.sx - k380 / dur;
        e.sy = e.sy + k380;
        break;
    case 2: case 3: {
        const float f = (s.scaleMode == 2 ? k380 : F32(exe, 0x004DA6BC)) / dur;
        e.sx -= f;
        e.sy -= f;
        break;
    }
    case 4: {
        const float f = k380 / dur;
        e.sx = f + e.sx;
        e.sy = f + e.sy;
        [[fallthrough]];
    }
    case 5: {
        const float f = F32(exe, 0x004DA4C4) / dur;
        e.sx = f + e.sx;
        e.sy = f + e.sy;
        break;
    }
    default: break;
    }
    const int c = s.counter, d = s.duration;
    bool kill = false;
    switch (s.alphaMode) {
    case 0:
        if (c <= d - 10) break;
        e.alpha -= kcc8;
        kill = c > d;
        break;
    case 1:
        e.alpha -= s.alphaStep;
        if (e.alpha < F32(exe, 0x004DA49C)) e.alpha = 0;
        kill = d < c;
        break;
    case 2:
        if (c < 0x32) e.alpha += F32(exe, 0x004DB484);
        if (d - 0x14 < c) e.alpha -= F32(exe, 0x004DA4E0);
        kill = c > d;
        break;
    case 3: case 8:
        kill = d < c;
        break;
    case 4:
        if (c < 0x3C) e.alpha += F32(exe, 0x004DA598);
        if (d - 0x1E < c) e.alpha -= F32(exe, 0x004DBC4C);
        kill = d < c;
        break;
    case 5:
        if (c < 10) e.alpha += kcc8;
        if (d - 10 < c) e.alpha -= kcc8;
        kill = d < c;
        break;
    case 6:
        if (c < 10) e.alpha += kcc8;
        kill = d < c;
        break;
    case 7:
        if (d - 0x1E < c) e.alpha -= F32(exe, 0x004DBC4C);
        kill = c > d;
        break;
    default: break;
    }
    if (kill) ts.KillCurrent();  // Task_Kill 0x004A7040
    ++s.counter;
}

// 0x004021D0: every context's position / target = 0 (a block of zeros in the exe), tick 0, 0x00403BA0, active context 0,
// Cam mode 0/0 (0x00403BD0: rail = 0x0041EBB0), 0x009C6F2C / 2D / 0x009C6FD8 cleared, lights 0x0041DBA0 (renderer)
void World::Impl::CameraReset() {
    CameraDirector& c = runner->camera;
    for (CameraContext& x : c.ctx) {  // pos, pitch, yaw, roll and target all start at zero
        for (int k = 0; k < 3; ++k) x.pos[k] = x.target[k] = 0.0f;
        x.pitch = x.yaw = x.roll = 0;
    }
    c.tick = 0;
    c.ctx2Mode = 0;
    c.activeCtx = 0;
    c.SetMode(0, 0);
    c.returning = c.settled = false;
    c.lookTableOn = 0;
    // Env_InitBlock 0x0041DBA0 on both env blocks, then 0x0041DC70 / 0x0041DCC0 (renderer state, world_light.cpp)
    env.ResetBlocks();
    lightDir0[0] = lightDir0[1] = 0;
    LightScene();
}

// Cam_BuildViews 0x00401F40 (matrix part + the mode commit and 0x009A5900 bit 0 at its end)
void World::Impl::BuildViews() {
    CameraDirector& c = runner->camera;
    BuildContextViews(c.ctx, c.activeCtx & 3, shake);
    c.modeCur = c.modeReq;
    c.subCur = c.subReq;
    if (c.modeCur == 1 && gameMode != 5 && (flags5900 & 0x30) == 0) flags5900 &= ~1u;
    else flags5900 |= 1;
    UpdateCamera();
}

// 0x00460E60: Hod2 game-over camera (cp_gmovr at the task's tick, from 10); Tod_e has no such camera (gameover-ids.md)
void World::Impl::TaskGoCamera(Task& t) {
    GoCameraTask& g = t.As<GoCameraTask>();
    CameraDirector& c = runner->camera;
    c.tick = g.tick;  // 0x009A6110
    CameraContext& x = c.ctx[0];
    float pos[3], tg[3];
    int roll = 0;
    if (cameraBank.Evaluate(0x2F, static_cast<float>(c.tick), pos, tg, &roll, false)) {  // Hod2 path only (not used with the typing reference): Tod_e's game-over scene (0x4518F0) has no camera call at all (cp_gmovr 0x2F is not evaluated by it); see docs/tod-parity/phase3/gameover-ids.md
        memcpy(x.pos, pos, 12);
        memcpy(x.target, tg, 12);
    }
    ++g.tick;
    ContextLookAngles(x, x.target, 0);  // 0x00403AC0
    BuildViews();
}

// 0x00460CD0: the "GAME OVER" letters (sprite effects 0x43A..0x43D), 0xA5 frames.
// Typing build (Tod_e text task 0x451B90, created by the sub-state 2 root 0x451B50): the same effect task 0x4AAA80 with the Tod
// sprites 0x4A7..0x4AA (file 0x172, tables 0x5BC050/0x5BFE20); counters 0 / 0x122 / 0x127 / 0x12C / 0x131 / 0x136 / 0x13B,
// the task is killed at 0x159 (0x451D0F -> 0x4BDCE0). Arguments (id, x, y, sx, sy, alpha, duration, scale mode, alpha mode)
// are read off the push sequences at 0x451B9C..0x451CFE.
void World::Impl::TaskGoText(Task& t) {
    GoTextTask& g = t.As<GoTextTask>();
    if (typingReferenceActive) {
        switch (g.counter) {
        case 0x000: SpawnSpriteFx(0x4A7, 320.0f, 240.0f, 1.0f, 1.0f, 0.0f, 0x12C, 0, 2); break;
        case 0x122: SpawnSpriteFx(0x4A8, 340.0f, 260.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
        case 0x127: SpawnSpriteFx(0x4A9, 310.0f, 250.0f, 2.0f, 1.5f, 1.0f, 0x14, 0, 0); break;
        case 0x12C: SpawnSpriteFx(0x4AA, 320.0f, 230.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
        case 0x131: SpawnSpriteFx(0x4A8, 290.0f, 210.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
        case 0x136: SpawnSpriteFx(0x4AA, 350.0f, 270.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
        case 0x13B: SpawnSpriteFx(0x4A7, 320.0f, 240.0f, 1.0f, 1.0f, 1.0f, 0x14, 1, 1); break;
        default: break;
        }
        if (g.counter == 0x159) ts.KillCurrent();
        ++g.counter;
        return;
    }
    switch (g.counter) {
    case 0x00: SpawnSpriteFx(0x43A, 320.0f, 240.0f, 1.0f, 1.0f, 0.0f, 0x82, 0, 2); break;
    case 0x78: SpawnSpriteFx(0x43B, 340.0f, 260.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
    case 0x7D: SpawnSpriteFx(0x43C, 310.0f, 250.0f, 2.0f, 1.5f, 1.0f, 0x14, 0, 0); break;
    case 0x82: SpawnSpriteFx(0x43D, 320.0f, 230.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
    case 0x87: SpawnSpriteFx(0x43B, 290.0f, 210.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
    case 0x8C: SpawnSpriteFx(0x43D, 350.0f, 270.0f, 1.0f, 1.0f, 1.0f, 0x14, 0, 0); break;
    case 0x91: SpawnSpriteFx(0x43A, 320.0f, 240.0f, 1.0f, 1.0f, 1.0f, 0x14, 1, 1); break;
    default: break;
    }
    if (g.counter == 0xA5) ts.KillCurrent();
    ++g.counter;
}

// 0x00414F20 (rail task + the player bodies 0x00416450), 0x00414ED0 (player tasks, function 0x00579CD0[state * 5]),
// 0x00414FB0 (count task) - the same block Stage_Start creates
void World::Impl::CreatePlayerTasks() {
    NewTask<WTask>(WorldTramp<&Impl::TaskRail>, fn::kRail);
    PlayerBodyInit(0);
    PlayerBodyInit(1);
    for (int p = 0; p < 2; ++p) {
        const uint32_t f = exe.U32(0x005B4598 + 0x14 * static_cast<uint32_t>(player[p].state));
        Task* tk = ts.Create(WorldTramp<&Impl::TaskPlayer>, std::make_unique<PlayerTask>());
        PlayerTask& d = tk->As<PlayerTask>();
        d.fn = f;
        d.index = p;
        player[p].task = tk;  // +0x74
    }
    NewTask<WTask>(WorldTramp<&Impl::TaskPlayerCount>, fn::kPlayerCount);
}

// 0x00482C40: Cam_BuildViews every frame
void World::Impl::TaskMapViews(Task&) { BuildViews(); }

// Tod_e game mode 7 (mode function 0x4518F0, sub-states 0..4 via the table 0x451968), entered after the report (0x47E2BE:
// push 7, 0x4718E0) when the run was not the ending: a 2D scene, no camera and no 3D model. Verified against the original
// running on Wine (black screen, the GAME OVER sprite fading in, then the letter flurry, then the title).
//   0x451980 sub 0: resource reset, file 0x172 queued (0x495760 type 6; = the file of sprites 0x4A7..0x4AA), root task
//        0x451A70, players in state 4 -> 6, timer 0xA39F98 = 0xC8, sound 0x10000009
//   0x451A40 sub 1: tasks, timer-- ; below 0xBE -> sub 2
//   0x451A80 sub 2: root task 0x451B50 (the text task 0x451B90 above), timer = 0x168
//   0x451AB0 sub 3: tasks; below 0xAF a reload (0x2 / 0x20000) sets the timer to 1; timer-- == 0: game types 2..4 -> mode 6
//        (0x451B35 push 6), otherwise sub 4
//   0x451915 sub 4: sounds stopped, credits cleared, next mode from the table 0x5B3798[game type][7] = 3 (the title)
void World::Impl::StartTypingGameOver() {
    ts.Reset();
    resQueue.clear();
    targets.clear(); targetCopy.clear();
    draws.clear(); hudSprites.clear();
    hud.menuText.clear(); hud.menuPanels.clear();
    typingResultsActive = false;
    letterbox = letterboxCounter = 0;
    SoundStopAll();
    Sound(0x10000009);
    for (Player& P : player)  // 0x4519D5..0x4519EB: a player still on the continue countdown (state 4) -> state 6 (0x483910)
        if (P.state == 4) P.state = 6;
    flags5900 &= ~2u;  // 0x451A04: 0xA0F828 &= ~2 (the credit line of an idle player is off)
    goTimer = 200;
    subState = kTypingGoSub;
}

void World::Impl::TypingGameOverFrame() {
    switch (subState) {
    case kTypingGoSub:  // 0x451A40
        ts.RunFrame();
        if (--goTimer < 0xBE) subState = kTypingGoSub + 1;
        return;
    case kTypingGoSub + 1:  // 0x451A80
        ts.FreeDead();
        NewTask<GoTextTask>(WorldTramp<&Impl::TaskGoText>, 0x00451B90);
        goTimer = 0x168;
        subState = kTypingGoSub + 2;
        return;
    default:  // 0x451AB0
        ts.RunFrame();
        if (goTimer < 0xAF && (pressed & 0x20002)) goTimer = 1;
        if (--goTimer != 0) return;
        cfg.freePlay = false;
        cfg.credits = 0;
        const int gt = runner ? runner->cfg.gameType : 0;
        const int next = gt >= 2 && gt <= 4 ? 6 : 3;
        for (Player& P : player)
            if (next == 6 && P.state == 6) P.state = 0;
        if (frontEnd) front.modeRequest = next;
        else SetGameMode(next);
        return;
    }
}

// Game mode 7, 0x00460960
void World::Impl::GameOverFrame() {
    if (cfg.portTyping && typingReferenceActive) {
        if (subState==0) StartTypingReport(*this,false);
        else if (subState>=kTypingGoSub) TypingGameOverFrame();
        else TypingReportFrame(*this);
        return;
    }
    switch (subState) {
    case 0: {
        if(runner&&runner->cfg.gameType<2)
        ts.Reset();  // Mem_Init 0x004A7310 (0x0041D510 / 0x0041D540: models freed, request ring cleared)
        resQueue.clear();
        if (residency) {
            // 0x0041D650(0x4D) (game type 1: per-character pol files), 0x0041D7D0(5), motions 0x26 / 0x27 / 0x25,
            // texture 0x155, flushed (0x0041D970); then texture 0x14F and pol 0x4E queued (game types other than 2 / 3)
            modelLoaded.assign(0x4000, 0);
            ResetTexFiles();
            ProcessRequest({ 0x52, 1 });
            ProcessRequest({ 0x52, 0x4D });
            for (int m : { 0x26, 0x27, 0x25 }) ProcessRequest({ 0x56, static_cast<uint32_t>(m) });
            ProcessRequest({ 0x54, 0x155 });
            if (runner->cfg.gameType < 2 || runner->cfg.gameType > 3) {
                resQueue.push_back({ 0x54, 0x14F });
                resQueue.push_back({ 0x52, 0x4E });
            }
        }
        pendingMotionFiles.clear();
        for (float& v : playerPos) v = 0;  // 0x009C71E0..0x009C71F4
        memset(runner->camera.playerPos, 0, 12);
        runner->camera.playerPitch = runner->camera.playerYaw = runner->camera.playerRoll = 0;
        targets.clear();
        targetCopy.clear();
        // Task_InitRoot(0x00460BB0)
        ts.FreeDead();
        {
            // 0x00460EC0: camera task, camera reset 0x004021D0, tick 10, first run at once
            Task* tk = ts.Create(WorldTramp<&Impl::TaskGoCamera>, std::make_unique<GoCameraTask>());
            GoCameraTask& g = tk->As<GoCameraTask>();
            g.fn = 0x00460E60;
            CameraReset();
            g.tick = 10;
            runner->camera.tick = 10;
            TaskGoCamera(*tk);
        }
        CreatePlayerTasks();
        for (Player& P : player)  // players still counting down -> out (0x00414420)
            if (P.state == 4 && P.task) PlayerSetState(*P.task, 6, true);
        goTimer = 200;  // 0x009CA0F8
        flags5900 &= ~2u;
        // 0x0041D350 / 0x0041D3A0(0, 0, -1) (sound stop; the latter a debug string), 0x0041CFD0(0x10000009) (game-over music)
        SoundStopAll();
        Sound(0x10000009);
        subState = 1;
        return;
    }
    case 1: {
        ts.RunFrame();  // 0x004A7240
        if (goTimer != 0xC6) {
            if (goTimer < 0xA5 && (pressed & 0x20002)) goTimer = 1;
        }
        if (--goTimer == 0) subState = 2;
        return;
    }
    case 2: {
        // Task_InitRoot(0x00460CA0): 0x00460EF0 = camera reset + Cam_BuildViews, then the text task
        ts.FreeDead();
        CameraReset();
        BuildViews();
        GoTextTask* g = NewTask<GoTextTask>(WorldTramp<&Impl::TaskGoText>, 0x00460CD0);
        g->counter = 0;
        goTimer = 0xB4;
        subState = 3;
        return;
    }
    case 3: {
        ts.RunFrame();
        if (goTimer < 0xAF && (pressed & 0x20002)) goTimer = 1;
        if (--goTimer == 0) {
            // 0x009A3404 = 0xB0; game types 2 / 3: players in state 6 -> 0 (0x0041EBB0), 0x0049DFD0, Game_SetState(6)
            // (training: the lesson select, boss mode: the boss select)
            const int gt = runner->cfg.gameType;
            if (gt > 1 && gt < 4 && frontEnd) {
                goTimer = 0;
                for (Player& P : player)
                    if (P.state == 6) P.state = 0;
                front.modeRequest = 6;
                return;
            }
            // 0x00413CB0 -> 0x0049DFD0, 0x0040E960: Game_SetState(0x004E1014[mode 7]) = 3 (the title); the credits are cleared
            // (0x00406FD0: free play off, credits 0; the mode select sets them again for the next game)
            cfg.freePlay = false;
            cfg.credits = 0;
            SetGameMode(3);
        }
        return;
    }
    default:
        Note("game mode 7 sub-state " + std::to_string(subState) + " not ported");
        return;
    }
}

}  // namespace game
