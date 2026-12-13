// game::World - the front end: the game from boot (World::Boot). Game_Update 0x0040E730 with the mode dispatch
// Game_UpdateMode 0x004608A0 for every game mode, the mode switch (Game_SetState 0x0040E850 / Game_ApplyState
// 0x0040E860), and the modes outside a stage:
//    3  title (the TOD title flythrough, world_tod_front.cpp)
//    4  mode select (the TOD menu, world_tod_menu.cpp)
//    5  attract demo (TodDemoFrame), 9 how-to-play (TodTutorialFrame)
//   10 / 11  story sequences 0x0041F9B0 / 0x0041FB00 (advevtbl / adv2evtbl event scripts until Stage_End)
// The stage modes reuse StartStage / StageFrame / Mode6Frame / GameOverFrame.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

#include "game/menu_text.h"
#include "game/menu_audio.h"
#include "game/mstack.h"
#include "game/shoot_camera.h"
#include "game/world_internal.h"
#include "game/world_typing_drill_scene.h"
#include "game/world_modes.h"
#include "game/world_tod_menu.h"

namespace game {

namespace {

}  // namespace

// =====================================================================================================================
// Boot / Game_Update
// =====================================================================================================================

void World::Boot(const WorldConfig& c) {
    Impl& w = *impl_;
    w.cfg = c;
    w.cfg.carry.valid = false;
    w.frontEnd = true;
    w.frame = c.startFrame - 1;  // FrontStep counts this frame
    w.gameMode = 0x10;           // Game_Init: game mode 16, sub-state 0
    w.subState = 0;
    w.seedCounter = 0;
    w.front = Impl::Front{};
    w.front.typingHome = c.portStartTypingHome || c.portTodFront;
    w.front.demoIndex = c.demoIndex;
    w.ts.Reset();
    w.ts.SetNextSerial(c.firstSerial);
    // the camera director outlives the stages (the title / mode select / how-to-play cameras use it too)
    w.runner = std::make_unique<EventRunner>(w.mem, w, &w.env, &w.exe);
    w.runner->camera.SetCameraBank(&w.cameraBank);
    for (auto& P : w.player) P.state = 9;
    // the captures' title frames: no credits, not free play (0x009C8E60 / 0x009C8E70 = 0)
    w.cfg.credits = 0;
    w.cfg.freePlay = false;
    w.FrontStep();
    ModesBoot(w);  // the persistent data (Game_Init's Game_Load 0x004A0B60; world_modes_menu.cpp); notes kept in frame 0
}

void World::ForceMode(int mode, uint32_t nextSerial, uint32_t randState, int demoIndex) {
    Impl& w = *impl_;
    w.front.modeRequest = -1;
    w.resQueue.clear();
    w.SetGameMode(mode);
    w.front.menuConfirmed = false;
    w.ts.SetNextSerial(nextSerial);
    w.rng.state = randState;
    w.front.demoIndex = demoIndex;
}

// Game_Update 0x0040E730 (the AUTORELOAD joins 0x007C17AC are off)
void World::Impl::FrontStep() {
    ++frame;
    DebugFrameLogs();
    BeginFrame();
    ++seedCounter;       // 0x009A32A0
    ++frameCounter5C50;  // 0x009A5C50
    ++frameCounter2BAC;   // 0x009A2BAC (0x0040E730)
    if (front.todSelect == 1 && gameMode == 6) attackers = 1;  // the library scene's script waits from its first frame
    StepResources(front.todSelect == 1 && !todFrozen ? 400 : cfg.resourceStepsPerFrame);  // the select screens' backdrop loads at once
    struct CurGuard {  // task functions find their world through CurrentWorld()
        CurGuard(World::Impl* w) { SetCurrentWorld(w); }
        ~CurGuard() { SetCurrentWorld(nullptr); }
    } guard(this);
    inFrontStep = true;
    // Game_UpdateInput 0x0040E4D0 (Input_Poll, 0x0040D590: 0x009A5C40 + 1, buttons, shots, gun records). The demo's gun
    // records are written by its auto-gun (0x00415710): mode 5 takes only the buttons (World::Step does the same).
    if (gameMode == 5) FrontButtons();
    else InputFrame();
    ++front.bootFrames;
    PauseFrame();  // 0x0040E500 (the toggle needs mode 6)
    if (!paused) {
        FrontModeFunction();  // Game_UpdateMode 0x004608A0
        FrontPressStart();    // its tail 0x004067D0
        if (front.todSelect == 1 && gameMode == 6 && subState == 2 && !todFrozen) {
            // The library hall fades in from black: run the hidden scene ahead (up to 300 frames) until it is fully there, so the
            // first frame of the Mode Select already has its backdrop. The frame that is captured is replayed while it is shown.
            auto brightEnough = [&] {
                if (draws.size() < 10 || !resQueue.empty()) return false;
                return true;
            };
            for (int k = 0; k < 300 && !todFrozen; ++k) {
                if (frame - cfg.startFrame >= 75 && brightEnough()) {
                    todFrozenDraws = draws;
                    todFrozen = true;
                    break;
                }
                BeginFrame();
                ++frame; ++seedCounter; ++frameCounter5C50; ++frameCounter2BAC;
                attackers = 1;
                StepResources(400);
                FrontModeFunction();
            }
        }
        if (front.todDemo && gameMode == 6 && subState == 2 && front.modeRequest < 0 && ++front.todDemoFrames >= 1536)
            front.modeRequest = typingReference.HasStage(11) ? 11 : 3;  // the demo lasts ~25.6 s; the intro follows
    }
    FrontApplyMode();   // Game_ApplyState 0x0040E860
    FrontStartCheck();  // 0x004043C0
    // The front-end view-mapping task follows the menu task. Restore the
    // original exercise camera after that task before submitting its arena.
    RestoreTypingDrillCamera(*this);
    inFrontStep = false;
    ts.FreeDead();
    UpdateLightsFrame();
    PresentTypingDrillGame();
    FillHud();
    hud.modeFrames = front.modeFrames;
    hud.bootFrames = front.bootFrames;
    hud.demoIndex = front.demoIndex;
    hud.menuCursor = front.menuCursor;
    hud.gameType = front.gameType;
    hud.typingHome = front.typingHome;
    hud.todFront = TodFront();
    hud.menuPage = cfg.portFeatures && (front.typingHome || (gameMode == 4 && front.menuPage == 9))
                       ? (gameMode == 4 ? front.menuPage : -1)
                       : -1;
    if (TodFront() && gameMode == 4 && front.menuPage == 0) hud.menuPage = -1;  // drawn by the classic path
    hud.menuRow = gameMode == 12 && modes ? modes->optCursor : front.menuRow;
    if (hud.menuPage < 0 && !typingResultsActive && !cfg.portTyping) {hud.menuPanels.clear();hud.menuText.clear();}
}

// Game_UpdateInput's button part (0x0040D590 -> 0x0040D6C0 / 0x0040D850): held 0x009C9034 / pressed 0x009C9028
void World::Impl::FrontButtons() {
    WorldInput in[2] = { input[0], input[1] };
    for (int p = 0; p < 2; ++p) {
        if (!inputEdge[p]) in[p].pressed = 0;
        inputEdge[p] = false;
    }
    held = (in[0].held & 0xFFF) | ((in[1].held & 0xFFF) << 16);
    pressed = (in[0].pressed & 0xFFF) | ((in[1].pressed & 0xFFF) << 16);
}

// Game_UpdateMode 0x004608A0 (Actor_InitTypeTable 0x0040AC90 on a sub-state-0 frame: the table is static)
void World::Impl::FrontModeFunction() {
    switch (gameMode) {
    case 0x10: BootFrame(); break;
    case 3: TitleFrame(); break;
    case 4: MenuFrame(); break;
    case 5: TodDemoFrame(); break;
    case 6:
        if (subState == 0) {
            GameStartFrame();
        } else if (subState == 1 && nextEventMode >= 0) {
            ChainStage();  // the next stage (world_st2.cpp)
            SetCurrentWorld(this);
        } else {
            const bool count = subState == 2;  // 0x004601D0 ends with 0x009A5C44 + 1
            Mode6Frame();
            if (count) ++front.modeFrames;
        }
        break;
    case 7: GameOverFrame(); break;
    case 9: TodTutorialFrame(); break;
    case 10: case 11: AdvFrame(); break;
    default:
        Note("game mode " + std::to_string(gameMode) + " not ported");
        break;
    }
}

// 0x004067D0: the blink counter follows the boot frame counter 0x009A5C40 (0x005A4D44 += its change since the last
// call; 0x004067A0 resets both to 0), then "PRESS START BUTTON" in the modes of the table 0x004C4B90
void World::Impl::FrontPressStart() {
    const int32_t now = static_cast<int32_t>(front.bootFrames);
    front.blink += now - front.blinkLast;
    front.blinkLast = now;
    // Todus 0x410EF0: sprite 0x974 at (160, 335)
    if ((gameMode == 3 || gameMode == 9 || gameMode == 11) && front.modeFrames > 3 && (front.blink & 0x20) == 0)
        TodSprite(0x974, 160.0f, gameMode == 9 ? 398.0f : 335.0f, 0.9999f, 5);
    if (gameMode == 6 && front.todDemo && front.todDemoFrames > 3 && (front.blink & 0x20) == 0)
        TodSprite(0x974, 160.0f, 335.0f, 0.9999f, 5);
}

void World::Impl::FrontResetBlink() { front.blink = front.blinkLast = 0; }  // 0x004067A0 (+ HUD flags 0x005A4D38..)

// Game_ApplyState 0x0040E860: a requested mode is committed at the end of the frame (Mem_Init, model slots freed,
// 0x009A5900 = (& ~0x38) | 2, players / route 0, hit shakes off, 0x009A21C0 = 0, sub-state 0, players' state 9 outside
// modes 6 / 7)
void World::Impl::FrontApplyMode() {
    if (front.modeRequest < 0) return;
    // Connected players stay in the room after a game or a mode's Back action.
    const int requested = cfg.portFeatures && front.typingHome && !cfg.portTodFront && front.modeRequest == 3 ? 4 : front.modeRequest;
    const int m = requested;
    // Keep the completed typing statistics until another mode is selected, but do not type through attract scenes.
    if ((gameMode == 6 || gameMode == 7) && m != 6 && m != 7) {
        cfg.portTyping = false;
        RestoreTypingGameOptions();
    }
    front.modeRequest = -1;
    resQueue.clear();
    if (TodFront() && (gameMode == 11 || gameMode == 10) && m != 11 && m != 10) cfg.portTyping = false;
    if (m == 3 || m == 4 || m == 9) {
        if (front.todDemo) ++front.demoIndex;
        front.todDemo = false;
        typingAttractDemo = -1;
    }
    SetGameMode(m);
    front.menuConfirmed = false;
}

// 0x00404460: start (P1 0x8 / P2 0x80000) in 0x009C9028; 0x009A3790 = the player (P1 when both)
static bool StartPressed(World::Impl& w) {
    if ((w.pressed & 0x80008) == 0) return false;
    w.front.startPlayer = static_cast<int>(~(w.pressed >> 3) & 1);
    return true;
}

// 0x0040AC10: sound 0x004ABEF0(0, 0, 0), 0x009A5C44 = 0, credits cleared (0x00406FD0 -> 0x00407030(0)), 0x009C8FB4..B6
// = 0, pause state reset 0x0040E980
void World::Impl::FrontAfterStart() {
    front.modeFrames = 0;
    cfg.freePlay = false;
    cfg.credits = 0;
}

// 0x004043C0 (after Game_ApplyState, so its request is committed at the end of the next frame)
void World::Impl::FrontStartCheck() {
    switch (gameMode) {
    case 3:
        if (front.modeFrames > 2 && StartPressed(*this)) {
            Sound(0x121A9);
            FrontAfterStart();
            front.menuCursor = 0;  // 0x009A2226
            front.modeRequest = 4;
        }
        break;
    case 6:
        if (front.todDemo && subState == 2 && StartPressed(*this)) {  // any start press ends the demo
            Sound(0x121A9);
            front.todDemo = false;
            front.modeRequest = 3;
        }
        break;
    case 5: case 9: case 10: case 11:
        if (front.modeFrames > 2 && StartPressed(*this)) {
            Sound(0x121A9);
            FrontAfterStart();
            front.modeRequest = 3;
        }
        break;
    default: break;
    }
}

// StartStage from a mode function: the frame's sound calls made before it are kept.
void World::Impl::FrontStartStage(const WorldConfig& c) {
    const std::vector<World::SoundEvent> keep = sounds;  // StartStage begins a frame: keep this frame's sound calls
    StartStage(c);
    sounds.insert(sounds.begin(), keep.begin(), keep.end());
    SetCurrentWorld(this);
}

// =====================================================================================================================
// Game mode 16: boot (the Sega / Smilebit logos are not part of the port's TOD front end: the intro or the title follows)
// =====================================================================================================================

void World::Impl::BootFrame() {
    if (cfg.portTodMenuEntry >= 0) {  // command-line shortcut (play --drill / --config): no intro, no title, straight to the menu, which then confirms the entry
        FrontAfterStart();
        front.menuCursor = 0;
        front.modeRequest = 4;
        subState = 6;  // idle until the end of the frame commits the request
        return;
    }
    gameMode = getenv("TOD_BOOT_DEMO") ? 5 : typingReference.HasStage(11) ? 11 : 3;  // debug: TOD_BOOT_DEMO starts with the demo
    subState = 0;
}

// =====================================================================================================================
// Game mode 3: title
// =====================================================================================================================

void World::Impl::TitleFrame() {
    if (subState == 0) {
        // 0x0041D350 (sounds), Mem_Init, 0x0049DFD0, model slots freed, resources (stage 3 request, models 0x17A0 /
        // 0x1AFF / 0x17FB / 0x17CB / 0x17CD, pols 0x16D / 0x154), flush, 0x004067A0
        typingReferenceActive = false;  // the title is a front-end scene: a prepared stage left by the demo changes how its models and textures resolve
        if (getenv("TOD_TITLE_FULL")) front.todTitleFull = true;  // debug: start the title at tick 0
        SoundStopAll();
        ts.Reset();
        resQueue.clear();
        residency = false;  // the mode's init loads its own models (Mdl_Draw residency is tracked in game mode 6)
        FrontResetBlink();
        front.cheatFlag = 0;
        // Task_InitRoot(0x00496060)
        NewTask<WTask>(WorldTramp<&Impl::TaskTodTitleCamera>, 0x00497C80);
        CameraReset();
        runner->camera.tick = (front.todTitleFull ? (getenv("TOD_TITLE_TICK") ? atoi(getenv("TOD_TITLE_TICK")) - 1 : -1) : 0x35C - 1);  // the TOD title runs the camera path from tick 0x35C (Todus 0x497860)
        CreatePlayerTasks();  // 0x00414F20, 0x00414ED0, 0x00414FB0
        NewTask<WTask>(WorldTramp<&Impl::TaskSky>, fn::kSky);  // Sky_Create 0x004134D0
        skyMode = 1;
        skyType = 0;
        sky.Create(cfg.titleSkyYaw);
        NewTask<WTask>(WorldTramp<&Impl::TaskStageDraw>, fn::kStageDraw);  // 0x00401470: title tables 0x00576AEC / 0x00576B04
        section = 0;
        altModels = 0;
        sections.sections.clear();
        sections.objects.clear();
        TodTitleInit();
        front.modeFrames = 0;
        ++subState;
        return;
    }
    if (subState != 1) return;
    ts.RunFrame();
    // The TOD title lasts 520 frames; the attract mode that follows it in the original is not ported yet: the title restarts.
    if (0x564 <= (++front.modeFrames + (front.todTitleFull ? 0 : 0x35C))) { front.todTitleFull = false; front.modeRequest = 9; }  // the how-to-play follows the title (attract)
}

// =====================================================================================================================
// Game mode 4: mode select (0x00496200)
// =====================================================================================================================

void World::Impl::MenuFrame() {
    if (subState == 0) {
        // 0x0041D350, Mem_Init, 0x0049DFD0, model slots, pols 0x16D / 0x73, flush, 0x00413DA0 (dim counter 0)
        SoundStopAll();
        ts.Reset();
        resQueue.clear();
        residency = false;  // the mode's init loads its own models (Mdl_Draw residency is tracked in game mode 6)
        front.dimCounter = 0;
        TodMenuInit();
        // Task_InitRoot(0x004962C0): 0x00496890 (selector), 0x00496850 (views), players, 0x00496840 (screens)
        {
            NewTask<WTask>(WorldTramp<&Impl::TaskMenu>, 0x00496960);
        }
        NewTask<WTask>(WorldTramp<&Impl::TaskMapViews>, 0x00482C40);  // 0x00496850: Cam_BuildViews task
        CameraReset();
        runner->camera.tick = 0;
        for (int k = 0; k < 3; ++k) runner->camera.ctx[0].pos[k] = runner->camera.ctx[0].target[k] = 0;
        CreatePlayerTasks();
        front.menuPage = front.returnPage;
        front.returnPage = front.menuRow = 0;
        front.menuAimX = front.menuAimY = -1;
        front.startPlayer = 0;  // 0x009A3790
        front.gameType = 0;     // 0x009CA08C
        front.modeFrames = 0;
        ++subState;
        return;
    }
    if (subState != 1) return;
    ts.RunFrame();
    // 0x00413CC0: after 18000 frames without input the screen dims (model 0x93E, alpha up to 0.6)
    if (held == 0 && pressed == 0) {  // HYPOTHESIS: 0x009C9020 / 0x009A37A0 = any button / key held
        if (18000 < ++front.dimCounter) {
            Note("mode-select dimming 0x00413CC0 (model 0x93E) not drawn");
            if (front.dimCounter > 0x468C) front.dimCounter = 0x468C;
        }
    } else {
        front.dimCounter = 0;
    }
    ++front.modeFrames;
}

// 0x00496960: the mode select task; the screens are the TOD menu's (world_tod_front.cpp / world_tod_menu.cpp)
void World::Impl::TaskMenu(Task& t) {
    if (front.menuPage == 0) {  // the original TOD menu (world_tod_front.cpp)
        TaskTodMenu(t);
        return;
    }
    TodMenuFrame(*this);
}

// =====================================================================================================================
// Game mode 6 sub-state 0 (0x0045FEF0): the game start after the mode select
// =====================================================================================================================

void World::Impl::GameStartFrame() {
    // game type 0: event mode 0, scene 0 (types 2 / 3 are refused by the mode select); 0x0048A0D0, rank init, 0x00463680,
    // route record cleared, per-game counters: the mode-6 branch of StartStage
    WorldConfig c = cfg;
    c.gameMode = 6;
    c.eventMode = 0;
    c.scene = 0;
    c.gameType = front.gameType;  // 0x009CA08C: 2 training (stage 6 trnevtbl, scene 0x009A2BBC), 3 boss (scene 0x10)
    if (c.gameType == 2 && front.tutorialScene >= 0 && c.portTyping && typingReference.HasStage(8)) {
        c.eventMode = 8;  // TOD Tutorial: lesevtbl, the lesson set's scene (world_tutorial.cpp)
        c.scene = front.tutorialScene;
    } else if (c.gameType == 2) {
        c.eventMode = 6;
        c.scene = modes ? modes->a2bbc : 0;
    } else if (c.gameType == 3) {
        c.scene = 0x10;
    }
    front.tutorialScene = -1;
    if (front.todSelectStart && c.portTyping && typingReference.Available()) { c.scene = 1; }  // the library hall behind the select screens
    front.todSelectStart = false;
    c.startFrame = frame;
    c.seedCounter = seedCounter;
    c.firstSerial = ts.NextSerial();
    for (int p = 0; p < 2; ++p) c.playerState[p] = player[p].state;
    c.carry.valid = false;
    std::string err;
    if (!LoadStageTable(c.eventMode, &err)) Note("game start: " + err);
    FrontStartStage(c);
}

// =====================================================================================================================
// Game modes 10 / 11: story sequences (0x0041F9B0 / 0x0041FB00)
// =====================================================================================================================

void World::Impl::AdvFrame() {
    if (subState == 0) {
        // 0x009CA08C = 0, event mode 10 / 11 (advevtbl / adv2evtbl) + Evt_LoadTable, scene 0, sounds, Mem_Init, model
        // slots, 0x0049DFD0, pol 0x26, texture 0x17B, stage requests, 0x00412FD0, flush, 0x00463680, Task_InitRoot
        // (0x0041FAB0: the stage tasks without 0x004809D0 and the demo timer; no Stage_Start, so no srand here),
        // 0x004067A0, Stage_ResetState; then the tasks run in this frame
        SoundStopAll();  // 0x0041D350
        front.gameType = 0;
        WorldConfig c = cfg;
        c.gameType = 0;
        c.gameMode = gameMode;
        c.eventMode = gameMode;
        c.scene = 0;
        c.startFrame = frame;
        c.seedCounter = seedCounter;
        c.firstSerial = ts.NextSerial();
        c.playerState[0] = c.playerState[1] = 9;
        c.carry.valid = false;
        std::string err;
        if (typingReference.HasStage(gameMode)) {  // the TOD intro: adv2evtbl (11), then advevtbl (10) from the prepared bank
            c.portTyping = cfg.portTyping = true;
            if (!LoadStageTable(gameMode, &err, 0, 1)) Note("TOD intro: " + err);
        } else if (!LoadStageTable(c.eventMode, &err)) Note("story sequence: " + err);
        memset(komono40Intact, 1, sizeof(komono40Intact));
        const int keepRank = rank;  // 0x00460770 is not called
        FrontStartStage(c);
        rank = keepRank;
        FrontResetBlink();
        front.modeFrames = 0;
        subState = 1;
    } else if (subState != 1) {
        return;
    }
    ts.RunFrame();  // Task_RunFrom 0x004A7240 (no rank update: not 0x004606D0)
    ++front.modeFrames;
    auto it = runner->globals.find(tod::g::kStageEnd);  // Stage_End 0x0044E0D0 at the end of the mode's scene list
    if (it != runner->globals.end() && it->second != 0) {
        if (gameMode == 10) front.todTitleFull = true;
        front.modeRequest = gameMode == 11 && typingReference.HasStage(10) ? 10 : 3;
    }
}

}  // namespace game
