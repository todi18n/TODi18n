// The Typing of the Dead front end of the original game (WorldConfig::portTodFront).
//
// Measured on the original (docs/tod-parity/menu/ORIGINAL-MENU-FLOW.md, Todus.exe disassembly):
//  - Title (mode 3, Todus 0x497860..0x497C80): 520 frames (the counter runs 0x35C..0x564 when entered from the intro or the
//    attract mode). Scene: sky + five models (section list {1,2,3,0x22,0x2E} of table 0x5966D8 -> models 0x1887 0x18B7 0x18B8
//    0x18C0 0x18A9), camera path cp_title (the same file as HOTD2's), logo strips 0xB61..0xB65, "PRESENTED BY" 0x970,
//    SEGA 0xB15, copyright 0x247 and the blinking "PRESS ENTER KEY" 0x974 (160, 335).
//  - Menu (mode 4, Todus 0x498100..0x498610): a 2D backdrop of 15 x 5 tiles 0x757.. (128 x 32, depth 600), the logo strips at
//    depth 500 and a drum of nine 3D text models 0x13A2 + {0,1,2,3,4,6,7,8,9} (Arcade, Original, Tutorial, Drill, Boss,
//    Rankings, Options, Password Entry, Network - Network is the last entry, shown above Arcade by the wrap), translated to (0, -19.7, -84.4) in view space and turned about X.
#include "game/world_internal.h"
#include "game/world_tod_menu.h"
#include "game/mstack.h"
#include "game/sound_table.h"
#include "game/shoot_camera.h"
#include <array>
#include <string>

#include <algorithm>
#include <cmath>
#include "game/config_ui_draw.h"
#include "game/ui_label.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace game {
namespace {

constexpr int kTitleFrames = 520;                 // 0x564 - 0x35C
constexpr int kMaxEntries = 11;
constexpr int kVsCpuEntry = 10;       // TodMenuConfirm id of VS CPU mode (drum model key 5, between Boss and Rankings)
constexpr int kVsCpuFlag = 0x40;      // Password Entry reward flag that shows the entry
// Drum order -> TodMenuConfirm id; the model key is 0x13A2 + key (table 0x5E87E8), -1: Configuration Mode, no original model.
constexpr int kEntryKey[kMaxEntries] = {0, 1, 2, 3, 4, 6, 7, 8, 9, -1, 5};   // indexed by confirm id

// The visible drum: VS CPU mode appears after Boss once a password has unlocked it.
int DrumIds(World::Impl& w, int (&ids)[kMaxEntries]) {
    int n = 0;
    for (int id : {0, 1, 2, 3, 4, kVsCpuEntry, 5, 6, 7, 8, 9})
        if (id != kVsCpuEntry || (TodRewardFlags(w) & kVsCpuFlag)) ids[n++] = id;
    return n;
}
constexpr float kDrumPos[3] = {0.0f, -19.7f, -84.4f};              // 0x5E87DC

}  // namespace

// A prepared TOD sprite (typing_reference.bank id = the original's sprite id) in the HUD list.
void World::Impl::TodSprite(int raw, float x, float y, float depth, uint32_t flags, float alpha) {
    if (!typingReference.Available()) return;
    const auto* sprite = typingReference.SourceSprite(raw);
    if (!sprite) return;
    if (sprite->file >= texFiles.size() || texFiles[sprite->file] != 4) ProcessRequest({0x54, sprite->file});
    SpriteDef d;
    d.id = raw;
    d.x = x;
    d.y = y;
    d.depth = depth;
    d.flags = flags;
    d.alpha = alpha;
    hudSprites.push_back(d);
}

// =====================================================================================================================
// Title
// =====================================================================================================================

void World::Impl::TodTitleInit() {
    // The TOD title scene: five models, no HOTD2 title tables.
    static const int kModels[5] = {0x1887, 0x18B7, 0x18B8, 0x18C0, 0x18A9};
    static const int kObjects[5] = {1, 2, 3, 0x22, 0x2E};
    sections.sections.clear();
    sections.objects.assign(0x2F, {0, 0});
    std::vector<int> list;
    for (int i = 0; i < 5; ++i) {
        const int model = (kModels[i]);
        sections.objects[static_cast<size_t>(kObjects[i])] = {model ? model : kModels[i], 0};
        list.push_back(kObjects[i]);
    }
    sections.sections.push_back(list);
    NoteSectionPolFiles();
    NewTask<WTask>(WorldTramp<&Impl::TaskTodTitleLogo>, 0x00497A80);
    if (front.todTitleFull) TodTitleActorCreate();
    TodTitleWalkersCreate();
    if (!front.todTitleFull) Sound(0x20000131u | kTypingSoundFlag);  // Todus 0x497981 / 0x498153: the title voice (after the card: at tick 0x320)
}

// Todus 0x497C80: camera path cp_title at the title's tick; below tick 480 the camera is lowered to y = 14.53 after the
// look angles were taken from the path position (0x40E1C0 before the override at 0x497D45).
// Todus 0x496EB0 / 0x496F80: the title actor (kind 7, motion 0x3EA, node 1 model 0x1CFA = the letters + the zombie) stands at
// (-1070.25, 13.52, -521.56) in front of the first camera view and is destroyed after tick 0x35C (Tod_e 0x496EB0: kind 7, motion 0x3EA, node 1 model 0x1CFA, no yaw).
struct TodTitleActor : EnemyTask {};

void World::Impl::TaskTodTitleActor(Task& t) {
    TodTitleActor& e = t.As<TodTitleActor>();
    const int tick = runner->camera.tick;
    if (tick > 0x35C) {
        EnemyDestroy(e);
        return;
    }
    static const int kTime[10] = {60, 80, 90, 100, 180, 190, 260, 270, 300, 320};
    for (int i = 0; i < 10; ++i)
        if (tick == kTime[i]) {
            if (getenv("TOD_TITLE_DBG")) fprintf(stderr, "SND key tick %d\n", tick);
            Sound(0x000836A9u | kTypingSoundFlag);  // a key stroke (0x494A20; flagged: portTyping is off in the title)
        }
    if (getenv("TOD_TITLE_DBG") && tick % 30 == 0) { fprintf(stderr, "actor tick %d motion %d portTyping %d refActive %d used:", tick, e.anim.motion[0], cfg.portTyping ? 1 : 0, typingReferenceActive ? 1 : 0); for (int i = 0; i < 12; ++i) if (e.anim.nodes[i].used) fprintf(stderr, " %d:%d", i, e.anim.nodes[i].model); fprintf(stderr, "\n"); }
    if (tick == 0x1E0) {  // 0x496FB1: the zombie drops to the street level and turns (motion 0x428)
        AnimBlendTo(e, (0x428), 0, 5);
        e.pos[1] = 0.0f;
    }
    if (tick >= 0x1E0 && tick <= 0x258 && tick % 0x78 == 0 && getenv("TOD_TITLE_DBG")) fprintf(stderr, "SND voice tick %d\n", tick);
    if (tick >= 0x1E0 && tick <= 0x258 && tick % 0x78 == 0) Sound(((Rand(0x00496FF0) & 1) ? 0x117A9u : 0x17A9u) | kTypingSoundFlag);  // his voice (0x494A20)
    drawMeshHide = TodTitleLetterMask(0);
    drawMeshHideModel = e.anim.nodes[1].model;
    AnimDraw(e);
    drawMeshHide = 0;
    drawMeshHideModel = -1;
    ++e.anim.counter[0];
}

// Todus 0x497100 / 0x497120 / 0x4971B0: seven more zombies (kind 7, motion 0x439) stand in the street at the positions of the table
// 0x588040 with a random start yaw and turn on the spot by 0x40 per frame; they live as long as the title.
struct TodTitleWalker : EnemyTask {};

void World::Impl::TaskTodTitleWalker(Task& t) {
    TodTitleWalker& e = t.As<TodTitleWalker>();
    e.rot[1] += 0x40;
    AnimDraw(e);
    ++e.anim.counter[0];
}

void World::Impl::TodTitleWalkersCreate() {
    static const float kPos[7][2] = {{-1146.3f, -386.9f}, {-1074.4f, -455.5f}, {-1122.0f, -326.5f}, {-1228.5f, -478.0f},
                                     {-1040.1f, -524.8f}, {-1349.8f, -384.4f}, {-1310.4f, -387.2f}};
    for (const auto& p : kPos) {
        TodTitleWalker* e = NewTask<TodTitleWalker>(WorldTramp<&Impl::TaskTodTitleWalker>, 0x004971B0);
        e->actorSlot = -1;
        e->slot120 = -1;
        e->anim.kind = 7;
        e->anim.motion[0] = 0x439;
        EnemyInitPose(*e);
        e->anim.rotOrder = 1;
        e->nodeCb = 0x00411050;
        e->postRootFn = [](World::Impl&, EnemyTask&) {};
        e->pos[0] = p[0];
        e->pos[1] = 0.0f;
        e->pos[2] = p[1];
        e->rot[1] = (Rand(0x00497187) & 0x1F) << 11;
    }
}

void World::Impl::TodTitleActorCreate() {
    const int model = 0x1CFA;
    if (!model) return;
    const int file = typingReference.ModelFile(model);
    if (file >= 0) {
        ProcessRequest({0x52, static_cast<uint32_t>(file)});
        ProcessRequest({0x54, static_cast<uint32_t>(file)});  // its textures (the original loads tex 0x171 with pol 0x1AC at counter 2)
    }
    TodTitleActor* e = NewTask<TodTitleActor>(WorldTramp<&Impl::TaskTodTitleActor>, 0x00496F80);
    e->actorSlot = -1;
    e->slot120 = -1;
    e->anim.kind = 7;
    e->anim.motion[0] = 0x3EA;
    EnemyInitPose(*e);
    e->anim.rotOrder = 1;
    e->nodeCb = 0x00411050;
    e->postRootFn = [](World::Impl&, EnemyTask&) {};
    e->anim.nodes[1].model = model;
    e->rot[1] = 0;  // Tod_e 0x496ED9..0x496F57 sets no yaw; motion 0x3EA's root rotation (-0x8000, 0, -0x8000 = a half turn about Y) puts the letters (local z -1.17, his lower back) towards the camera
    e->pos[0] = -1070.25f;
    e->pos[1] = 13.5193f;
    e->pos[2] = -521.562f;
}

// The ten letters of "TYPE OR DIE!" are meshes (table 0x5E467C + 2) of one title model; hidden until the counter reaches
// table 0x5E4654 (Todus 0x496F80), each reveal with sound 0x836A9.
uint32_t World::Impl::TodTitleLetterMask(int object) {
    static const int kMesh[10] = {4, 3, 5, 7, 6, 8, 9, 10, 11, 2};
    static const int kTime[10] = {60, 80, 90, 100, 180, 190, 260, 270, 300, 320};
    (void)object;
    uint32_t mask = 0;
    for (int i = 0; i < 10; ++i)
        if (runner->camera.tick < kTime[i]) mask |= 1u << kMesh[i];
    return mask;
}

void World::Impl::TaskTodTitleCamera(Task&) {
    CameraDirector& c = runner->camera;
    ++c.tick;
    if (c.tick == 0x320 && getenv("TOD_TITLE_DBG")) fprintf(stderr, "SND title tick %d\n", c.tick);
    if (c.tick == 0x320) Sound(0x20000131u | kTypingSoundFlag);  // Todus 0x496C76: the title voice when the logos start to fade in
    CameraContext& x = c.ctx[0];
    float pos[3], tg[3];
    int roll = 0;
    // The title's camera path is Tod camera id 0x12 (the street path inside cp_demo.bin, ids 0..0x21), NOT 0x2D: Tod_e 0x496E3B
    // pushes 0x12 for the camera evaluator 0x40E650 in the title task (tick counter 0xA10210, compare with 0x1E0 at 0x496E5E).
    // cp_title.bin (id 0x2D) is a different path (a view far from the street scene models).
    static constexpr int kTitleCamera = 0x12;
    static CameraBank bank;
    if (!bank.Has(kTitleCamera)) {
        EventMemory unused;
        std::string error;
        typingReference.ApplyStage(0, unused, bank, &error);

    }
    if (bank.Evaluate(kTitleCamera, static_cast<float>(c.tick), pos, tg, &roll, false)) {
        memcpy(x.pos, pos, 12);
        memcpy(x.target, tg, 12);
    }
    if (getenv("TOD_TITLE_DBG") && c.tick % 30 == 0) fprintf(stderr, "tick %d pos %g %g %g target %g %g %g\n", c.tick, x.pos[0], x.pos[1], x.pos[2], x.target[0], x.target[1], x.target[2]);
    if (getenv("TOD_CAM")) { float v[6]; if (sscanf(getenv("TOD_CAM"), "%f,%f,%f,%f,%f,%f", v, v+1, v+2, v+3, v+4, v+5) == 6) { memcpy(x.pos, v, 12); memcpy(x.target, v+3, 12); } }
    ContextLookAngles(x, x.target, roll);
    if (c.tick < 0x1E0 && !getenv("TOD_CAM") && !front.todTitleFull) x.pos[1] = 14.53f;
    BuildViews();
}

void World::Impl::TaskTodTitleLogo(Task&) {
    const int tick = runner->camera.tick;
    if (tick <= 0x320) return;  // Todus 0x496BB4: nothing before the title voice at 0x320
    const float fade = tick < 0x35C ? static_cast<float>(tick - 0x320) / 60.0f : 1.0f;
    for (int i = 0; i < 5; ++i) TodSprite(0xB61 + i, static_cast<float>(0x24 + 0x80 * i), 28.0f, fade, 0);
    if (tick < 0x35C) return;
    TodSprite(0x970, 372.0f, 379.0f, 1.0f, 0xA);  // PRESENTED BY
    TodSprite(0xB15, 320.0f, 454.0f, 1.0f, 0xE);  // SEGA
    TodSprite(0x247, 183.0f, 426.0f, 1.0f, 0);    // (c) SEGA CORPORATION, 2000
}

// =====================================================================================================================
// Menu
// =====================================================================================================================

void World::Impl::TodMenuInit() {
    for (int i = 0; i < kMaxEntries; ++i) {
        front.todScale[i] = i == front.todCursor ? 1.6f : 1.0f;
        front.todLight[i] = i == front.todCursor ? 1.0f : 0.5f;
    }
    // Back from a lesson (the controller reopened the lesson select, then asked for this mode): the mode's init stopped the lesson select's
    // music, which plays again instead of the title voice.
    if (front.todScreen == TodScreen::kLessonSelect) TypingSound(0x10000028);   // 0x49DEF0
    else Sound(0x20000131u | kTypingSoundFlag);
    front.todPrev = front.todCursor;
    front.todDir = 0;
    front.todAnim = 0;
    front.todAge = 0;
}

void World::Impl::TaskTodMenu(Task&) {
    auto& f = front;
    if (f.todScreen != TodScreen::kNone && TodScreenFrame(*this)) return;
    const uint32_t buttons = (pressed & 0xFFF) | ((pressed >> 16) & 0xFFF);
    int ids[kMaxEntries] = {};
    const int count = DrumIds(*this, ids);
    if (count <= 0) return;   // never: the drum always shows the ten fixed entries
    if (f.todCursor >= count) f.todCursor = 0;
    if (f.vsSel.returning && f.modeFrames > 2) {   // back from a VS CPU chapter: straight to the opponent select (no menu, no paper)
        f.vsSel.returning = false;
        cfg.vsCpuOpponent = -1;
        f.todCursor = std::find(ids, ids + count, kVsCpuEntry) - ids;
        if (f.todCursor >= count) f.todCursor = 0;
        TodVsCpuSelectOpen(*this);
        return;
    }
    if (cfg.portTodMenuEntry >= 0 && f.todAnim == 0 && f.modeFrames > 2) {  // command-line shortcut (play --drill, --arcade ...): jump into that entry once, after the menu has set itself up
        f.todCursor = std::find(ids, ids + count, cfg.portTodMenuEntry) - ids;   // the shortcut names a confirm id
        if (f.todCursor >= count) f.todCursor = 0;
        cfg.portTodMenuEntry = -1;
        pressed |= 0x8;  // the entry is confirmed with a start press, which Arcade's player join also reads this frame
        TodMenuConfirm(*this, ids[f.todCursor]);
        return;
    }
    if (f.todAnim == 0) {
        if (buttons & 0x10) {  // up
            f.todPrev = f.todCursor;
            f.todCursor = (f.todCursor + count - 1) % count;
            f.todDir = -1;
            f.todAnim = 8;
            Sound(0x3E16A9);
        } else if (buttons & 0x20) {  // down
            f.todPrev = f.todCursor;
            f.todCursor = (f.todCursor + 1) % count;
            f.todDir = 1;
            f.todAnim = 8;
            Sound(0x3E16A9);
        } else if (buttons & 0xC) {  // trigger / start
            TodMenuConfirm(*this, ids[f.todCursor]);
            return;
        }
    }
    // The drum turns from the previous entry to the new one in 8 frames; the selected entry grows to 1.6 and brightens.
    float turn = 0;  // in entries
    if (f.todAnim > 0) {
        --f.todAnim;
        turn = -static_cast<float>(f.todAnim) / 8.0f * static_cast<float>(f.todDir);  // the cursor is already the new entry: start one step back
    }
    for (int i = 0; i < count; ++i) {
        const float goalScale = i == f.todCursor ? 1.6f : 1.0f, goalLight = i == f.todCursor ? 1.0f : 0.5f;
        f.todScale[i] += std::clamp(goalScale - f.todScale[i], -0.075f, 0.075f);
        f.todLight[i] += std::clamp(goalLight - f.todLight[i], -0.0625f, 0.0625f);
    }
    ++f.todAge;
    // 2D backdrop (the night street, 640 x 480) and the logo above it.
    for (int row = 0; row < 15; ++row)
        for (int col = 0; col < 5; ++col)
            TodSprite(0x757 + row * 5 + col, static_cast<float>(col * 128), static_cast<float>(row * 32), 600.0f, 0);
    for (int i = 0; i < 5; ++i) TodSprite(0xB61 + i, static_cast<float>(0x24 + 0x80 * i), 28.0f, 500.0f, 0);
    // The carousel: base angle -cursor * 65536 / 9 (+ 0xF97C), entries every 65536 / 9.
    for (int i = 0; i < count; ++i) {
        const int key = kEntryKey[ids[i]];
        if (key < 0) {   // Configuration Mode has no original model: a generated strip with its text (kLabelModelBase), or serif text without the reference data
            if (typingReference.Available()) {
                const float place = static_cast<float>(i) - (static_cast<float>(f.todCursor) + turn);
                const int angle = static_cast<int>(std::lround(place * 65536.0f / count)) + 0xF97C;
                Mat4 m = Mat4::Identity();
                mx::Translate(m, kDrumPos[0], kDrumPos[1], kDrumPos[2]);
                mx::RotX(m, angle);
                mx::Scale(m, f.todScale[i], f.todScale[i], f.todScale[i]);
                if (WorldDraw* d = Draw(kLabelModelBase, m, 8, -1.0f, false, -1, true)) d->noMips = true;
            } else {
                const float place = static_cast<float>(i) - (static_cast<float>(f.todCursor) + turn);
                ui::DrumLabel(*this, "Config mode", place * 6.2831853f / count, f.todScale[i], f.todLight[i]);
            }
            continue;
        }
        const int model = 0x13A2 + key;
        const int file = typingReference.ModelFile(model);
        if (file >= 0 && std::find(polFileLoads.begin(), polFileLoads.end(), file) == polFileLoads.end()) ProcessRequest({0x52, uint32_t(file)});
        const float place = static_cast<float>(i) - (static_cast<float>(f.todCursor) + turn);
        const int angle = static_cast<int>(std::lround(place * 65536.0f / count)) + 0xF97C;
        Mat4 m = Mat4::Identity();
        mx::Translate(m, kDrumPos[0], kDrumPos[1], kDrumPos[2]);
        mx::RotX(m, angle);
        mx::Scale(m, f.todScale[i], f.todScale[i], f.todScale[i]);
        if (WorldDraw* d = Draw(model, m, 8, -1.0f, false, -1, true)) d->noMips = true;  // the original has no mip chain: edge-on neighbours stay thin text, not a mip-blurred black band
    }
}

}  // namespace game

// =====================================================================================================================
// How-to-play (game mode 9, Tod_e 0x4AB840): the HOD2 how-to-play scene (alley floor, camera path of cp_tuto) with three scripted
// zombies, the typing HUD and ten speech bubbles, all driven by one script counter (0x83956C) and the timing table 0x5E9F50.
// =====================================================================================================================
namespace game {

void TutShot(World::Impl& w, EnemyTask& e, int node);                       // world_front_tut.cpp
void TodTutorialRank(World::Impl& w, std::array<float, 3> view, int grade, int age);
void TodTutorialHud(World::Impl& w, int gauge);                            // world_typing_hud.cpp
void TodTutorialPoster(World::Impl& w, std::array<float, 3> view, const std::string& text, size_t progress, bool selected,
                       float frameColor, float pointerScale);

namespace {
// Caption table 0x5E9E88: sprite, frames, x, y (20-byte records)
struct Bubble { int sprite, frames; float x, y; };
constexpr Bubble kBubbles[10] = {
    {0xBE7, 120, 36, 194}, {0xBD5, 120, 23, 164}, {0xDEC, 120, 120, 272}, {0xE4D, 120, 16, 172}, {0xBD7, 30, 40, 140},
    {0xBD8, 30, 40, 140},  {0xE6B, 120, 14, 178}, {0xDED, 120, 66, 82},   {0xB9B, 120, 186, 80}, {0xDAC, 120, 140, 274},
};
constexpr int kTimes[11] = {120, 360, 600, 840, 1080, 1080, 1320, 1560, 1800, 2040, 2280};  // 0x5E9F50..0x5E9F78

struct TodBubbleTask : WTask {
    int index = 0, age = 0;
};
struct TodTextTask : WTask {  // the label (0x4AD090) and the life icons (0x4ACFC0)
    int counter = 0;
};
struct TodRankTask : WTask {  // the grade popup over a destroyed word
    std::array<float, 3> view{};
    int grade = 0, age = 0;
};
struct TodShotTask : WTask {  // 0x4879C0: the shot flash (view space), 10 frames
    float pos[3] = {};
    int pitch = 0, yaw = 0, counter = 0;
};
struct TodFlashTask : WTask {  // 0x4ACF00: the hit flash
    int counter = 0x30;
};
enum Role { kA = 0, kB = 1, kC = 2 };
struct TodZombie : EnemyTask {
    int role = kA, clock = 0, sink = 0;
    bool box = true, dying = false, finished = false, ranked = false;
    int selAge = -1;
    int slotId = 0;
    const char* word = "";
    size_t progress = 0;
    std::array<float, 3> anchor{};
};

// The typing bot of the demonstration (read off the recording): when each letter of a word is typed, when the word is complete
// (RANK popup, box gone) and when a word is being typed at all (shots are accepted only then, see TodShot).
struct BotWord { int first, letters[5], count, done; };
constexpr BotWord kBotA = {222, {222, 232}, 2, 243};                       // "Rip": R, i, then p completes
constexpr BotWord kBotB = {1444, {1444, 1456, 1469, 1481}, 4, 1494};       // "Hyena"
constexpr BotWord kBotC2 = {1690, {1690, 1700, 1710}, 3, 1750};            // "Miss" (second time; real time = script - 50 after B's replay)
size_t BotProgress(const BotWord& w, int c) {
    size_t n = 0;
    for (int i = 0; i < w.count; ++i) n += c >= w.letters[i];
    return c >= w.done ? size_t(w.count) + 1 : n;
}
bool BotActive(int c) {
    return (c >= 200 && c < kBotA.done) || (c >= kTimes[3] && c < kTimes[6] - 30) || (c >= kTimes[6] + 0x78 && c < kBotB.done) ||
           (c >= kTimes[7] + 0x78 && c < kBotC2.done);
}

}  // namespace

void World::Impl::TaskTodBubble(Task& t) {
    TodBubbleTask& b = t.As<TodBubbleTask>();
    const Bubble& d = kBubbles[b.index];
    TodSprite(d.sprite, d.x, d.y, 1.0f, 0);  // Tod_e 0x4AD130 -> 0x493D60
    if (++b.age > d.frames) ts.KillCurrent();
}

void World::Impl::TodTutorialFrame() {
    if (subState == 0) {
        SoundStopAll();
        ts.Reset();
        resQueue.clear();
        residency = false;
        front.tutEnd = front.tutHold = front.tutPause = 0;
        front.todScript = 0;
        front.todSlot[0] = front.todSlot[1] = -1;  // shots are refused from the start (the original jumps over A's shooting phase)
        front.todLives = 3;
        front.todGauge = -1;
        NewTask<WTask>(WorldTramp<&Impl::TaskTutCamera>, 0x004AD210);  // path 0x2E (= cp_tuto 0x1E), hold from script 60
        CameraReset();
        runner->camera.tick = 0;
        NewTask<WTask>(WorldTramp<&Impl::TaskTodTutScript>, 0x004AC1F0);
        auto text = [&](TaskFn fn, uint32_t addr) { return NewTask<TodTextTask>(fn, addr); };
        text(WorldTramp<&Impl::TaskTodTutHud>, 0x004AD0E0);  // label 0x4AD090, life icons 0x4ACFC0, PERFECT + gauge
        auto zombie = [&](int role, int kind, int motion, float x, float z, int yaw, bool box, const char* word, int id) {
            TodZombie* e = NewTask<TodZombie>(WorldTramp<&Impl::TaskTodTutZombie>, 0x004AC570);
            e->role = role;
            e->anim.kind = static_cast<int16_t>(kind);
            e->anim.motion[0] = motion;
            EnemyInitPose(*e);
            e->anim.rotOrder = 1;
            e->nodeCb = 0x00411050;
            e->pos[0] = x;
            e->pos[1] = 1.9f;
            e->pos[2] = z;
            e->rot[0] = e->rot[2] = 0;
            e->rot[1] = yaw;
            e->box = box;
            e->word = word;
            e->slotId = id;
            return e;
        };
        zombie(kA, 7, 0x41C, -5.5f, -292.3f, 64000, true, "Rip", 0);
        zombie(kB, 0x13, 0x33B, 5.6f, -287.3f, 0x500, true, "Hyena", 1);
        zombie(kC, 7, 0x41C, -20.0f, -230.0f, 64000, false, "Miss", 2);
        CreatePlayerTasks();
        NewTask<WTask>(WorldTramp<&Impl::TaskTutFloor>, 0x004AD180);  // model 0x18AE = HOD2 0x17FA
        ++subState;
        front.modeFrames = 0;
    } else if (subState != 1) {
        return;
    }
    ts.RunFrame();
    ++front.modeFrames;
    if (front.tutEnd == 1) front.modeRequest = 5;  // the demo follows the how-to-play
}

// Tod_e 0x4AC1F0: the script (counter 0x83956C). 0x83957C ("a bubble is up") holds the zombies' clocks.
void World::Impl::TaskTodTutScript(Task&) {
    int& c = front.todScript;
    front.todSlot[0] = BotActive(c) ? 0 : -1;  // a word is being typed
    if (c == 0x3C) front.tutHold = 1;
    auto bubble = [&](int index) {
        NewTask<TodBubbleTask>(WorldTramp<&Impl::TaskTodBubble>, 0x004AD130)->index = index;
        front.tutPause = 1;
    };
    for (int i = 0; i < 4; ++i) {
        if (c == kTimes[i]) bubble(i);
        if (c == kTimes[i] + 0x78) front.tutPause = 0;
    }
    if (c == kTimes[4]) bubble(5);
    if (c == kTimes[4] + 0x1E) bubble(5);
    if (c == kTimes[4] + 0x3C) bubble(4);
    if (c == kTimes[4] + 0x5A) bubble(5);
    if (c == kTimes[4] + 0x78) bubble(4);
    if (c == kTimes[4] + 0x96) front.tutPause = 0;
    for (int i = 6; i < 10; ++i) {
        if (c == kTimes[i]) bubble(i);
        if (c == kTimes[i] + 0x78) front.tutPause = 0;
    }
    // the point gauge fills after "When the point gauge is full ..." (0x4ADAB0); the lives blink afterwards
    if (kTimes[8] + 0x78 < c && c < kTimes[8] + 0xDC) front.todGauge = c - kTimes[8] - 0x78;
    else if (c == kTimes[8] + 0xDC) front.todGauge = 100;
    else if (c > kTimes[8] + 0xDC) {
        front.todGauge = 99;
        front.todLives = ((~c & 0x10) | 0x20) >> 4;
    }
    if (c == kTimes[10]) front.tutEnd = 1;
    ++c;
}

// Tod_e 0x4AD090 (label 0x62B at 20,420) + 0x4ACFC0 (life icons 0x736.., 3 frames each, shifted by 4 per icon) + the PERFECT HUD
void World::Impl::TaskTodTutHud(Task& t) {
    TodTextTask& s = t.As<TodTextTask>();
    TodSprite(0x62B, 20.0f, 420.0f, 1.0f, 0);
    for (int i = 0; i < front.todLives; ++i)
        TodSprite(0x736 + ((s.counter + i * 4) / 3) % 7, static_cast<float>(0x34 + 0x20 * i), 420.0f, 1.0f, 0);
    ++s.counter;
    TodTutorialHud(*this, front.todGauge);
}

// Tod_e 0x4ACF00: the red hit flash in front of the camera and the view shake
void World::Impl::TaskTodTutFlash(Task& t) {
    TodFlashTask& f = t.As<TodFlashTask>();
    const int model = 0x96A;
    if (model > 0) {
        Mat4 m = Mat4::Identity();
        mx::Translate(m, 0.0f, 0.0f, -1.0f);
        mx::Scale(m, 0.02f, 0.02f, 0.02f);
        Draw(model, m, 0xC, 0.5f, false, -1, true);
    }
    if (0 < --f.counter) {
        constexpr double k2pi = 6.283185307179586 / 65536.0;  // Tod_e 0x4DA510 (bit-identical)
        const float a = static_cast<float>(static_cast<double>(f.counter * 0x1800) * k2pi);
        constexpr float k = 1.0f;  // Tod_e 0x4DA4F0
        shake = static_cast<int>(static_cast<float>(std::cos(static_cast<double>(a)) * static_cast<double>(f.counter) * static_cast<double>(k)));
        return;
    }
    shake = 0;
    ts.KillCurrent();
}

// Tod_e 0x4AD2A0: a shot at a node of the zombie (refused while slot 0 is -1): sounds 0x3416A9 / 0x216A9 and the flash task 0x4879C0
static bool TodShot(World::Impl& w, TodZombie& e, int node) {
    if (w.front.todSlot[0] == -1) return false;
    w.Sound(0x3416A9);
    w.Sound(0x216A9);
    TodShotTask* s = w.NewTask<TodShotTask>(WorldTramp<&World::Impl::TaskTodShot>, 0x004879C0);
    const EnemyNode& n = e.anim.nodes[node & 31];
    float k = -1.0f;
    s->pos[0] = (n.hit[0] / n.hit[2]) * k;
    s->pos[2] = -1.0f;
    s->pos[1] = (n.hit[1] / n.hit[2]) * k;
    mx::DirToAngles(s->pos[0], s->pos[1], -1.0f, &s->pitch, &s->yaw);
    s->yaw += 0x8000;
    s->counter = 0;
    s->pitch = -s->pitch;
    return true;
}

void World::Impl::TaskTodShot(Task& t) {
    TodShotTask& s = t.As<TodShotTask>();
    Mat4 m = Mat4::Identity();
    mx::Translate(m, s.pos[0], s.pos[1], s.pos[2]);
    mx::RotY(m, s.yaw);
    mx::RotX(m, s.pitch);
    mx::Scale(m, 0.05f, 0.05f, 0.05f);
    auto model = [&](int base) {
        const int id = (base + s.counter);
        return id > 0 ? id : base + s.counter;
    };
    Draw(model(0x175), m, 8, -1.0f, false, -1, true);
    mx::Scale(m, 0.25f, 0.25f, 0.25f);
    Draw(model(0xBAD), m, 8, -1.0f, false, -1, true);
    if (8 < s.counter++) ts.KillCurrent();
}

void World::Impl::TaskTodRank(Task& t) {
    TodRankTask& r = t.As<TodRankTask>();
    TodTutorialRank(*this, r.view, r.grade, r.age);
    if (++r.age > 90) ts.KillCurrent();
}

void World::Impl::TaskTodTutZombie(Task& t) {
    TodZombie& e = t.As<TodZombie>();
    const int c = front.todScript;
    auto blend = [&](int motion, int n) { AnimBlendTo(e, motion, 0, n); };
    auto clear = [&] { front.todSlot[0] = front.todSlot[1] = -1; };  // 0x496860
    auto die = [&](int motionTicksAt) {
        // 0x4AD370 after the death motion: sink for 0x78 frames
        if (c == motionTicksAt) {
            e.dying = true;
            e.sink = 0x78;
        }
    };
    // the random shot of the finishing phase: node 2 / 1 / 6 with their motions (0x4C2870 % 3)
    auto randomShot = [&](bool& ok, int& motion) {
        const int pick = Rand(0x004AC611) % 3;
        const int node = pick == 0 ? 2 : pick == 1 ? 1 : 6;
        motion = pick == 0 ? 0x40A : pick == 1 ? 0x40F : 0x40C;
        ok = TodShot(*this, e, node);
    };
    auto rank = [&](int grade) {
        TodRankTask* r = NewTask<TodRankTask>(WorldTramp<&Impl::TaskTodRank>, 0x004AC960);
        r->view = e.anchor;
        r->grade = grade;
    };
    auto finish = [&](int resumeAt) {  // the shot was refused: the zombie dies
        clear();
        e.box = false;
        e.finished = true;
        Sound(0x17A9);
        TodShot(*this, e, 2);
        blend(0x415, 5);
        front.todScript = resumeAt;
    };
    // the bot's typing: letters, selection marks and the RANK popup of the finished word
    {
        auto word = [&](const BotWord& bw, int len, int grade) {
            e.progress = std::min<size_t>(BotProgress(bw, c), size_t(len));
            e.selAge = c >= bw.first && c < bw.done ? c - bw.first : -1;
            if (c == bw.done && !e.ranked) { e.box = false; e.ranked = true; rank(grade); }
        };
        if (e.role == kA) word(kBotA, 3, 0);
        else if (e.role == kB) word(kBotB, 5, 1);
        else if (c < kTimes[6] - 30) {  // "Miss": the first letter selects it, Esc cancels it
            e.progress = c >= kTimes[3] ? 1 : 0;
            e.selAge = c >= kTimes[3] ? c - kTimes[3] : -1;
        } else if (c < kBotC2.first) {
            e.progress = 0;
            e.selAge = -1;
        } else {
            word(kBotC2, 4, 1);
        }
    }
    if (!e.dying) {
        switch (e.role) {
        case kA:
            if (c == 0x3C) blend(0x437, 10);
            if (c == kTimes[0] + 0x78) { blend(0x40A, 5); TodShot(*this, e, 2); }
            if (c > kTimes[0] + 0x78 && c < kTimes[1] && c % 10 == 0 && !e.finished) {
                bool ok; int m;
                randomShot(ok, m);
                if (ok) blend(m, 5);
                else { clear(); e.box = false; e.finished = true; front.todScript = kTimes[1] - 1; }
            }
            if (c == kTimes[1] + 0x78) { Sound(0x17A9); blend(0x415, 10); clear(); e.box = false; }
            die(MotionTicks(0x415) + kTimes[1] + 0x81);
            break;
        case kB:
            if (c == kTimes[2] - 200) blend(0x341, 10);
            if (c == kTimes[2] - 91) blend(0x335, 10);
            if (c == kTimes[2] - 21) {
                NewTask<TodFlashTask>(WorldTramp<&Impl::TaskTodTutFlash>, 0x004ACF00);
                Sound(0x316A9);
                Sound(0x1EA9);
                front.todLives = 2;
            }
            if (c == kTimes[2] + 0x78) { blend(0x33B, 10); front.todSlot[1 & 1] = 1; }
            if (c == kTimes[6] + 0x78) { blend(0x40A, 5); TodShot(*this, e, 2); }
            if (c > kTimes[6] + 0x78 && c % 12 == 0 && !e.finished) {
                bool ok; int m;
                randomShot(ok, m);
                if (ok) blend(m, 5);
                else finish(kTimes[6] + 0x79);
            }
            die(MotionTicks(0x415) + kTimes[6] + 0x7C);
            break;
        case kC:
            if (c == kTimes[3] - 60) e.box = true;
            if (c == kTimes[3] + 0x1E) {
                blend(0x40A, 5);
                TodShot(*this, e, 2);
                Sound(0x3416A9);
                Sound(0x216A9);
            }
            if (c == kTimes[3] + 0x23) blend(0x41C, 5);
            if (c == kTimes[6] - 30) { Sound(0x3E16A9); clear(); }
            if (c == kTimes[7] + 0x78) { blend(0x40A, 5); TodShot(*this, e, 2); }
            if (c > kTimes[7] + 0x78 && c % 10 == 0 && !e.finished) {
                bool ok; int m;
                randomShot(ok, m);
                if (ok) blend(m, 5);
                else finish(kTimes[7] + 0x79);
            }
            die(MotionTicks(0x415) + kTimes[7] + 0x7C);
            break;
            default: break;
        }
    } else {
        e.pos[1] -= 0.04f;  // 0x4AD370: sinks 0.04 per frame for 0x78 frames
        if (--e.sink <= 0) {
            EnemyDestroy(e);
            return;
        }
    }
    AnimDraw(e);
    EnemyShadow(e);
    if (e.box && !e.dying) {  // the word poster: the zombie's base projected into view space
        float world[3] = {e.body[0], e.pos[1] + 2.0f, e.body[2]}, view[3];
        mx::Transform(cam.view, world, view);
        if (view[2] < -1.0f) {
            const float dx = e.body[0] - cam.pos[0], dz = e.body[2] - cam.pos[2];
            const float dist = std::sqrt(dx * dx + dz * dz);
            const float color = dist <= 20 ? 0.f : dist >= 60 ? 1.f : (dist - 20) * 0.025f;
            e.anchor = {view[0], view[1], view[2]};
            const float closing = e.selAge >= 0 ? 1.f + 3.f * std::max(0.f, 1.f - float(e.selAge) / 12.f) : 1.f;
            TodTutorialPoster(*this, {view[0], view[1], view[2]}, e.word, e.progress, e.selAge >= 0, color, closing);
        }
    }
    if (front.tutPause == 0) {
        ++e.anim.counter[0];
        ++e.clock;
    }
}

}  // namespace game

// =====================================================================================================================
// Demo (game mode 5, Tod_e 0x411820): the idle loop plays arcade stage 1, scene 4 ("Defeat 10 zombies in 30 seconds") for the player
// =====================================================================================================================
namespace game {

void TodDemoStart(World::Impl& w);  // world_tod_menu.cpp

void World::Impl::TodDemoFrame() {
    if (subState == 0) {
        SoundStopAll();
        TodDemoStart(*this);  // StartStage switches to game mode 6
    }
}

}  // namespace game
