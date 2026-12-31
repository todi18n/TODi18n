// TOD tutorial mode (lesevtbl.bin, game type 2): the lesson ops of the event scripts and their tasks.
// Original code: Todus 0x420C50 (op 0x69), 0x44FBB0 (0x6A), 0x49ED90 (0x72), 0x44FDF0 (0x74), lesson object task 0x49EA10.
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>

#include "sound_table.h"
#include "game/tod_tables.h"
#include "game/world_internal.h"
#include "game/key_layout.h"
#include "game/typing_language.h"
#include "game/typing_rules.h"
#include "game/mstack.h"
#include "game/menu_text.h"
#include "game/tutorial_text.h"
#include "game/config_ui_draw.h"
#include "game/config_editor.h"
#include "game/world_config_menu.h"
#include "game/typing_names.h"
#include "game/shoot_camera.h"
#include "game/world_typing_drill_visuals.h"
#include "game/world_typing_drill_name.h"
#include "game/typing_language.h"

namespace game {
void TodTutorialRank(World::Impl& w, std::array<float, 3> view, int grade, int age);  // world_typing_hud.cpp
std::array<float, 2> TodTutorialPosterScreen(World::Impl& w, std::array<float, 3> view, int cells);
void TodPosterPlainAscii(bool on);  // world_typing_hud.cpp
void TodTutorialPoster(World::Impl& w, std::array<float, 3> view, const std::string& text, size_t progress, bool selected,
                       float frameColor, float pointerScale);
namespace {
void DrawTutorialText(World::Impl& w, const TutorialText& t, float x, float y, float alpha);
struct LessonObjectTask : WTask {
    int sprite = 0;
    float x = 0, y = 0, depth = 0;
    int life = 0;
    bool persist = false;
    int age = 0;
    bool model3d = false;  // record[0] == 0 && record[5] == 0: 0x49EBD0 draws the DC5000 Key Blaster's case (models 0x1BC0 / lid 0x1BC1)
    int lid = 0;           // DAT_00836344: the lid angle
};

// The rows of key boxes of the lesson screens are single pre-rendered sprites (US labels). For another keyboard layout the boxes whose
// key carries a different label get a black patch with the layout's label; positions were measured from the port's render
// (box centres, left to right, per line). Keys are listed in the sprite's reading order as US characters.
struct KeyRow { int sprite; const char* keys; int perLine; float x0, spacing, y0, y1; };
constexpr KeyRow kKeyRows[] = {
    {0xC35, "ASDFJKL;", 8, 235.f, 40, 203.f, 0}, {0xC37, "FJ", 2, 431.5f, 66.5f, 162.f, 0},
    {0xC39, "45RTFGVB", 8, 237.5f, 40, 150.5f, 0}, {0xC3A, "1QAZ", 4, 312.5f, 40, 150.5f, 0}, {0xC3B, "2WSX", 4, 312.5f, 40, 150.5f, 0},
    {0xC3C, "3EDC", 4, 312.5f, 40, 150.5f, 0},     {0xC3D, "67YUHJNM", 8, 237.5f, 40, 150.5f, 0}, {0xC3E, "8IK,", 4, 312.5f, 40, 150.5f, 0},
    {0xC3F, "9OL.", 4, 312.5f, 40, 150.5f, 0},     {0xC40, "0-P[];'/", 8, 250.5f, 36, 150.5f, 0},
    {0xC42, "0-=\\P[];'/", 5, 303.5f, 36.75f, 131.f, 168.f},
    {0xC44, "!@#$%", 5, 295.5f, 40, 150.5f, 0},    {0xC46, "^&*()?", 6, 275.5f, 40, 150.5f, 0},
};
// The left little finger's row (1 Q A Z) gets a fifth box on ISO keyboards, the key left of Z: the row is drawn kIsoRowShift to the left and the
// box (the sprite's rounded square with its offset shadow, rebuilt from rectangles) is added at the right end.
constexpr int kLittleFingerRow = 0xC3A;
constexpr float kIsoRowShift = -20.f;
float KeyRowShift(const World::Impl& w, int sprite) {
    return sprite == kLittleFingerRow && KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout)) ? kIsoRowShift : 0.f;
}
void PatchKeyRow(World::Impl& w, int sprite, float alpha) {
    const auto layout = KeyLayout(w.tutorial.layout);
    const float dx = KeyRowShift(w, sprite);
    if (dx != 0.f) {
        const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
        const uint32_t green = (a << 24) | 0x0030F030u, black = a << 24;
        const float x = 312.5f + 40.f * 4 + dx, y = 150.5f;
        w.hud.keyLabels.push_back({x + 2.f, y + 2.f, 0.f, 0, 0, 26.f, 26.f, green});  // the shadow edge
        w.hud.keyLabels.push_back({x + 2.f, y + 2.f, 0.f, 0, 0, 24.f, 24.f, black});
        w.hud.keyLabels.push_back({x, y, 0.f, 0, 0, 26.f, 26.f, green});                // the box
        w.hud.keyLabels.push_back({x, y, 0.f, 0, 0, 24.f, 24.f, black});
        w.hud.keyLabels.push_back({x, y, 17.f, KeyLabelFor(layout, kIsoKeyChar), green, 0, 0, 0});
    }
    if (layout == KeyLayout::US) return;
    for (const KeyRow& row : kKeyRows) {
        if (row.sprite != sprite) continue;
        const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
        int i = 0;
        for (const char* k = row.keys; *k; ++k, ++i) {
            const unsigned char us = (unsigned char)*k;
            if (!KeyLabelDiffers(layout, us)) continue;
            const int line = i / row.perLine, column = i % row.perLine;
            w.hud.keyLabels.push_back({row.x0 + dx + row.spacing * float(column), line ? row.y1 : row.y0, 17.f, KeyLabelFor(layout, us),
                                       (a << 24) | 0x0030F030u, 22.f, 23.f, a << 24});
        }
        return;
    }
}

// 0x0049EA10: fade in over ten frames, plain, fade out over the last ten; persistent objects stay until 0x00A37A46 is set.
void LessonObjectFrame(Task& task) {
    auto& world = *CurrentWorld();
    auto& o = task.As<LessonObjectTask>();
    ++o.age;
    if (o.model3d) {  // 0x49EBD0: the case flies in (z -= 3 per frame down to 0), the lid opens from frame 0x78 on, flag 6 removes it
        if (o.depth > 0.f) o.depth -= 3.f;
        if (o.age < 0x78) o.lid = 0; else if (o.lid < 0x6800) o.lid += 0x100;
        auto draw = [&](int id, const Mat4& m) {
            const int model = id;
            if (model > 0 && size_t(model) < world.modelLoaded.size() && !world.modelLoaded[size_t(model)]) world.ProcessRequest({0x50, uint32_t(model)});
            if (model > 0) if (auto* d = world.Draw(model, m, 8, 1.f, false, -1, false)) d->noMeshCull = true;
        };
        Mat4 base = Mat4::Identity();
        mx::Translate(base, o.x, o.y - 0.2027f, o.depth - 2.2032f);
        mx::RotX(base, 0xE7A0); mx::RotY(base, 0); mx::RotZ(base, 0);
        mx::Scale(base, 1.68f, 1.68f, 1.68f);
        Mat4 lid = base;  // the hinge: the lid turns about (0, .2027, 2.2032) of the base
        mx::Translate(lid, 0.f, 0.2027f, 2.2032f);
        mx::RotX(lid, o.lid);
        mx::Translate(lid, 0.f, -0.2027f, -2.2032f);
        draw(0x1BC1, lid);
        Mat4 body = Mat4::Identity();
        mx::Translate(body, o.x, o.y, o.depth);
        mx::RotX(body, 0xE7A0); mx::RotY(body, 0); mx::RotZ(body, 0);
        mx::Scale(body, 1.68f, 1.68f, 1.68f);
        draw(0x1BC0, body);
        if (world.runner->flags[6] == 1) world.ts.KillCurrent();
        return;
    }
    float alpha = 1.f;
    if (o.age < 10) alpha = float(o.age) * .1f;
    else if (o.life < 10 && !o.persist) alpha = float(o.life) * .1f;
    if (!getenv("TOD_TUT_GALLERY")) {  // (the debug gallery shows no lesson sprites)
        if (const TutorialText* text = TutorialTextFor(o.sprite)) {
            DrawTutorialText(world, *text, o.x, o.y, alpha);
        } else {
            world.TypingSprite(o.sprite, o.x + KeyRowShift(world, o.sprite), o.y, alpha, o.depth, 0xA, 0x0049EA10);
            PatchKeyRow(world, o.sprite, alpha);
        }
    }
    if (!o.persist) {
        if (--o.life < 0) world.ts.KillCurrent();
    } else if (world.runner->flags[6] == 1) {
        world.ts.KillCurrent();
    }
}


// The laptop of the lesson screen (keyboard task 0x49F160, state at +0x4C): it flies in towards the camera, waits, opens its lid and
// then stays; flag 0xF4 closes the lid and sends it back the way it came (states 5, 6); the keys are the model lists of 0x5E88AC. Positions are world space, the camera is set by ControllerFrame (0x49B9A0).
struct KeyboardTask : WTask {
    int state = 0;       // +0x4C
    float z = 0;         // +0x3C
    int rotX = 0x5200, rotZ = 0x1000, open = 0, wait = 0;  // +0x40, +0x48, +0x50, +0x54 (0x49F100 starts at 0x5200 / 0x1000)
};
// Todus 0x58C580 (US plain) / 0x58C5EC (US shifted) / 0x58C730 (keys that never change)
constexpr uint16_t kKeys0[] = {0x1bc2, 0x1bc3, 0x1bc4, 0x1bc5, 0x1bc6, 0x1bc7, 0x1bc8, 0x1bc9, 0x1bca, 0x1bcb, 0x1bcc, 0x1bd0, 0x1bd1, 0x1bd2, 0x1bd4, 0x1bd6, 0x1bdd, 0x1bde, 0x1be0, 0x1be1, 0x1be2, 0x1be3, 0x1be7, 0x1be8, 0x1be9, 0x1bea, 0x1beb, 0x1bee, 0x1bf0, 0x1bf1, 0x1bf3, 0x1bf4, 0x1bf5, 0x1bf6, 0x1bf7, 0x1bf8, 0x1bf9, 0x1c1a, 0x1c1c, 0x1c1e, 0x1c1f, 0x1c20, 0x1c21, 0x1c22, 0x1c24, 0x1c16, 0x1c19, 0x1bd5, 0x1bd3, 0x1bd5, 0x1bdf, 0x1c17, 0x1c18, 0};
constexpr uint16_t kKeys1[] = {0x1bfd, 0x1bfe, 0x1bff, 0x1c00, 0x1c01, 0x1c02, 0x1c03, 0x1c04, 0x1c05, 0x1c06, 0x1bcc, 0x1bd0, 0x1bd1, 0x1bd2, 0x1bd4, 0x1c08, 0x1bdd, 0x1bde, 0x1c0a, 0x1be1, 0x1be2, 0x1be3, 0x1c0c, 0x1be8, 0x1be9, 0x1bea, 0x1c0d, 0x1c10, 0x1bf0, 0x1bf1, 0x1bf3, 0x1bf4, 0x1bf5, 0x1c11, 0x1bf7, 0x1bf8, 0x1bf9, 0x1c14, 0x1c1c, 0x1c1e, 0x1c1f, 0x1c20, 0x1c21, 0x1c22, 0x1c24, 0x1c12, 0x1c13, 0x1bd5, 0x1bd3, 0x1bd5, 0x1bdf, 0x1c17, 0x1c18, 0};
constexpr uint16_t kKeysFixed[] = {0x1bcd, 0x1bce, 0x1bd8, 0x1bd9, 0x1bfa, 0x1bfb, 0x1bfc, 0x1c1b, 0x1c1d, 0};
// Todus data of the key practice (tables 0x58C704 / 0x58C994 / 0x58C8B4, the lists of 0x5E8810)
constexpr int kKeyIndex[95] = {0,1,46,3,4,5,7,46,9,0,8,18,15,22,33,37,0,1,2,3,4,5,6,7,8,9,45,45,15,18,33,37,2,10,11,14,16,17,19,20,21,23,24,25,28,29,30,31,32,34,35,36,38,39,40,41,42,43,44,26,13,27,6,22,12,10,11,14,16,17,19,20,21,23,24,25,28,29,30,31,32,34,35,36,38,39,40,41,42,43,44,26,13,27,12};  // 0x58C704, chars 0x20..0x7E
constexpr uint16_t kBigLetter[96] = {0x0,0xd40,0xd97,0xd42,0xd43,0xd44,0xd45,0xd99,0xd47,0xd48,0xd3f,0xd4f,0xd3b,0xd1a,0xd3c,0xd3d,0xd10,0xd11,0xd12,0xd13,0xd14,0xd15,0xd16,0xd17,0xd18,0xd19,0xd3e,0xd32,0xd52,0xd4a,0xd53,0xd54,0xd27,0xd29,0xd38,0xd36,0xd2b,0xd1f,0xd2c,0xd2d,0xd2e,0xd24,0xd2f,0xd30,0xd31,0xd3a,0xd39,0xd25,0xd26,0xd1d,0xd20,0xd2a,0xd21,0xd23,0xd37,0xd1e,0xd35,0xd22,0xd34,0xd28,0xd57,0xd33,0xd1b,0xd55,0xd56,0xd29,0xd38,0xd36,0xd2b,0xd1f,0xd2c,0xd2d,0xd2e,0xd24,0xd2f,0xd30,0xd31,0xd3a,0xd39,0xd25,0xd26,0xd1d,0xd20,0xd2a,0xd21,0xd23,0xd37,0xd1e,0xd35,0xd22,0xd34,0xd4e,0xd4c,0xd51,0xd49,0x0};  // 0x58C994, chars 0x20..
constexpr unsigned char kPractice0[] = {65,83,68,70,74,75,76,59,255,65,83,68,70,74,75,76,59,255,65,83,68,70,74,75,76,59,255,0};
constexpr unsigned char kPractice1[] = {49,81,65,90,255,50,87,83,88,255,51,69,68,67,255,52,53,82,84,70,71,86,66,255,49,81,65,90,255,49,81,65,90,255,50,87,83,88,255,50,87,83,88,255,51,69,68,67,255,51,69,68,67,255,52,53,82,84,70,71,86,66,255,52,53,82,84,70,71,86,66,255};
constexpr unsigned char kPractice2[] = {54,55,89,85,72,74,78,77,255,56,73,75,44,255,57,79,76,46,255,48,45,61,80,91,93,59,39,47,92,255,54,55,89,85,72,74,78,77,255,54,55,89,85,72,74,78,77,255,56,73,75,44,255,56,73,75,44,255,57,79,76,46,255,57,79,76,46,255,48,45,80,91,93,59,39,47,255,48,45,80,91,93,59,39,47,255,0,0,54,55,89,85,72,74,78,77,255,56,73,75,44,255,57,79,76,46,255,48,45,61,80,91,93,59,39,35,47,255,54,55,89,85,72,74,78,77,255,54,55,89,85,72,74,78,77,255,56,73,75,44,255,56,73,75,44,255,57,79,76,46,255,57,79,76,46,255,48,45,80,91,93,59,39,35,47,255,48,45,80,91,93,59,39,35,47,255};
constexpr unsigned char kPractice3[] = {3,255,33,64,35,36,37,94,38,42,40,41,95,43,123,125,58,34,60,62,63,255,2,255,1,255,33,64,35,36,37,255,0,255,94,38,42,40,41,63,255,33,64,35,36,37,255,33,64,35,36,37,255,94,38,42,40,41,63,255,94,38,42,40,41,63,255,0,3,255,33,34,127,36,37,94,38,42,40,41,95,43,123,125,58,64,126,60,62,63,255,2,255,1,255,33,34,127,36,37,255,0,255,94,38,42,40,41,63,255,33,34,127,36,37,255,33,34,127,36,37,255,94,38,42,40,41,63,255,94,38,42,40,41,63,255};
constexpr unsigned char kFinger[96] = {0,0,1,2,3,3,4,7,5,6,5,7,5,7,6,7,7,0,1,2,3,3,4,4,5,6,7,7,5,7,6,7,7,0,3,2,2,2,3,3,4,5,4,5,6,4,4,6,7,0,3,1,3,4,3,1,1,4,0,7,7,7,4,7,4,0,3,2,2,2,3,3,4,5,4,5,6,4,4,6,7,0,3,1,3,4,3,1,1,4,0,7,7,7,7,0};  // 0x58C8B4[char], chars 0x20..0x7E; the apostrophe (the table has the index finger there, but it is a right pinky key) is 7 here

// The finger a prompt shows. 0x58C8B4 is the original's table by character; five of its shifted symbols belong to another keyboard than the US
// one the lessons teach by position (@ is listed under the right pinky, " under the left ring, ( ) one finger early, ~ under the right pinky), which is
// what a US keyboard in the original shows. On any other layout the finger must be the one of the key's position (@ = Shift + 2 = left ring).
int FingerOf(const World::Impl& w, unsigned char key) {
    if (KeyLayout(w.tutorial.layout) != KeyLayout::US) {
        switch (key) {
        case '@': return 1;
        case '(': return 6;
        case ')': return 7;
        case '"': return 7;
        case '~': return 0;
        default: break;
        }
    }
    return kFinger[key - 0x20];
}

// The lesson scene's light (0x49B760 -> 0x4AFA60 with the context's angles 0 / 0x7FFF, colour 1, intensity 0.7): it shines from the camera side.
void Spr(World::Impl& w, int id, float x, float y, float depth, uint32_t flags, float alpha = 1.f, float sx = 1.f, float sy = 1.f);
void SceneLight(World::Impl& w) {
    w.light = {};
    w.light.intensity = 0.7f;
    w.light.pitch = 0;
    w.light.yaw = 0x7FFF;
}

// The laptop's keys are lit more softly than the global lesson light alone gives: in the original the bevelled skirt of every cap
// shades from white to grey (cap top ~0.97, gaps ~0.25). The directional light and ambient of the lesson context are the verified
// ones (intensity .7, angles 0 / 0x7FFF), but the port's coordinate frame differs from the original's and the unmodified light
// saturates the skirts to white, so the keys alone use a light fitted against the original's lesson-1 screenshot (blur-RMSE of the keyboard region .135 -> .090).
// The ISO key (kIsoKeyChar) has no model in the original's laptop: it is drawn as a flat cap by CapLabels and lit through this stand-in id,
// and counts as key index 53 of the group tables (the left hand's lower rows, next to Z).
constexpr int kIsoLitId = 0x2000, kIsoIndex = 53;
bool IsKeyModel(int id) { return id >= 0x1bc2 && id <= 0x1c24; }
void DrawSource(World::Impl& w, int id, const Mat4& m, int litId = 0) {  // litId: the key's glow is kept under the plain list's id (the shifted list has other models)
    const WorldLight saved = w.light;
    struct Restore { World::Impl& w; WorldLight l; ~Restore() { w.light = l; } } restore{w, saved};
    if (IsKeyModel(id)) {
        w.light.intensity = 0.55f; w.light.pitch = -6400; w.light.yaw = 22527;
    }
    const int model = id;
    if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
    if (model > 0) if (auto* d = w.Draw(model, m, 8, -1.0f, false, -1, false)) {
        d->noMeshCull = true;
        if (id == 0x14AF) {  // the lid's screen panel (diffuse .15, dark grey as in the original): the port's specular washes it out to a light gradient,
            // and its scene light is brighter; .55 fitted against the original's panel (40, 36, 33)
            auto edit = std::make_shared<ModelEdit>(); edit->clearSpecular = true; edit->diffuseScale = .55f; d->edit = edit;
        }
        auto it = w.tutorial.lit.find(litId ? litId : id);
        if (it != w.tutorial.lit.end()) {  // FUN_00489250: the key's material colour
            auto edit = std::make_shared<ModelEdit>();
            edit->diffuseRgb = true;
            for (int k = 0; k < 3; ++k) edit->color[k] = std::min(1.f, it->second[size_t(k)]);
            d->edit = edit;
        }
    }
}
// ---- the keys under the player's fingers (Todus 0x49E560, found in Tod_e.exe at 0x49E560: the key the player holds glows with colour 1 of the table
// 0x588FD8 = (1, .3, .3), the red of the lesson hints' pulse, and is drawn pushed in by 0.022 (_DAT_00589040); the original only knows the
// character keys, so Enter, Shift, Ctrl, Alt and Backspace stayed dark there). The port lights every key that is down, at any time the laptop is
// drawn, whether or not a lesson asks for a key.
constexpr float kPressDepth = 0.022f;
bool HeldKey(const World::Impl& w, int usage) { return usage >= 0 && usage < 256 && ((w.tutorial.held[size_t(usage >> 3)] >> (usage & 7)) & 1); }
bool ShiftHeld(const World::Impl& w) { return (w.tutorial.mods & 0x22) != 0; }  // either Shift swaps the whole keyboard to the shifted model list (0x49E6D0)
// The keys that never change with Shift (kKeysFixed, and the Backspace of the list) by USB usage; 0 for none.
int FixedKeyOfUsage(int usage) {
    // measured on the port's render (each model lit alone): the bottom row is Ctrl, S1, Alt, Space, Alt, S2, S3, Ctrl - S1 / S2 / S3 sit where the
    // Windows keys and the menu key are
    switch (usage) {
    case 42: return 0x1BD3;   // Backspace (the narrow ANSI key; an ISO keyboard's wide one is drawn over it by IsoShape)
    case 43: return 0x1C1D;   // Tab
    case 44: return 0x1C1B;   // Space
    case 57: return 0x1BD5;   // Caps Lock
    case 224: return 0x1BD8;  // left Ctrl
    case 227: return 0x1BFA;  // left GUI = S1
    case 226: return 0x1BCD;  // left Alt
    case 230: return 0x1BCE;  // right Alt / AltGr
    case 231: return 0x1BFB;  // right GUI = S2
    case 101: return 0x1BFC;  // menu = S3
    case 228: return 0x1BD9;  // right Ctrl
    default: return 0;
    }
}
// The key's glow id (the plain list's model id) for a USB usage, 0 when the laptop has no key there.
int LitIdOfUsage(const World::Impl& w, int usage) {
    switch (usage) {
    case 225: return 0x1C17;  // left Shift
    case 229: return 0x1C18;  // right Shift
    case 40: case 88: return 0x1BDF;  // Enter, keypad Enter
    case 100: return KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout)) ? kIsoLitId : 0;
    default: break;
    }
    if (const int fixed = FixedKeyOfUsage(usage)) return fixed;
    const char ch = TypingKeyCharacter(uint16_t(usage), false, TypingKeyboard::US);
    if (ch <= 0x20 || ch >= 0x7F) return 0;
    const int index = kKeyIndex[ch - 0x20];
    return index >= 0 && index < 47 ? kKeys0[index] : 0;
}
void HeldKeyLights(World::Impl& w) {
    // test hook: TOD_TUT_HOLD="225,20,230" holds these USB usages as if they were down on the keyboard (screenshots of the key lights)
    if (static const char* hold = getenv("TOD_TUT_HOLD"); hold)
        for (const char* p = hold; *p;) {
            char* end; const long usage = strtol(p, &end, 10);
            if (end == p) break;
            if (usage >= 0 && usage < 256) w.tutorial.held[size_t(usage >> 3)] |= uint8_t(1u << (usage & 7));
            if (usage == 225) w.tutorial.mods |= 0x02;
            if (usage == 229) w.tutorial.mods |= 0x20;
            p = *end ? end + 1 : end;
        }
    w.tutorial.pressed.clear();
    const float pulse = (float(w.frame % 30) * .033333335f + 1.f) * .75f;
    const auto press = [&](int id) {
        w.tutorial.lit[id] = {pulse, .3f * pulse, .3f * pulse};
        w.tutorial.pressed.push_back(id);
    };
    for (int usage = 4; usage < 256; ++usage) if (HeldKey(w, usage)) if (const int id = LitIdOfUsage(w, usage)) press(id);
}
bool IsPressed(const World::Impl& w, int litId) { return std::find(w.tutorial.pressed.begin(), w.tutorial.pressed.end(), litId) != w.tutorial.pressed.end(); }
// The caps of the laptop (lid open, state 4) in the 640 x 480 view, measured from the port's render: the US character of the
// position and the centre of the cap's top face. Used to put the labels of another physical layout over the US art.
struct Cap { char us; float x, y; };
constexpr Cap kCaps[] = {
    {'`', 89.5f, 320}, {'1', 122.5f, 320}, {'2', 154.5f, 320}, {'3', 187.5f, 320}, {'4', 219.5f, 320}, {'5', 252.5f, 320}, {'6', 285.f, 320},
    {'7', 317.5f, 320}, {'8', 350.f, 320}, {'9', 382.5f, 320}, {'0', 415.f, 320}, {'-', 447.5f, 320}, {'=', 480.f, 320}, {'\\', 512.5f, 320},
    {'q', 138.f, 352}, {'w', 170.5f, 352}, {'e', 202.5f, 352}, {'r', 235.5f, 352}, {'t', 267.5f, 352}, {'y', 300.5f, 352}, {'u', 332.5f, 352},
    {'i', 365.f, 352}, {'o', 398.f, 352}, {'p', 430.f, 352}, {'[', 463.f, 352}, {']', 495.f, 352},
    {'a', 144.5f, 385}, {'s', 177.f, 385}, {'d', 209.5f, 385}, {'f', 242.f, 385}, {'g', 274.5f, 385}, {'h', 306.5f, 385}, {'j', 339.5f, 385},
    {'k', 371.5f, 385}, {'l', 404.f, 385}, {';', 437.f, 385}, {'\'', 469.f, 385},
    {'z', 163.f, 416}, {'x', 195.5f, 416}, {'c', 227.5f, 416}, {'v', 260.5f, 416}, {'b', 292.5f, 416}, {'n', 325.f, 416}, {'m', 357.5f, 416},
    {',', 390.f, 416}, {'.', 422.f, 416}, {'/', 454.5f, 416},
};
// The USB usage of the key at the position of a cap's US character (the held keys are by position, like the lessons).
int UsageOfCap(unsigned char us) {
    for (int usage = 4; usage <= 56; ++usage) if (TypingKeyCharacter(uint16_t(usage), false, TypingKeyboard::US) == char(us)) return usage;
    return 0;
}
// The character the US art shows on the cap while Shift is held (the shifted model list; letters stay capitals).
uint32_t UsShiftedChar(unsigned char us) {
    static const char kPlain[] = "`1234567890-=[]\\;',./", kShifted[] = "~!@#$%^&*()_+{}|:\"<>?";
    if (us >= 'a' && us <= 'z') return uint32_t(us - 32);
    for (int i = 0; kPlain[i]; ++i) if (kPlain[i] == char(us)) return uint32_t(kShifted[i]);
    return us;
}
// The label of the unshifted level as printed on the caps (capitals for the letters the art has to be patched with).
uint32_t CapPlainLabel(KeyLayout layout, unsigned char us) {
    uint32_t capLabel = KeyLabelFor(layout, us);
    if (capLabel == 0xE4 || capLabel == 0xF6 || capLabel == 0xFC || capLabel == 0xF1) capLabel -= 0x20;  // printed as capitals on the caps
    if ((layout == KeyLayout::PT || layout == KeyLayout::PTBR) && capLabel == 0xE7) capLabel = 0xC7;  // Ç on the caps
    if (layout == KeyLayout::RO && (capLabel == 0xE2 || capLabel == 0xEE)) capLabel -= 0x20;  // Romanian: Â Î
    if (layout == KeyLayout::RO && (capLabel == 0x103 || capLabel == 0x219 || capLabel == 0x21B)) capLabel -= 1;  // Ă Ș Ț
    if (layout == KeyLayout::TR && (capLabel == 0xE7 || capLabel == 0x15F || capLabel == 0x11F)) capLabel = capLabel == 0xE7 ? 0xC7 : capLabel - 1;  // c-cedilla, s-cedilla, g-breve: capitals on the caps
    return capLabel;
}
// While AltGr (the right Alt key) is held, the keys that type something with it show that character (German Q: @); 0 = the key keeps its label.
uint32_t AltGrLabel(const World::Impl& w, KeyLayout layout, int usage, bool shift) {
    if (!usage || !HeldKey(w, 230)) return 0;
    return uint32_t((unsigned char)KeyAltGrAsciiFor(layout, uint16_t(usage), shift));
}
// The label of the cap at `us` for the level held now (plain, Shift, AltGr), for the flat caps of the ISO shape.
uint32_t CapLevelLabel(const World::Impl& w, KeyLayout layout, unsigned char us, int usage, uint32_t plain) {
    uint32_t label = plain;
    if (ShiftHeld(w)) if (const uint32_t shifted = KeyShiftLabelFor(layout, us)) label = shifted;
    if (const uint32_t altGr = AltGrLabel(w, layout, usage, ShiftHeld(w))) label = altGr;
    return label;
}
// The right edge of an ISO keyboard (the art is ANSI): Backspace is wide (the top row has no key of the backslash's place), Enter is tall with
// the wide part on top, and the key of the ANSI backslash sits right of the apostrophe key (German "#"). Drawn as flat caps over the deck.
void IsoShape(World::Impl& w, KeyLayout layout) {
    constexpr uint32_t kDeck = 0xFFE2E2E2u, kEdge = 0xFFA8A8A8u, kInk = 0xFF1E1E1Eu;
    const auto capColour = [&](int id) {
        std::array<float, 3> c = {1.f, 1.f, 1.f};
        const auto it = w.tutorial.lit.find(id);
        if (it != w.tutorial.lit.end()) for (int k = 0; k < 3; ++k) c[size_t(k)] = std::min(1.f, it->second[size_t(k)]);
        return 0xFF000000u | (uint32_t(250 * c[0]) << 16) | (uint32_t(250 * c[1]) << 8) | uint32_t(250 * c[2]);
    };
    // rectangle given by its edges
    const auto rect = [&](float x1, float y1, float x2, float y2, uint32_t colour) {
        w.hud.keyLabels.push_back({(x1 + x2) * .5f, (y1 + y2) * .5f, 0.f, 0, 0, x2 - x1, y2 - y1, colour});
    };
    // the deck where the ANSI keys were (the old Enter, the backslash key, the narrow Backspace)
    rect(497.f, 303.f, 562.f, 337.f, kDeck);
    rect(513.f, 336.f, 562.f, 369.f, kDeck);
    rect(489.f, 369.f, 562.f, 400.f, kDeck);
    // Backspace over the old backslash and Backspace keys
    rect(499.f, 305.f, 561.f, 335.f, kEdge);
    rect(500.f, 306.f, 560.f, 334.f, capColour(0x1BD3));
    w.hud.keyLabels.push_back({530.f, 320.f, 15.f, 0x2190, kInk, 0, 0, 0});
    // Enter: wide top part, narrower bottom part
    const uint32_t enter = capColour(0x1BDF);
    rect(515.f, 337.f, 561.f, 369.f, kEdge);
    rect(520.f, 366.f, 561.f, 399.f, kEdge);
    rect(516.f, 338.f, 560.f, 368.f, enter);
    rect(521.f, 366.f, 560.f, 398.f, enter);
    w.hud.keyLabels.push_back({540.f, 382.f, 15.f, 0x21B5, kInk, 0, 0, 0});
    // the backslash's key right of the apostrophe key
    const unsigned char us = '\\';
    const int index = kKeyIndex[us - 0x20];
    rect(488.f, 370.f, 517.f, 399.f, kEdge);
    rect(489.f, 371.f, 516.f, 398.f, capColour(kKeys0[index]));
    w.hud.keyLabels.push_back({502.5f, 385.f, 15.f, CapLevelLabel(w, layout, us, 49, KeyLabelFor(layout, us)), kInk, 0, 0, 0});
}
void CapLabels(World::Impl& w) {
    const auto layout = KeyLayout(w.tutorial.layout);
    if (layout == KeyLayout::US) return;
    const bool shift = ShiftHeld(w);
    for (const Cap& cap : kCaps) {
        const unsigned char us = (unsigned char)cap.us;
        if (us == '\\' && KeyLayoutHasIsoKey(layout)) continue;  // drawn in its ISO place by IsoShape
        // The level the keys show: plain, or - while a Shift is held - the shifted one, and AltGr's (the original has no small second label on a cap,
        // the caps change with Shift: the shifted model list; the layouts' own labels are patched over the art the same way).
        // The art is the US one: unshifted it shows the US character, shifted the US shifted character (letters: the capital either way).
        const uint32_t plain = CapPlainLabel(layout, us);
        uint32_t label = plain;
        bool patch = KeyLabelDiffers(layout, us);
        if (shift) {
            const uint32_t shifted = KeyShiftLabelFor(layout, us);
            if (shifted) label = shifted;
            patch = label != UsShiftedChar(us);
        }
        if (const uint32_t altGr = AltGrLabel(w, layout, UsageOfCap(us), shift)) { label = altGr; patch = true; }
        if (!patch) continue;
        // the cap is white (250) and takes the glow colour of FUN_00489250 when lit: cover the US label with that colour
        std::array<float, 3> c = {1.f, 1.f, 1.f};
        const int index = kKeyIndex[us - 0x20];
        if (index >= 0 && index < int(sizeof(kKeys0) / sizeof(kKeys0[0])) - 1) {
            const auto it = w.tutorial.lit.find(kKeys0[index]);
            if (it != w.tutorial.lit.end()) for (int k = 0; k < 3; ++k) c[size_t(k)] = std::min(1.f, it->second[size_t(k)]);
        }
        const uint32_t bg = 0xFF000000u | (uint32_t(250 * c[0]) << 16) | (uint32_t(250 * c[1]) << 8) | uint32_t(250 * c[2]);
        w.hud.keyLabels.push_back({cap.x, cap.y, 15.f, label, 0xFF1E1E1Eu, 22.f, 20.f, bg});
    }
    // The ISO keyboards of Germany and France have a key between the left Shift and the Y / W key, which the US laptop lacks (the ANSI-shaped
    // layouts - Arabic, Persian, Urdu, the Indian ones, JIS, Korean, Yoruba - are drawn on the US art): Shift shrinks to a short key with its
    // arrow and the separate key "< >" takes the right part of the old Shift face. The lessons ask for it as kIsoKeyChar; it glows like the other caps (stand-in id kIsoLitId).
    if (!KeyLayoutHasIsoKey(layout)) return;
    constexpr uint32_t kInk = 0xFF1E1E1Eu;
    const auto capColour = [&](int id) {  // white (250), or the glow colour of FUN_00489250 when the key is lit
        std::array<float, 3> c = {1.f, 1.f, 1.f};
        const auto it = w.tutorial.lit.find(id);
        if (it != w.tutorial.lit.end()) for (int k = 0; k < 3; ++k) c[size_t(k)] = std::min(1.f, it->second[size_t(k)]);
        return 0xFF000000u | (uint32_t(250 * c[0]) << 16) | (uint32_t(250 * c[1]) << 8) | uint32_t(250 * c[2]);
    };
    const uint32_t shiftCap = capColour(0x1C17), isoCap = capColour(kIsoLitId);
    // The art draws one wide Shift key (x 78..145, y 402..429): cover it with two caps and a gap like the one between the other keys
    // (a darker shadow edge, then the deck), so they read as two keys.
    const auto rect = [&](float x1, float x2, float y1, float y2, uint32_t colour) {
        w.hud.keyLabels.push_back({(x1 + x2) * .5f, (y1 + y2) * .5f, 0.f, 0, 0, x2 - x1, y2 - y1, colour});
    };
    rect(79.f, 110.f, 403.f, 428.f, shiftCap);                                            // hides "Shift", the left cap
    rect(110.f, 116.f, 402.f, 430.f, 0xFFEEEEEEu);                                        // the gap, as tall as the key with its edge
    rect(110.f, 111.5f, 402.f, 430.f, 0xFFA0A0A0u);                                       // the dark edge of the Shift cap
    rect(111.5f, 113.f, 402.f, 430.f, 0xFFCCCCCCu);                                       // and its fade
    rect(116.f, 145.f, 403.f, 428.f, isoCap);                                             // the "< >" cap
    w.hud.keyLabels.push_back({95.f, 416.f, 15.f, 0x21E7, kInk, 0, 0, 0});               // the arrow
    uint32_t isoLabel = KeyLabelFor(layout, kIsoKeyChar);
    if (ShiftHeld(w)) isoLabel = layout == KeyLayout::PTBR ? uint32_t('|') : uint32_t('>');
    if (const uint32_t altGr = AltGrLabel(w, layout, 100, ShiftHeld(w))) isoLabel = altGr;
    w.hud.keyLabels.push_back({130.5f, 416.f, 15.f, isoLabel, kInk, 0, 0, 0});
    IsoShape(w, layout);
}
// Screen y of the lid's front edge while it opens / closes (the lid hinges at the back and uncovers the keys from the front row up), measured on the port:
// the highest cap row that shows, by the lid angle (0x8000 = fully open). 0 = the lid no longer covers any key.
float LidEdgeY(int open) {
    static constexpr struct { int open; float y; } kEdge[] = {{0x2800, 490.f}, {0x3000, 460.f}, {0x3400, 432.f}, {0x3800, 407.f}, {0x3C00, 388.f},
                                                              {0x4000, 369.f}, {0x4400, 325.f}, {0x4800, 312.f}, {0x5000, 304.f}, {0x5400, 0.f}};
    if (open >= kEdge[9].open) return 0.f;
    if (open <= kEdge[0].open) return kEdge[0].y;
    for (int i = 1; i < 10; ++i)
        if (open <= kEdge[i].open) return kEdge[i - 1].y + (kEdge[i].y - kEdge[i - 1].y) * float(open - kEdge[i - 1].open) / float(kEdge[i].open - kEdge[i - 1].open);
    return 0.f;
}
// The layout labels over the keys the lid has uncovered (all of them once it stands open): a flat overlay cannot follow the lid, so a label only appears
// when its whole row is clear of the lid's edge.
void CapLabelsUncovered(World::Impl& w, int open) {
    const size_t first = w.hud.keyLabels.size();
    CapLabels(w);
    const float edge = LidEdgeY(open);
    if (edge <= 0.f) return;
    auto& labels = w.hud.keyLabels;
    labels.erase(std::remove_if(labels.begin() + long(first), labels.end(), [&](const WorldHud::KeyLabel& l) {
        return l.y - (l.bgH > 0.f ? l.bgH * .5f : std::max(l.h * .5f, 10.f)) < edge + 14.f;  // (+14: the measured edge is the first bright pixel of a cap)
    }), labels.end());
}
void KeyboardFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& k = task.As<KeyboardTask>();
    SceneLight(w);
    w.tutorial.lit.swap(w.tutorial.litNext);
    w.tutorial.litFrame = w.frame;
    w.tutorial.litNext.clear();
    HeldKeyLights(w);
    Mat4 m;
    auto place = [&](int rx, float dz = 0.f) {
        m = Mat4::Identity();
        mx::Translate(m, 0.0f, 2.6934f, k.z + dz);
        mx::RotX(m, -rx); mx::RotY(m, 0); mx::RotZ(m, -k.rotZ);
    };
    if (w.tutorial.closing && k.state < 5) k.state = 5;  // 0x49F160: flag 0xF4
    if (getenv("TOD_TUT_GALLERY")) { k.state = 4; w.tutorial.keyboardState = 4; return; }  // debug gallery: no laptop
    if (w.tutorial.fullScene) { w.tutorial.keyboardState = k.state; return; }  // lesson 5's drill: the room fills the screen
    switch (k.state) {
    case 0:  // flies in: -1 a frame until -35.575, turning by 0x400 a frame
        if (k.z <= -35.575f) { k.z = -35.575f; k.rotX = 0xC000; k.rotZ = 0x8000; k.wait = 0; ++k.state; break; }
        k.z -= 1.0f; k.rotX -= 0x400; k.rotZ -= 0x400;
        break;
    case 1:
        if (++k.wait > 0x1D) { w.TypingSound(0x5B17A9); k.wait = 0; ++k.state; }
        break;
    case 2:  // the lid opens (original: rotX + open; the port's negated angles need rotX - open, else the lid swings through the base)
        place(k.rotX - k.open); DrawSource(w, 0x14AF, m);
        k.open += 0x200;
        if (k.open == 0x8000) { k.wait = 0; ++k.state; }
        break;
    case 3:
        place(k.rotX - k.open); DrawSource(w, 0x14AF, m);
        if (++k.wait > 0x1D) { w.TypingSound(0x5917A9); k.wait = 0; ++k.state; }
        break;
    case 4:
        place(k.rotX); DrawSource(w, 0x14AC, m); DrawSource(w, 0x14AD, m); DrawSource(w, 0x14AE, m);
        // 0x49F4B0 / 0x49F770: the LED light beams above the hinge (green steady; red flickers for 120 of every 600 frames, another blinks)
        Spr(w, 0xD9C, 471.f, 294.f, 1.f, 0x8AA, .6f, .86f, .86f);
        if (!(w.Rand(0x0049F770) & 1) && w.frame % 600 < 0x78) Spr(w, 0xD9D, 500.f, 294.f, 1.f, 0x8AA, .42f, .86f, .86f);
        if (!(w.frame & 1) && (w.frame & 0x400)) Spr(w, 0xD9E, 530.f, 294.f, 1.f, 0x8AA, .6f, .86f, .86f);
        break;
    case 5:  // the lid closes (0x200 a frame), then the laptop flies back out (+1 a frame, turning by 0x400) until z >= 0
        if (k.open != 0) {
            k.open -= 0x200;
            place(k.rotX - k.open); DrawSource(w, 0x14AF, m);
            break;
        }
        if (k.z >= 0.f) { k.state = 6; break; }
        k.z += 1.0f; k.rotX += 0x400; k.rotZ += 0x400;
        break;
    case 6:  // gone: the voice stops, the task ends
        w.TypingSound(0x80000002u);
        w.tutorial.keyboardState = -1;
        w.ts.KillCurrent();
        return;
    default: break;
    }
    w.tutorial.keyboardState = k.state;
    if (k.z < -3.0f) {  // 0x49F8D0 base + screen, 0x49F5C0 the keys
        place(k.rotX); DrawSource(w, 0x14AA, m);
        place(k.rotX - k.open); DrawSource(w, 0x14AB, m);
        // 0x49E6D0: while either Shift is held the keys are the models of the shifted list (the caps show ! @ # ... instead of 1 2 3 ...)
        const uint16_t* list = ShiftHeld(w) ? kKeys1 : kKeys0;
        place(k.rotX, kPressDepth);
        const Mat4 mDown = m;
        place(k.rotX);
        for (int i = 0; kKeys0[i]; ++i) DrawSource(w, list[i], IsPressed(w, kKeys0[i]) ? mDown : m, kKeys0[i]);
        for (const uint16_t* id = kKeysFixed; *id; ++id) DrawSource(w, *id, IsPressed(w, *id) ? mDown : m);
        // the labels of a non-US layout also while the lid opens and closes, for the rows it has uncovered (not only when fully open)
        if (k.state == 4 || k.state == 3 || k.state == 2 || k.state == 5) CapLabelsUncovered(w, k.open);
    }
}

// Flag 4 handler 0x49B590 (set 0 only) -> task 0x49B5D0: the pair of hands (models 0x1B9E / 0x1B9F) over the keyboard, faded in over 60 frames
// (alpha 0.8 at most) until flag 6.
struct HandsTask : WTask { int age = 0; };
void HandsFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& h = task.As<HandsTask>();
    ++h.age;
    w.hud.keyLabelsUnderModels = true;
    const float alpha = (h.age < 60 ? float(h.age) * .016666668f : 1.f) * .8f;
    Mat4 m = Mat4::Identity();
    // FUN_0049B5D0: translate (0x3D75C28F, 0x401C28F6, 0xC20F8106), then FUN_004C42C0(0xDEC0) = RotX, FUN_004C44A0(0) = RotZ and FUN_004C43B0(0x8240) =
    // RotY (that is the heading: the hands are turned about the up axis, not about Z), no negation, scale 0.8. kCameraComp: the port lifts the lesson
    // camera by 0.16 (TutorialCamera) where the original shifts the screen, which moves the nearer hands more than the keyboard; +0.14 was fitted
    // against a photo of the original (aligned on the key grid): fingertips on the upper part of the home row keys, thumbs at the space bar.
    constexpr float kCameraComp = 0.14f;
    mx::Translate(m, 0.0597f, 2.4399f + kCameraComp, -35.8766f);
    mx::RotX(m, 0xDEC0); mx::RotZ(m, 0); mx::RotY(m, 0x8240);
    mx::Scale(m, .8f, .8f, .8f);
    for (int id : {0x1B9E, 0x1B9F}) {
        const int model = id;
        if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
        if (model > 0) if (auto* d = w.Draw(model, m, 8, alpha, false, -1, false)) { d->noMeshCull = true; d->hudLayer = true; }  // drawn with the HUD, after the key patches (which sort before the models)
    }
    if (w.runner->flags[6] == 1) { --w.tutorial.keyTasks; w.ts.KillCurrent(); }
}

struct ControllerTask : WTask {
    int kind = 0;
    int age = 0;           // +0x1328 (0x4C9: frames of the script state)
    int menuAge = 0;       // +0x1328 / 0x4CA: frames in the set menu
    int lecture = -1;      // +0x132C: the instructor's intro counter (0 .. 0x2F8; -1 not started)
    int motion = 0x3F1, motionAge = 0;  // the instructor's current motion (Todus id; 0x3F1 idle, 0x3EC pointing)
    int voiceLeft = 0;     // frames left of the estimated voice line (0x4B9380 asks the voice stream)
    float apos[3] = {14.f, -12.f, 0.f}; int arot = 0x1000;  // +0x40.. / +0x68
    int cursor = 0;        // 0x4D5: the menu entry
    int state = 0;         // 0 set menu (0x49CF30), 1 waiting for the practice actor (0x49D280), 2 running a script (0x49D3C0), 3 TRAINING IS OVER / RETRY (0x49D560), 4 leaving (0x49DD50)
    int resultCursor = 1;  // 0x4D6: YES (retry) / NO
    bool help = true;      // 0x4DB: the SELECT / OK help is shown
    bool seenClear = false;
    // Lesson 3 (kind 5, 0x49C680): the registered keys (player +0x13B8), the letter-count row index (+0x1358), sub-state (+0x135C)
    std::string keys;
    int repsIdx = 1, sub = 0;
    bool regInit = false;
    bool dirty = false;  // DAT_0083634c: the lesson progress was raised during this visit
    bool variantHooked = false;  // TOD_TUT_VARIANT test hook already applied
};

// Todus tables (the port's exe image is the Hod2 one): 0x58BF50 / 0x58BEF8 per lesson set, lists 0x58C3E0 (entry base sprite; +1 when not selected),
// the entry voices 0x58C46C.
constexpr int kSetLabel[5] = {0xC26, 0xC83, 0xCC6, 0xCEC, 0xCB0};
constexpr int kSetHeading[5] = {0xC20, 0xC77, 0xCAD, 0xCEB, 0xDDD};
constexpr int kList0[] = {0xC27, 0xC29, 0xC2B, 0xC2D, 0xC2F};
constexpr int kList1[] = {0xC84, 0xC86, 0xC88, 0xC8A, 0xC8C};
constexpr int kList2[] = {0xCB1, 0xCB2};
constexpr int kList3[] = {0xCC9, 0xCCB, 0xCCD, 0xCCF, 0xCC7, 0xCD1};
constexpr int kList4[] = {0xC86, 0xC88, 0xC8A, 0xC8C};
constexpr const int* kLists[5] = {kList0, kList1, kList2, kList3, kList4};
constexpr int kListCount[5] = {5, 5, 2, 6, 4};
constexpr uint32_t kEntryVoice[5] = {0x2000009b, 0x200000af, 0xC57, 0xC57, 0xC57};

// A translated text (lang/LANG.menu, tutorial_text.h) drawn live where the English sprite would be: bars (entries, option boxes) as in the editor's
// lists, title bars as the editor's title bar, the rest as plain text; shrunk to fit the sprite's box. (x, y) is the sprite's centre.
// The label of a key-help row of the left panel (these have no sprite: ids 0x1001.. of the menu file), the English one without a row.
std::string HelpLabel(int id, const char* english) {
    const TutorialText* t = TutorialTextFor(id);
    return t ? t->text : std::string(english);
}

void DrawTutorialText(World::Impl& w, const TutorialText& t, float x, float y, float alpha) {
    const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f) << 24;
    auto fitted = [&](float size, float width) { const float tw = ui::TextWidth(t.text, size, true); return tw > width ? std::max(8.f, size * width / tw) : size; };
    switch (t.kind) {
    case TutorialTextKind::kTitle: ui::TitleBar(w, t.text); break;
    case TutorialTextKind::kParagraph: ui::Paragraph(w, x, y, t.text, t.size, t.width, 120.f, a | (ui::kGreen & 0xFFFFFFu), t.centered); break;
    case TutorialTextKind::kBoxRow: {  // sprite 0xC82: the labels 1st..5th over five empty boxes (48 x 45 px, 64 px apart, the first centred at x - 127)
        const uint32_t green = a | (ui::kGreen & 0xFFFFFFu);
        size_t at = 0;
        for (int i = 0; i < 5; ++i) {
            const float cx = x - 127.f + 64.f * float(i);
            ui::Outline(w, cx - 24, y - 13, cx + 24, y + 32.5f, green);
            const size_t end = std::min(t.text.find(' ', at), t.text.size());
            ui::TextCentered(w, cx, y - 16.f, t.text.substr(at, end - at), 20.f, green);
            at = std::min(end + 1, t.text.size());
        }
        break;
    }
    case TutorialTextKind::kBar: {
        const float x0 = x - t.width * .5f, x1 = x + t.width * .5f;
        const float size = fitted(15.f, t.width - 12.f);
        if (t.selected) ui::Fill(w, x0, y - 11, x1, y + 11, a | (ui::kGreen & 0xFFFFFFu));
        else ui::Outline(w, x0, y - 11, x1, y + 11, a | (ui::kGreen & 0xFFFFFFu));
        ui::TextCentered(w, x, y + size * .33f, t.text, size, t.selected ? a : (a | (ui::kGreen & 0xFFFFFFu)));
        break;
    }
    default: {
        const float size = fitted(t.large ? 22.f : 20.f, t.width);
        ui::TextCentered(w, x, y + size * .33f, t.text, size, a | (t.kind == TutorialTextKind::kYellow ? 0xFFFF00u : (ui::kGreen & 0xFFFFFFu)));
    }
    }
}

// A lesson sprite with the original's helper conventions: 0x49E970 (centred, fades in over ten frames) / 0x49B560 (stretched piece).
void Spr(World::Impl& w, int id, float x, float y, float depth, uint32_t flags, float alpha, float sx, float sy) {
    static const bool gallery = getenv("TOD_TUT_GALLERY") != nullptr;  // debug gallery: no lesson UI
    if (gallery) return;
    if (const TutorialText* text = TutorialTextFor(id)) { DrawTutorialText(w, *text, x, y, alpha); return; }
    // The lesson screen's text and box (depth 9.9 / 10) must lie behind the 3D instructor: his pointing arm crosses the box's left bar and has to
    // stay in front of it. The sprite depth maps to a z in front of the instructor's (z = (1 - 1/depth) * .9 + .1), so push that layer far back,
    // keeping the order among its sprites (the top line 9.9 in front of the heading 10).
    if (depth >= 9.f) depth *= 100.f;
    w.TypingSprite(id, x, y, alpha, depth, flags, 0x0049E970);
    if (!w.hudSprites.empty()) { w.hudSprites.back().sx = sx; w.hudSprites.back().sy = sy; }
}
// The key glyph of a lesson prompt (the sprite kBigLetter[key] inside the frame 0xD0B): on a non-US keyboard it shows the label that the
// key in that position carries there. Labels the sprite set has no glyph for (ä ö ü ß § ...) are drawn by the host (WorldHud::keyLabels).
constexpr float kPromptGlyphHeight = 24.f;
void BigKey(World::Impl& w, unsigned char key, float x, float y, float depth, float alpha, float height = kPromptGlyphHeight) {
    const auto layout = KeyLayout(w.tutorial.layout);
    if (layout != KeyLayout::US && key > 0x20 && key <= kIsoKeyChar && KeyLabelDiffers(layout, key)) {
        const uint32_t label = KeyLabelFor(layout, key);
        if (label > 0x20 && label < 0x7F && kBigLetter[label - 0x20]) { Spr(w, kBigLetter[label - 0x20], x, y, depth, 0xA, alpha); return; }
        const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
        w.hud.keyLabels.push_back({x, y, height, label, (a << 24) | 0x0030F030u, 0, 0, 0});
        return;
    }
    Spr(w, kBigLetter[key - 0x20], x, y, depth, 0xA, alpha);
}
// 0x49B3C0: the green 9-slice box (pieces 0xCF5..0xCFC, 8 px corners); with bottom == 0 only the title line 0xCF6.
void Box(World::Impl& w, float left, float top, float right, float bottom) {
    constexpr float kPiece = 8.f;    // size of a corner / edge piece
    constexpr float kDepth = 10.f;
    // Edges are tiled in 8 px pieces, the last one pushed back so that it ends exactly at the far corner: a one-pixel line stretched 47x in x does
    // not show up in the renderer, and stretched vertical edges came out broken or missing on the Pi's VC4 (a gap beside the heading, the right edge of
    // the Retry box gone); tiles that run on past the corner made the bottom bar too long.
    auto tileCount = [&](float from, float to) { return static_cast<int>(std::ceil((to - from) / kPiece)); };
    // Start of tile number `tile` along an edge from `from` to `to`; the last tile is pushed back to end exactly at `to`.
    auto tileStart = [&](float from, float to, int tile) { return std::min(from + static_cast<float>(tile) * kPiece, to - kPiece); };
    auto horizontalEdge = [&](int id, float y, float fromX, float toX) {  // the original's bottom bar is two pixels thick (rows bottom and bottom + 1)
        const int tiles = tileCount(fromX, toX);
        for (int tile = 0; tile < tiles; ++tile) {
            const float x = tileStart(fromX, toX, tile);
            Spr(w, id, x, y, kDepth, 5);
            Spr(w, id, x, y + 1, kDepth, 5);
        }
    };
    auto verticalEdge = [&](int id, float x, float fromY, float toY) {
        const int tiles = tileCount(fromY, toY);
        for (int tile = 0; tile < tiles; ++tile) Spr(w, id, x, tileStart(fromY, toY, tile), kDepth, 5);
    };
    // The top and title lines (2 px, rows y and y+1 as in the original) are drawn with the rotated, widened vertical-line piece 0xCFC; the stretched/tiled horizontal piece 0xCF6 is dropped at those rows by the renderer (cause unknown).
    auto topLine = [&](float y, float fromX, float toX) {
        // Depth 9.9: in front of the set heading / entry title (depth 10), which the top line crosses.
        Spr(w, 0xCFC, (fromX + toX) * .5f, y - 6.5f, kDepth - .1f, 0xA, 1, 2, (toX - fromX) * .125f);
        w.hudSprites.back().rot = 0x4000;
    };
    if (bottom == 0.f) { topLine(top, left, right); return; }
    topLine(top, left, right);
    Spr(w, 0xCF5, left, top, kDepth, 5);
    Spr(w, 0xCF7, right, top, kDepth, 5);
    verticalEdge(0xCF8, right, top + kPiece, bottom);
    Spr(w, 0xCF9, right, bottom, kDepth, 5);
    Spr(w, 0xCF9, right, bottom + 1, kDepth, 5);
    horizontalEdge(0xCFA, bottom, left + kPiece, right);
    Spr(w, 0xCFB, left, bottom, kDepth, 5);
    Spr(w, 0xCFB, left, bottom + 1, kDepth, 5);
    verticalEdge(0xCFC, left, top + kPiece, bottom);
}


// ---- the key practice (Todus 0x49FBB0 spawns, tasks 0x49FD60 / 0x4A03F0 / 0x4A04F0; lit keys 0x49EF40 / 0x49F730)
// A key of the laptop glows yellow (FUN_00489250 colour (1, 1, .3) * a pulse of .75..1.5).
void LightKey(World::Impl& w, unsigned char key, int mode) {
    if (key <= 0x20 || key > kIsoKeyChar) return;
    const float pulse = (float(w.frame % 30) * .033333335f + 1.f) * .75f;
    const float c[3] = {1.f, mode == 1 ? .3f : 1.f, mode == 1 ? .3f : .3f};
    if (key == kIsoKeyChar) { w.tutorial.litNext[kIsoLitId] = {c[0] * pulse, c[1] * pulse, c[2] * pulse}; return; }
    const int index = kKeyIndex[key - 0x20];
    if (index < 0 || index >= int(sizeof(kKeys0) / sizeof(kKeys0[0])) - 1) return;
    w.tutorial.litNext[kKeys0[index]] = {c[0] * pulse, c[1] * pulse, c[2] * pulse};
}
// FUN_0049EF40 with a key index of the group tables (0x5E888C): the key glows yellow.
void LightIndex(World::Impl& w, int index) {
    if (index == kIsoIndex) {
        const float pulse = (float(w.frame % 30) * .033333335f + 1.f) * .75f;
        w.tutorial.litNext[kIsoLitId] = {pulse, pulse, .3f * pulse};
        return;
    }
    if (index < 0 || index >= int(sizeof(kKeys0) / sizeof(kKeys0[0])) - 1) return;
    const float pulse = (float(w.frame % 30) * .033333335f + 1.f) * .75f;
    w.tutorial.litNext[kKeys0[index]] = {pulse, pulse, .3f * pulse};
}
// The four key groups of the timed drills' hint (0x58CB70 counts / 0x5E888C lists): 0, 1 left hand, 2, 3 right hand.
constexpr uint16_t kGroup0[] = {1, 2, 3, 4, 5, 34, 41, 17, 35, 38};
constexpr uint16_t kGroup1[] = {10, 36, 16, 19, 20, 44, 42, 14, 40, 11, kIsoIndex};  // the last one only with an ISO key
constexpr uint16_t kGroup2[] = {6, 7, 8, 9, 0, 22, 43, 39, 23, 31, 32, 18, 26, 27};
constexpr uint16_t kGroup3[] = {47, 46, 15, 21, 24, 25, 28, 29, 30, 33, 37, 45};
constexpr const uint16_t* kGroups[4] = {kGroup0, kGroup1, kGroup2, kGroup3};
constexpr int kGroupSize[4] = {10, 10, 14, 12};
int GroupSize(const World::Impl& w, int g) { return kGroupSize[g] + (g == 1 && KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout))); }
int GroupOf(unsigned char key) {  // FUN_0049FCB0
    if (key == kIsoKeyChar) return 1;
    if (key <= 0x20 || key >= 0x7F) return 0;
    const int index = kKeyIndex[key - 0x20];
    for (int g = 0; g < 4; ++g) for (int i = 0; i < kGroupSize[g]; ++i) if (kGroups[g][i] == index) return g;
    return 0;
}
void LightGroup(World::Impl& w, int g, const uint8_t* off = nullptr) {  // FUN_0049FA60 / the blinking variant of 0x49FAF0
    for (int i = 0; i < GroupSize(w, g); ++i) if (!off || !off[i]) LightIndex(w, kGroups[g][i]);
}

// The special keys of FUN_0049efe0: 0 left Shift, 1 right Shift, 2 Enter, 3 both Shifts (models 0x58CD44); colour table 0x58CD08: 0 white, 1 red, 2 yellow, 3 green, 4 blue.
void LightSpecial(World::Impl& w, int index, int colour) {
    static constexpr float kColour[5][3] = {{1, 1, 1}, {1, .3f, .3f}, {1, 1, .3f}, {.3f, 1, .3f}, {.3f, .3f, 1.2f}};
    const float pulse = colour == 0 ? 1.f : (float(w.frame % 30) * .033333335f + 1.f) * .75f;
    auto set = [&](int id) { w.tutorial.litNext[id] = {kColour[colour][0] * pulse, kColour[colour][1] * pulse, kColour[colour][2] * pulse}; };
    switch (index) {
    case 0: set(0x1C17); break;
    case 1: set(0x1C18); break;
    case 2: set(0x1BDF); break;
    case 3: set(0x1C17); set(0x1C18); break;
    default: break;
    }
}
// Table 0x5E88BC: the Shift a character needs (1 right: ! @ # $ %, 0 left: the other shifted ones, 2 none).
int ShiftSide(unsigned char key) {
    for (const char* t = "!@#$%"; *t; ++t) if (*t == char(key)) return 1;
    for (const char* t = "&^*()_+{}:\"<>?"; *t; ++t) if (*t == char(key)) return 0;
    return 2;
}
// FUN_0049eeb0(0, side, colour) of the prompts: the needed Shift key glows until it is held (then both Shift keys are plain).
void ShiftHint(World::Impl& w, unsigned char key, int colour) {
    const int side = ShiftSide(key);
    if (side == 2) return;
    const unsigned held = w.tutorial.mods & (side == 1 ? 0x20u : 0x02u);
    if (!held) LightSpecial(w, side, colour);
}

// Task 0x4A0280 (spawn mode 5): waits for a Shift key / Enter. 0 left Shift, 1 right Shift, 2 Enter, 3 either Shift.
struct ModWaitTask : WTask { int value = 0, age = 0, phase = 0, wait = 0; };
void ModWaitFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& k = task.As<ModWaitTask>();
    ++k.age;
    if (k.phase == 0) {
        const uint8_t m = w.tutorial.mods;
        const uint32_t b = w.pressed;
        bool ok = false;
        switch (k.value) {
        case 0: ok = m & 0x02; break;
        case 1: ok = m & 0x20; break;
        case 2: ok = (((b & 0xFFF) | ((b >> 16) & 0xFFF)) & 0xC) != 0; break;
        case 3: ok = m & 0x22; break;
            default: break;
        }
        if (getenv("TOD_TUT_AUTO") && k.age == 60) ok = true;  // test hook
        LightSpecial(w, k.value, 4);
        if (k.age % 600 == 0) {  // the reminder voice
            static constexpr uint32_t kVoice[4] = {0x20000090, 0x2000008e, 0x2000005b, 0x20000088};
            w.TypingSound(int(kVoice[k.value & 3] + (k.value == 2 ? (w.frame & 1) : 0)));
        }
        if (ok) { w.TypingSound(0x116a9); k.phase = 1; k.wait = 0; if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d mod wait %d satisfied\n", w.frame, k.value); }
    } else if (++k.wait > 10) { --w.tutorial.modWaits; w.ts.KillCurrent(); }
}

struct KeyTask : WTask {
    int mode = 0;          // 0 prompt (wait for the key), 1 highlight until flag 6, 4 highlight with the finger picture
    unsigned char key = 0;
    int age = 0, phase = 0;
    uint8_t off[16] = {};  // the timed hint: keys of the group already switched off (0x836330)
    int blinkEvery = 1;
    int frames = 0;        // frames since the prompt appeared (the key tile fades in on these, not on `age`, which runs at the lesson-2 pace)
    float paceAcc = 0;     // lesson 2's pace (F6 / F7): `age` advances when this reaches 1
    bool stalled = false;  // this frame did not advance `age` (nothing that counts ages may fire)
};
// The pace of lesson 2's timed prompt (1/8 steps, 8 = the original's); other lessons keep the original's.
float PaceOf(World::Impl& w) { return w.tutorial.type == 1 ? float(w.front.lesson.paceEighths) * .125f : 1.f; }
// The toast of F6 / F7: "Pace: 87.5%" on a dark pill, fading in, then out; `belowGauge` = while a timed prompt runs, else in the left panel above the instructor.
void PaceToast(World::Impl& w, bool belowGauge) {
    constexpr int kLife = 150, kFadeIn = 8, kFadeOut = 30;
    const int left = w.tutorial.paceToast;
    if (left <= 0) return;
    const float alpha = std::min({1.f, float(kLife - left + 1) / float(kFadeIn), float(left) / float(kFadeOut)});
    const int e = w.front.lesson.paceEighths;
    const std::string label = HelpLabel(0x1006, "Pace:"), value = std::to_string(e * 125 / 10) + (e & 1 ? ".5" : "") + "%";
    const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f) << 24, green = a | (ui::kGreen & 0xFFFFFFu);
    if (!belowGauge) {  // a row of the key help: the label ends in its colon at x 100 like the others, the value starts at x 106 where the key caps do
        constexpr float kRight = 100, kLeft = 106, kRoom = 60, kY = 152;  // the row after SELECT (y 80) and OK (y 116)
        float size = 15;
        const float tw = ui::TextWidth(label, size, true);
        if (tw > kRoom) size = std::max(8.f, size * kRoom / tw);
        ui::Text(w, kRight - ui::TextWidth(label, size, true), kY + 19, label, size, green);
        ui::Text(w, kLeft, kY + 19, value, 15, green);
        return;
    }
    // during a prompt: centred in the top part of the lesson screen, on the row of the n / m counter and in the size of a translated READY? (22 px)
    ui::TextCentered(w, 376, 105, label + " " + value, 22, green, true);
}
// Sprite ids of the timer bar (0x58CB78): the colour of each 90-frame stage, green, yellow, orange, red.
constexpr int kBarColour[4] = {0xDA7, 0xDAA, 0xDA8, 0xDA9};
constexpr int kBarNext[4] = {0xDAA, 0xDA8, 0xDA9, 0};
constexpr int kPraiseCount[5] = {10, 8, 8, 11, 11};
constexpr uint32_t kPraiseBase[5] = {0x200000c6, 0x200000d0, 0x200000d0, 0x200000bb, 0x200000d8};
// FUN_00499660: an answer after `age` frames is filed by speed.
void FileAnswer(World::Impl& w, int age, unsigned char key) {
    auto& t = w.tutorial;
    const int bucket = age < 0x5a ? 0 : age < 0xb4 ? 1 : age < 0x10e ? 2 : age < 0x168 ? 3 : 4;
    if (t.type != 0 && (bucket > 2 || t.count % 3 == 0)) w.TypingSound(int(kPraiseBase[bucket] + uint32_t(w.Rand(0x00499660) % kPraiseCount[bucket])));
    ++t.buckets[bucket];
    t.reaction[key] = age;
    ++t.count;
}
// FUN_0049FD60 for type != 0: the timed prompt (a 90-frame bar per colour, the hint of FUN_0049F970 after the first stage).
void TimedPrompt(World::Impl& w, struct KeyTask& k, bool tick = true, bool hint = true);
void KeyFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& k = task.As<KeyTask>();
    auto& t = w.tutorial;
    auto die = [&] { --t.keyTasks; w.ts.KillCurrent(); };
    if (w.runner->flags[0xF1] == 0 && t.keyTasks > 0 && false) { die(); return; }
    k.stalled = false;
    if (k.mode != 3) ++k.frames;
    if (k.mode == 0 && t.type == 1) t.promptFrame = w.frame;
    if (k.mode == 0 && t.type == 1 && k.phase == 0) {  // lesson 2's timed prompt runs at the player's pace (F6 / F7)
        k.paceAcc += PaceOf(w);
        if (k.paceAcc >= 1.f - 1e-4f) { k.paceAcc -= 1.f; ++k.age; } else k.stalled = true;
    } else if (k.mode != 3) ++k.age;
    if (k.mode == 3) {  // 0x4A0610: the demonstration prompt (slow bar until flag 6, then faster with the hint, until flag 6 again)
        // Port: the demonstration ends on two pulses of flag 6 that the script raises after James's lines. Skipping the dialogue rushes past them, the demonstration
        // then waits for a pulse that never comes, and the practice that follows (flag 4, which needs every key task gone) waits for the demonstration: stuck.
        if (w.runner->flags[4] == 1) { die(); return; }
        if (k.phase == 0) {
            if (w.frame % 6 == 0) ++k.age;
            TimedPrompt(w, k, false, false);
            if (w.runner->flags[6] == 1) { k.age = 5; k.phase = 1; }
        } else {
            if (w.frame % 2 == 0) ++k.age;
            TimedPrompt(w, k, false, true);
            if (w.runner->flags[6] == 1) die();
        }
        return;
    }
    if (k.mode == 0 && t.type != 0) {
        if (k.phase == 0) {
            TimedPrompt(w, k, !k.stalled);
            if (k.age == 1 && !k.stalled && getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d prompt key %d\n", w.frame, k.key);
            std::string rest;
            bool done = false;
            if (k.age == 40 && !k.stalled && getenv("TOD_TUT_AUTO")) t.typed += char(k.key);  // test hook: types the prompt
            for (char ch : t.typed) {
                const unsigned char u = (unsigned char)ch;
                const bool same = u == k.key || (k.key >= 'A' && k.key <= 'Z' && u == k.key + 32);
                if (!done && same) { w.TypingSound(0x116a9); w.TypingSound(0x3416a9); done = true; }
                else if (!done) w.TypingSound(0x5517a9);
                else rest += ch;
            }
            t.typed = rest;
            if (done) { if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d prompt done %d\n", w.frame, k.key); FileAnswer(w, k.age, k.key); k.phase = 1; k.age = 0; }
        } else if (k.age > 11) die();
    } else if (k.mode == 0) {
        if (k.phase == 0) {
            const float a = std::min(k.age, 10) * .1f;
            if (k.age == 1 && getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d prompt key %d\n", w.frame, k.key);
            BigKey(w, k.key, 303, 209, 300, a);
            Spr(w, 0xD0B, 303, 216, 300, 0xA, a);
            const bool blink = (w.frame & 0x10) == 0;
            Spr(w, blink ? 0xCFE : 0xCFF + FingerOf(w, k.key), 440, 216, 300, 0xA, a);
            ShiftHint(w, k.key, 4);
            LightKey(w, k.key, 2);
            if (k.age == 40 && getenv("TOD_TUT_AUTO")) t.typed += char(k.key);  // test hook: types the prompt
            std::string rest;
            bool done = false;
            for (char ch : t.typed) {
                const unsigned char u = (unsigned char)ch;
                const bool same = u == k.key || (k.key >= 'A' && k.key <= 'Z' && u == k.key + 32);
                if (!done && same) { w.TypingSound(0x116a9); w.TypingSound(0x3416a9); done = true; }
                else if (!done) w.TypingSound(0x5517a9);
                else rest += ch;
            }
            t.typed = rest;
            if (done) { if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d prompt done %d\n", w.frame, k.key); k.phase = 1; k.age = 0; }
        } else if (k.age > 11) die();
    } else {  // 1 / 4: glowing until flag 6 (0xA37A46)
        if (k.phase == 0) {
            ShiftHint(w, k.key, k.mode == 4 ? 4 : 2);
            LightKey(w, k.key, k.mode == 4 && false ? 1 : 2);
            if (k.mode == 4) Spr(w, (w.frame & 0x10) == 0 ? 0xCFE : 0xCFF + FingerOf(w, k.key), 376, 216, 300, 0xA, std::min(k.age, 10) * .1f);  // FUN_004A04F0: blinks like the prompt's picture
            if (w.runner->flags[6] == 1) k.phase = 1;
        } else die();
    }
}
void TimedPrompt(World::Impl& w, KeyTask& k, bool tick, bool hint) {
    const float a = std::min(k.mode == 3 ? k.age : k.frames, 10) * .1f;
    BigKey(w, k.key, 376, 152, 300, a);
    Spr(w, 0xD0B, 376, 159, 300, 0xA, a);
    Spr(w, 0xDA6, 376, 231, 300, 0xA, 1);
    const int stage = k.age / 90;
    if (stage < 4) {
        if (tick && k.age % (90 / (stage * 2 + 3)) == 0) w.TypingSound(0x5a17a9);
        if (kBarNext[stage]) Spr(w, kBarNext[stage], 260, 231, 299.98f, 9, 1, 14.5f, 1);
        Spr(w, kBarColour[stage], 260, 231, 299.95f, 9, 1, float(90 - k.age % 90) * .16111111f, 1);
    }
    // FUN_0049F970: nothing for 90 frames, then the hand, the group, the group's keys going out one by one, and the key itself
    if (!hint) return;
    ShiftHint(w, k.key, 4);
    const int g = GroupOf(k.key);
    if (k.age >= 0x5a) {
        if (k.age < 0xb4) { LightGroup(w, g < 2 ? 0 : 2); LightGroup(w, g < 2 ? 1 : 3); }
        else if (k.age < 0x10e) LightGroup(w, g);
        else if (k.age < 0x168) {
            if (k.age == 0x10e) { memset(k.off, 0, sizeof(k.off)); k.blinkEvery = std::max(1, 90 / GroupSize(w, g)); }
            if (!k.stalled && (0x168 - k.age) % k.blinkEvery == 0) {
                for (int tries = 0; tries < 0xff; ++tries) {
                    const int pick = w.Rand(0x0049FAF0) % GroupSize(w, g);
                    if (!k.off[pick]) { k.off[pick] = 1; break; }
                }
            }
            LightGroup(w, g, k.off);
            LightKey(w, k.key, 2);
        } else LightKey(w, k.key, 2);
    }
}
void SpawnKey(World::Impl& w, int mode, unsigned char key) {
    auto* t = w.NewTask<KeyTask>(KeyFrame, 0x0049FBB0);
    t->mode = mode; t->key = key;
    ++w.tutorial.keyTasks;
}

// Flag 7 handler 0x499980 for the lesson sets of scene 1 (type 0): the variant's key list, '\xff' ends a chunk.
// On an ISO keyboard the left pinky's chunk (1 Q A Z) has a fifth key, the one left of Z (the lessons of the original know no such key).
const unsigned char* IsoPractice1() {
    static const std::vector<unsigned char> list = [] {
        std::vector<unsigned char> v;
        for (unsigned char k : kPractice1) { v.push_back(k); if (k == 'Z') v.push_back(kIsoKeyChar); }
        return v;
    }();
    return list.data();
}
void PracticeFlag(World::Impl& w, int variant) {
    auto& r = *w.runner;
    const unsigned char* list = nullptr;
    switch (variant) {
    case 2: list = kPractice0; break;
    case 3: list = KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout)) ? IsoPractice1() : kPractice1; break;
    case 4: list = kPractice2; break;
    case 5: list = kPractice3; break;
    default: r.flags[7] = 0; return;
    }
    if (r.flags[2] == 1) {  // demo: the whole chunk glows
        for (;;) {
            const unsigned char k = list[w.tutorial.practiceIndex++];
            if (k == 0xFF) break;
            if (variant == 5 && k < 8) {  // 0x499980: the Shift / Enter wait pages (FUN_0049fbb0 mode 5)
                auto* m = w.NewTask<ModWaitTask>(ModWaitFrame, 0x004A0280);
                m->value = k;
                if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d mod wait %d spawned\n", w.frame, k);
                ++w.tutorial.modWaits;
                continue;
            }
            SpawnKey(w, variant == 2 ? 1 : 4, k);
        }
        r.flags[7] = 0; r.flags[2] = 0;
        w.tutorial.dropTypedAtPrompt = true;
        return;
    }
    if (w.tutorial.keyTasks == 0) {
        const unsigned char k = list[w.tutorial.practiceIndex++];
        if (k == 0xFF) { r.flags[7] = 0; r.flags[6] = 1; return; }
        // The typed-text buffer keeps what was typed during the demonstration (the whole chunk glows while the voice speaks): a key pressed
        // early, e.g. the chunk's first key, would answer the first prompt at once. The original polls the keys, so it never remembers them.
        if (w.tutorial.dropTypedAtPrompt) { w.tutorial.typed.clear(); w.tutorial.dropTypedAtPrompt = false; }
        SpawnKey(w, 0, k);
    }
}

// ---- timed drills (lesson sets 1, 3, 4: type != 0) -------------------------------------------------------------------------------
// 0x49A1D0: "n/ m" at the top right of the screen (digits 0xDCF + d, '/' 0xDDA).
void Counter(World::Impl& w, int n, int m) {
    auto number = [&](int v, float x) {
        if (v < 0 || v >= 1000) return;
        if (v > 99) Spr(w, v / 100 % 10 + 0xDCF, x, 97, 10, 0xA, 1);
        if (v > 9) Spr(w, v / 10 % 10 + 0xDCF, x + 12, 97, 10, 0xA, 1);
        Spr(w, v % 10 + 0xDCF, x + 24, 97, 10, 0xA, 1);
    };
    number(n, 480);
    Spr(w, 0xDDA, 516, 97, 10, 0xA, 1);
    number(m, 528);
}
// Flag 5 handler 0x4995D0: the statistics start again.
void ResetDrill(World::Impl& w) {
    auto& t = w.tutorial;
    memset(t.buckets, 0, sizeof(t.buckets)); memset(t.used, 0, sizeof(t.used)); memset(t.reaction, 0, sizeof(t.reaction));
    t.count = 0; t.practiceIndex = 0;
}
// FUN_00499980 flag 2: the warehouse, model 0x1D6F (tod_les_stage2), is drawn translated by (0, 0, 40) every frame.
void DrawWarehouse(World::Impl& w) {
    const int model = 0x1D6F;
    if (model <= 0) return;
    if (size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
    Mat4 m = Mat4::Identity();
    mx::Translate(m, 0.f, 0.f, 40.f);
    if (auto* d = w.Draw(model, m, 7, -1.f, false, -1, false)) d->noMeshCull = true;
}
// 0x49C240: three black quads (model 0x96F) around the lid screen hide what the 3D scene shows outside it (table 0x58BEA4: x y z rotX rotY rotZ scale).
void ScreenMasks(World::Impl& w) {
    struct Mask { float pos[3]; int rot[3]; float scale; };
    static constexpr Mask kMasks[3] = {{{0, 5.75f, -35.416f}, {0x8000, 0, 0}, 26.199f},
                                       {{-4.37f, 2.75f, -35.416f}, {0x8000, 0xC000, 0}, 46.199f},
                                       {{4.37f, 2.75f, -35.416f}, {0x7C00, 0x3E00, 0}, 46.199f}};
    const int model = 0x96F;
    if (model <= 0) return;
    if (size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
    for (const Mask& k : kMasks) {
        Mat4 m = Mat4::Identity();
        mx::Translate(m, k.pos[0], k.pos[1] + 0.12f, k.pos[2]);  // +0.12: the held camera is calibrated 0.16 above the original's (0, 3)
        {   // the table's angles: first about X, second about Z (a quarter turn turns the horizontal quad into a wall), third about Y
            const char* e = getenv("TOD_TUT_MASKPOS");
            std::string spec = e ? e : "--";
            mx::RotX(m, spec[0] == '+' ? k.rot[0] : -k.rot[0]);
            mx::RotZ(m, spec[1] == '+' ? k.rot[1] : -k.rot[1]);
            mx::RotY(m, -k.rot[2]);
        }
        mx::Scale(m, k.scale, k.scale, k.scale);
        if (auto* d = w.Draw(model, m, 8, -1.f, false, -1, false)) d->noMeshCull = true;
    }
}

// ---- the Final Test (flag 2 of the flag-7 handler, FUN_00499980): zombies with a letter tile each walk the warehouse floor seen through the lid;
// typing the letter kills the zombie and files the answer by its age (FileAnswer), RANK A..E pops up.
void PrepareModelActor(World::Impl& w, EnemyTask* h, int kind, const float pos[3], const int rot[3]);
int g_tutFailures = 0;  // test hook counter (TOD_TUT_AUTODELAY)
struct ZombieTask;
struct RankTask : WTask { std::array<float, 3> view{}; int grade = 0, age = 0; EnemyTask* who = nullptr; };
void RankFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& r = task.As<RankTask>();
    if (r.who) {  // the popup rides the dying body down to the floor (original), it does not hang at the head
        float world[3] = {r.who->body[0], r.who->pos[1] + 1.0f, r.who->body[2]}, v[3];
        mx::Transform(w.cam.view, world, v);
        if (v[2] < -1.0f) r.view = {v[0], v[1], v[2]};
    }
    TodTutorialRank(w, r.view, r.grade, r.age);
    if (++r.age > 90) w.ts.KillCurrent();
}
void ForgetFinger(World::Impl& w, int finger);
struct ZombieTask : EnemyTask {
    unsigned char key = 0;
    int age = 0, phase = 0, timer = 0;  // phase 0 alive, 1 death motion, 2 sinking
    float base[2] = {};
    float fall = 0;      // downward speed while the zombie drops in
    bool landed = false;
    std::array<float, 3> anchor{};
    int finger = 0;
    float paceAcc = 0;   // lesson 2's pace (F6 / F7): `age` (which decides the rank) advances when this reaches 1
    World::Impl::TypingHudPresentation::PosterState tile;  // the letter tile's own position (it follows the head at a pace, see TodTutorialTiles)
    uint32_t tileOverlay = 0;  // the key's label when the poster font has no glyph for it (drawn over an empty frame)
    bool tileOn = false;  // this frame the head point is in front of the camera: `anchor` is valid
};
void ZombieFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& z = task.As<ZombieTask>();
    auto& t = w.tutorial;
    const bool open = t.keyboardState < 0 || t.keyboardState == 4;
    if (!open || w.runner->flags[2] == 0) {  // the lid closes / the test is over
        t.zombieList.erase(std::remove(t.zombieList.begin(), t.zombieList.end(), &z), t.zombieList.end());
        if (z.phase == 0) ForgetFinger(w, z.finger);  // a corpse's lane was freed when it died
        w.ts.KillCurrent(); return;
    }
    bool stalled = false;  // this frame did not advance `age`
    if (z.phase == 0) {
        z.paceAcc += PaceOf(w);  // the same pace as the timed prompts: a slower pace gives more time for each rank
        if (z.paceAcc >= 1.f - 1e-4f) { z.paceAcc -= 1.f; ++z.age; } else stalled = true;
    }
    {   // test hook: TOD_TUT_AUTODELAY=N answers N frames late until the first FAILED, so a failed Final Test and its retry can be reproduced
        const char* late = getenv("TOD_TUT_AUTODELAY");
        const int base = (late && g_tutFailures == 0) ? atoi(late) : 40;
        if (z.phase == 0 && !stalled && z.age == base + 25 * (z.finger & 3) && getenv("TOD_TUT_AUTO")) t.typed += char(z.key);
    }
    if (!z.landed) {  // the zombies fall in from above; one shot down mid-air keeps falling, so every corpse lies on the same floor line
        z.fall += 0.05f;  // the original zombie is in view ~0.45 s before it lands crouched
        z.pos[1] -= z.fall;
        if (z.pos[1] <= 2.f) {
            z.pos[1] = 2.f; z.landed = true;
            if (z.phase == 0) { w.AnimBlendTo(z, 0x41C, 0, 5); w.TypingSound(0x17A9); }
        }
    }
    if (z.phase == 0) {
    } else if (z.phase == 1) { if (--z.timer <= 0) { z.phase = 2; z.timer = 1; } }  // the corpse sinks as soon as the death motion ends (original: gone ~3 s after the shot)
    else if (z.phase == 2) { if (--z.timer <= 0) { z.phase = 3; z.timer = 0x78; } }
    else {
        z.pos[1] -= 0.04f;  // 0x4AD370: sinks 0.04 per frame for 0x78 frames
        if (--z.timer <= 0) { t.zombieList.erase(std::remove(t.zombieList.begin(), t.zombieList.end(), &z), t.zombieList.end()); w.ts.KillCurrent(); return; }
    }
    z.pos[0] = z.base[0]; z.pos[2] = z.base[1];
    SceneLight(w);
    w.AnimDraw(z);
    w.EnemyShadow(z);
    // the death motion plays once and stays on its last frame
    if (z.phase == 0 || z.anim.counter[0] < w.MotionTicks(z.anim.motion[0]) - 1) ++z.anim.counter[0];
    z.tileOn = false;
    if (z.phase == 0) {  // the letter tile: the zombie's head point projected into view space (as the how-to-play zombies); DrawZombieTiles draws it
        float world[3] = {z.body[0], z.pos[1] + 2.0f, z.body[2]}, view[3];
        mx::Transform(w.cam.view, world, view);
        if (view[2] < -1.0f) { z.anchor = {view[0], view[1], view[2]}; z.tileOn = true; }
    }
}
// The letter tiles of all living zombies, together: they ease toward their zombie's head and push each other apart like the arcade's word
// posters (the original keeps moving tiles of zombies that stand close until each one is legible; they come to rest at different heights).
void DrawZombieTiles(World::Impl& w) {
    auto& t = w.tutorial;
    std::vector<TodTutorialTile> tiles;
    std::vector<ZombieTask*> owners;
    for (EnemyTask* e : t.zombieList) {
        auto* z = static_cast<ZombieTask*>(e);
        if (z->phase != 0 || !z->tileOn) continue;
        TodTutorialTile tile;
        tile.state = &z->tile;
        tile.target = z->anchor;
        // the poster font has glyphs for ASCII only (and not for + ; < = > ^ ` { | } ~; its model for _ is drawn as a slash): show the label of the key's position, and
        // draw what the font lacks (ä ö ü ß § ...) over an empty frame
        const auto layout = KeyLayout(t.layout);
        tile.text = std::string(1, char(z->key));
        uint32_t overlay = 0;
        if (z->key > 0x20 && z->key <= kIsoKeyChar) {
            uint32_t label = KeyLabelFor(layout, z->key);
            if (label >= 'A' && label <= 'Z' && z->key >= 'a' && z->key <= 'z') label += 'a' - 'A';
            if (label < 0x7F && !std::strchr("+;<=>^_`{|}~", int(label))) tile.text = std::string(1, char(label));
            else {
                tile.text = "+";  // no glyph model, same width as a letter: an empty frame
                overlay = label;
            }
        }
        tiles.push_back(std::move(tile));
        owners.push_back(z);
        owners.back()->tileOverlay = overlay;
    }
    if (tiles.empty()) return;
    TodPosterPlainAscii(true);  // the tile is the key's own character, not a cell of the active language (German drew "/" as ö, "$" as Ä)
    TodTutorialTiles(w, tiles);
    TodPosterPlainAscii(false);
    for (size_t i = 0; i < tiles.size(); ++i) {
        if (!owners[i]->tileOverlay) continue;
        const auto at = TodTutorialPosterScreen(w, tiles[i].out, 3);  // the frame of one letter is three cells wide
        w.hud.keyLabels.push_back({at[0], at[1], 24.f, owners[i]->tileOverlay, 0xFFFFFFFFu, 0, 0, 0});
    }
}
// 0x49A2F0 / 0x49A330: the fingers of the last five spawned zombies (no two lanes alike).
bool RememberFinger(World::Impl& w, int finger) {
    auto& t = w.tutorial;
    for (int i = 0; i < 5; ++i) if (t.recent[i] == finger) return false;
    t.recent[t.recentNext] = finger;
    if (++t.recentNext > 5) t.recentNext = 0;
    return true;
}
void ForgetFinger(World::Impl& w, int finger) {
    for (int i = 0; i < 5; ++i) if (w.tutorial.recent[i] == finger) { w.tutorial.recent[i] = -1; return; }
}
void FinalTest(World::Impl& w, int a0, const char* pool, int n) {
    auto& r = *w.runner;
    auto& t = w.tutorial;
    static constexpr int kRounds[4] = {30, 30, 30, 50};  // 0x58C222
    const int rounds = kRounds[a0 - 2];
    int alive = 0;
    for (EnemyTask* e : t.zombieList) alive += static_cast<ZombieTask*>(e)->phase == 0;
    DrawWarehouse(w);
    if (t.type == 1) t.promptFrame = w.frame;  // port: F6 / F7 work during the test too
    const int tasks = 1 + alive;  // DAT_00a378c6: the controller and the living zombies (corpses are no longer tasks of the count)
    // the 10-frame pause after every change of the task count (DAT_0083631A / DAT_00836318)
    if (t.lastTasks == tasks) { if (t.spawnDelay > 0) --t.spawnDelay; } else { t.lastTasks = tasks; t.spawnDelay = 10; }
    // typing: the first live zombie with that letter dies (FUN_004a00c0's sounds), the answer is filed by its age
    for (char ch : t.typed) {
        const unsigned char u = (unsigned char)ch;
        ZombieTask* hit = nullptr;
        for (EnemyTask* e : t.zombieList) {
            auto* z = static_cast<ZombieTask*>(e);
            if (z->phase == 0 && (z->key == u || (z->key >= 'A' && z->key <= 'Z' && u == z->key + 32))) { hit = z; break; }
        }
        if (getenv("TOD_TUT_TRACE")) {
            std::string keys;
            for (EnemyTask* e : t.zombieList) { auto* z = static_cast<ZombieTask*>(e); keys += " " + std::to_string(z->key) + (z->phase ? "d" : ""); }
            fprintf(stderr, "frame %d final test typed %d -> %s; zombies:%s\n", w.frame, int(u), hit ? "hit" : "MISS", keys.c_str());
        }
        if (!hit) { w.TypingSound(0x5517a9); continue; }
        w.TypingSound(0x116a9); w.TypingSound(0x3416a9); w.TypingSound(0x17A9);
        FileAnswer(w, hit->age, hit->key);
        ForgetFinger(w, hit->finger);  // FUN_0049A330 at the kill: the lane is free again at once
        const int bucket = hit->age < 0x5a ? 0 : hit->age < 0xb4 ? 1 : hit->age < 0x10e ? 2 : hit->age < 0x168 ? 3 : 4;
        auto* rank = w.NewTask<RankTask>(RankFrame, 0x004AC960);
        rank->view = hit->anchor; rank->grade = bucket; rank->who = hit;
        const int death = 0x415;
        w.AnimBlendTo(*hit, death, 0, 5);
        hit->phase = 1; hit->timer = w.MotionTicks(death); if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "death ticks %d\n", hit->timer);
        if (hit->landed) w.SpawnBloodPool(*hit);
        else { const float floor[3] = {hit->body[0], 2.f, hit->body[2]}; w.SpawnBloodPoolAt(floor, hit->rot[1], 1.0f); }  // shot while falling: the pool lies on the floor
    }
    t.typed.clear();
    DrawZombieTiles(w);
    if (r.flags[3] == 1) {  // all spawned: wait for the last zombie, then 180 frames
        if (tasks == 1 && t.endTimer > 0x78) {  // the black curtain (model 0x96F) sinks down the screen over the last 60 frames
            const int model = 0x96F;
            if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
            Mat4 m = Mat4::Identity();
            mx::Translate(m, 0.f, 5.74f - float(t.endTimer - 0x78) * (1.f / 60.f) * 1.901f + 0.12f, -34.9f);
            mx::RotX(m, -0x8000); mx::RotY(m, 0); mx::RotZ(m, 0);
            mx::Scale(m, 26.9f, 26.9f, 26.9f);
            if (model > 0) if (auto* d = w.Draw(model, m, 8, -1.f, false, -1, false)) d->noMeshCull = true;
        }
        if (tasks == 1 && t.endTimer + 1 > 0xb3) fprintf(stderr, "frame %d tutorial: Final Test ends\n", w.frame);
        if (tasks == 1 && ++t.endTimer > 0xb3) { r.flags[3] = 0; r.flags[2] = 0; r.flags[6] = 1; r.flags[7] = 0; }
        return;
    }
    const bool lidOpen = t.keyboardState < 0 || t.keyboardState == 4;  // zombies vanish while the lid is not open (ZombieFrame), so do not spawn (and use up the rounds) before
    if (tasks < 4 && t.spawnDelay == 0 && lidOpen) {
        if (t.used[0] == 0) fprintf(stderr, "frame %d tutorial: Final Test starts (variant %d, %d rounds)\n", w.frame, int(r.variant), rounds);
        if (t.used[0]++ >= rounds) { t.endTimer = 0; r.flags[3] = 1; return; }
        int key, finger;
        do {
            const char* forced = getenv("TOD_TUT_ZKEYS");  // test hook: draw the keys from this string (needs at least five fingers)
            key = (unsigned char)(forced ? forced[w.Rand(0x00499DA4) % strlen(forced)] : pool[w.Rand(0x00499DA4) % n]);
            finger = FingerOf(w, static_cast<unsigned char>(key));
        } while (!RememberFinger(w, finger));
        auto* z = w.NewTask<ZombieTask>(ZombieFrame, 0x004200D0);
        const char* env_tod_tut_zdepth = getenv("TOD_TUT_ZDEPTH");
        const float zs = env_tod_tut_zdepth ? float(atof(env_tod_tut_zdepth)) : 64.f;  // 0x836260: the original spawns at z 64 (x = 25 - lane * 6.5, y 26)
        const char* env_tod_tut_xscale = getenv("TOD_TUT_XSCALE");
        const float xs = env_tod_tut_xscale ? float(atof(env_tod_tut_xscale)) : 1.f;
        const float pos[3] = {(25.f - float(finger) * 6.5f) * xs, 32.f, zs};
        const int rot[3] = {0, 0, 0};  // facing the camera
        // the zombie's kind by the key's class (0x58C914[key] -> 0x58C22C): digits 14, upper-row letters 7, home-row ones 16, bottom-row ones 11
        static constexpr unsigned char kClass[26] = {2,3,3,2,1,2,2,2,1,2,2,2,3,3,1,1,1,1,2,1,1,3,1,3,1,3};  // A..Z
        static constexpr int kKind[4] = {14, 7, 16, 11};
        int cls = (key >= 'A' && key <= 'Z') ? kClass[key - 'A'] : (key >= 'a' && key <= 'z') ? kClass[key - 'a'] : 0;
        int kind = kKind[cls];
        if (w.EnemySkeleton(kind).nodes.empty()) kind = 7;
        PrepareModelActor(w, z, kind, pos, rot);
        z->key = (unsigned char)key; z->finger = finger;
        z->base[0] = pos[0]; z->base[1] = pos[2];
        w.AnimSetMotion(*z, 0x437);
        t.zombieList.push_back(z);
        if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d zombie %c finger %d section %d sections %zu objects %zu model %d\n", w.frame, key, finger, w.section, w.sections.sections.size(), w.sections.objects.size(), w.sections.objects.empty() ? -1 : w.sections.objects[0].first);
    }
}

// Flag 7 handler 0x499980, scene 3 (lesson 2): the entry's pool (variant 2..5), asked twice in random order, one prompt at a time. Script flags:
// 3 = the short "Basic" pool, 4 = glow the whole pool (demo), 8 = the demonstration prompt F; after a FAILED result the five worst keys follow.
void DrillFlag(World::Impl& w, int variant) {
    auto& r = *w.runner;
    auto& t = w.tutorial;
    static constexpr const char* kPools[4] = {"FJAIUEOKSTNHMYRWD", "WERTASDFGCVYUIOHJKNM1234567890QZXPL", "-=[];',./!@#$%^&*()_+{}:\"?",
                                              "FJAIUEOKSTNHMYRWDWERTASDFGCVYUIOHJKNM1234567890QZXCVPL[]!%{}?"};
    static constexpr int kFull[4] = {17, 35, 26, 61};    // 0x58C202
    static constexpr int kBasic[4] = {7, 20, 9, 0};      // 0x58C20A
    const int a0 = variant;
    if (a0 < 2 || a0 > 5) { r.flags[7] = 0; return; }
    // the lessons that cover the left hand's lower rows (3, and the mixed one) also ask for the ISO key, the left pinky's extra key
    const bool iso = (a0 == 3 || a0 == 5) && KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout));
    static const std::string kIsoPools[2] = {std::string(kPools[1]) + char(kIsoKeyChar), std::string(kPools[3]) + char(kIsoKeyChar)};
    const char* pool = iso ? kIsoPools[a0 == 3 ? 0 : 1].c_str() : kPools[a0 - 2];
    const int full = kFull[a0 - 2] + iso, basic = kBasic[a0 - 2];
    if (r.flags[2] == 1) { FinalTest(w, a0, pool, a0 == 4 ? 18 : full); return; }  // the Final Test
    const bool f3 = r.flags[3] == 1, f4 = r.flags[4] == 1, f8 = r.flags[8] == 1;
    const bool worst = t.worstKey[0] != 0;  // DAT_008362EC: the slowest key of the last result
    if (a0 - 2 != 3 && !f8 && !f4) {
        int m = worst ? 10 : f3 ? basic : full;  // (the original's counter of lesson 2's advanced normal keys says 0x1b * 2 = 54 although all 35 keys are asked twice: shown as the real 70)
        Counter(w, t.count, worst ? 0x14 : m * 2);
    }
    if (t.keyTasks != 0) return;  // DAT_00a378c6 != 1
    if (a0 == 5) { auto* m = w.NewTask<ModWaitTask>(ModWaitFrame, 0x004A0280); m->value = 2; ++t.modWaits; r.flags[7] = 0; return; }
    if (f8) { SpawnKey(w, 3, 'F'); r.flags[7] = 0; r.flags[8] = 0; return; }
    if (f4) {
        t.used[0xff] = f3 ? 0 : 1;
        for (int i = 0; i < (f3 ? basic : full); ++i) SpawnKey(w, 1, (unsigned char)pool[i]);
        r.flags[3] = r.flags[4] = 0; r.flags[6] = 1; r.flags[7] = 0;
        return;
    }
    int key = -1;
    if (worst) {
        int idx = 0;
        while (t.used[idx] > 3) { if (++idx > 4) { r.flags[3] = 0; r.flags[6] = 1; r.flags[7] = 0; return; } }
        do idx = w.Rand(0x00499DA4) % 5; while (t.used[idx] > 3);
        ++t.used[idx];
        key = t.worstKey[idx];
    } else {
        int n = full;
        if (f3) { t.used[0xff] = 0; n = basic; } else t.used[0xff] = 1;
        bool left = false;
        for (int i = 0; i < n; ++i) if (t.used[i] < 2) { left = true; break; }
        if (left) {
            int idx;
            do idx = w.Rand(0x00499DA4) % n; while (t.used[idx] > 1);
            ++t.used[idx];
            key = (unsigned char)pool[idx];
        }
    }
    if (key == -1) { r.flags[3] = 0; r.flags[7] = 0; r.flags[6] = 1; return; }
    SpawnKey(w, 0, (unsigned char)key);
}

// Flag 9 handler 0x49AE50 (types 1, 3, 4): RESULT / TYPING SPEED ANALYSIS / YOUR WORST 5 KEYS / FAILED or PASS.
constexpr int kGradeSprite[13] = {0xC9A, 0xC98, 0xC99, 0xC9D, 0xC9B, 0xC9C, 0xCA0, 0xC9E, 0xC9F, 0xCA3, 0xCA1, 0xCA2, 0xCA4};
void ResultFrame(World::Impl& w, int type) {
    auto& r = *w.runner;
    auto& t = w.tutorial;
    if (type != 1 && type != 3 && type != 4) return;
    ++t.resultAge;
    const uint32_t b = w.pressed;
    bool enter = (((b & 0xFFF) | ((b >> 16) & 0xFFF)) & 0xC) != 0;  // Enter (either key bit, as the pause actor)
    if (getenv("TOD_TUT_AUTO") && t.resultAge == 40) enter = true;
    if (enter) { w.TypingSound(0x80000002u); t.voiceUntil = w.frame; }  // the skip cuts the voice line of the screen that is left
    const float fade = std::min(t.resultAge, 10) * .1f;
    // FUN_0049B2D0: the line under the heading and the heading RESULT (0xCA6); with animate the line comes down from y 80 to 112
    auto header = [&](bool animate) {
        float y = 112;
        bool done = true;
        if (animate) {
            y = float(t.resultAge + 0x50);
            done = false;
            if (y >= 112.f) { y = 112; done = t.resultAge > 5; }
        }
        Box(w, 225, y, 528, 0);
        Spr(w, 0xCA6, 374, 96, 10, 0xA, animate ? fade : 1.f);
        return done;
    };
    auto next = [&] { t.resultAge = 0; ++t.resultState; };
    static int lastState = -1; if (getenv("TOD_TUT_TRACE") && lastState != t.resultState) { lastState = t.resultState; fprintf(stderr, "frame %d result state %d\n", w.frame, lastState); }
    switch (t.resultState) {
    case 0: {  // 0x499730: the five slowest keys
        bool taken[256] = {};
        for (int i = 0; i < 5; ++i) {
            int best = 0, key = 0;
            for (int k = 0; k < 0xFE; ++k) if (!taken[k] && best < t.reaction[k]) { best = t.reaction[k]; key = k; }
            taken[key] = true;
            t.worstValue[i] = best; t.worstKey[i] = uint8_t(key);
        }
        w.TypingSound(0x80000000u);
        r.flags[0x10] = 0;  // DAT_00a37a50: the lesson screen is back
        t.resultAge = 0;
        t.resultState = 1;
        [[fallthrough]];
    }
    case 1:
        if (enter) { header(false); t.resultAge = 0; w.TypingSound(0x2000004c); t.resultState = 2; break; }  // Enter also ends the slide-in
        if (header(true)) { t.resultAge = 0; w.TypingSound(0x2000004c); t.resultState = 2; }
        break;
    case 2: {  // 0x499790: the speed analysis, one coloured stripe per reaction class, cumulative from the right edge
        header(false);
        Spr(w, 0xCA7, 376, 152, 10, 0xA, fade);
        Spr(w, 0xDA6, 376, 208, 300, 0xA, fade);  // behind the stripes (z 250..265)
        int sum = 0;
        for (int i = 0; i < 4; ++i) {
            sum += t.buckets[i];
            // 0x499790 anchors the stripes at the right edge (x 492, flag 0xB) and widens them to the left; the same with a left anchor
            const float f = t.count ? float(sum) / float(t.count) : 0.f;
            if (f > 0) Spr(w, kBarColour[i], 492 - 232.f * f, 208, 250.f + 5 * i, 9, 1, f * 14.5f, 1);
        }
        if (enter || t.resultAge > 300) { next(); w.TypingSound(0x2000004d); }
        break;
    }
    case 3: {  // 0x499850: the five slowest keys with their grade
        header(false);
        Spr(w, 0xC81, 374, 136, 10, 0xA, fade);
        Spr(w, 0xC82, 374, 200, 10, 0xA, fade);
        float x = 247;
        for (int i = 0; i < 5 && t.worstKey[i] != 0; ++i, x += 64) {
            const int grade = std::min(t.worstValue[i] / 30, 12);
            BigKey(w, t.worstKey[i], x, 208, 10, fade);
            Spr(w, kGradeSprite[grade], x, 247, 10, 0xA, fade);
        }
        if (enter || t.resultAge >= 0x12d) {
            if (type == 4) { t.resultState = 7; break; }
            t.resultAge = 0;
            if (t.buckets[3] || t.buckets[4]) {  // too slow: FAILED
                t.resultState = 4;
                if (w.Rand(0x0049AF6B) % 4 == 0) w.TypingSound(0x20000054 + w.Rand(0x0049AF6B) % 2);
                else w.TypingSound(0x200000ef + w.Rand(0x0049AF6B) % 6);
            } else {  // PASS
                w.TypingSound(0x10000025);
                t.resultState = 6;
                if (w.Rand(0x0049AF6B) % 4 == 0) w.TypingSound(0x20000051 + w.Rand(0x0049AF6B) % 3);
                else if (t.buckets[2] == 0 && t.buckets[1] == 0) w.TypingSound(0x200000e3 + w.Rand(0x0049AF6B) % 6);
                else w.TypingSound(0x200000e9 + w.Rand(0x0049AF6B) % 6);
            }
        }
        break;
    }
    case 4: case 6:
        header(false);
        Spr(w, t.resultState == 4 ? 0xCED : 0xDA5, 374, 169, 10, 0xA, fade);
        Spr(w, t.resultState == 4 ? 0xCAB : 0xCAC, 376, 216, 10, 0xA, fade);
        if (enter || t.resultAge > 300) next();
        break;
    case 5: {  // FAILED: the script goes back to its checkpoint (op 0x71) and the drill starts again
        ++g_tutFailures;
        fprintf(stderr, "frame %d tutorial: FAILED, back to the checkpoint (variant %d, flags 2=%d 3=%d 7=%d 0x10=%d, zombies %zu)\n", w.frame, int(r.variant), int(r.flags[2]), int(r.flags[3]), int(r.flags[7]), int(r.flags[0x10]), t.zombieList.size());
        static bool first = true;
        w.TypingSound(first ? 0x2000004e : 0x2000004f + w.Rand(0x0049B17B) % 2);
        first = false;
        t.resultState = 0; t.resultAge = 0;
        r.flags[9] = 0; r.flags[6] = 1;
        if (r.typingCheckpoint.script) {
            r.script = r.typingCheckpoint.script;
            r.mode = r.typingCheckpoint.mode; r.scene = r.typingCheckpoint.scene; r.variant = r.typingCheckpoint.variant;
            r.camera.routeBranch = r.typingCheckpoint.routeBranch;
        } else r.script += 4;
        r.yield = false; r.waitCounter = -1;
        break;
    }
    case 7:  // PASS: the script goes on
        t.resultState = 0; t.resultAge = 0;
        r.flags[9] = 0; r.flags[6] = 1;
        memset(t.worstValue, 0, sizeof(t.worstValue)); memset(t.worstKey, 0, sizeof(t.worstKey));
        break;
        default: break;
    }
}

// The playing time of a bank sound ("sound/voice/org/tod_h_001.wav") read off the game folder's file. The bank (format 6) embeds no WAV payloads and the
// original install has upper-case names (TOD_H_001.WAV), so every path component is matched without regard to case (as the audio output does).
static int GameWavFrames(const std::string& gameDir, const std::string& rel) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path at = gameDir;
    size_t from = 0;
    while (from <= rel.size()) {
        size_t to = rel.find_first_of("/\\", from);
        if (to == std::string::npos) to = rel.size();
        const std::string part = rel.substr(from, to - from);
        from = to + 1;
        if (part.empty()) continue;
        if (fs::exists(at / part, ec)) { at /= part; continue; }
        bool found = false;
        for (const auto& entry : fs::directory_iterator(at, ec)) {
            const std::string name = entry.path().filename().string();
            if (name.size() == part.size() && std::equal(name.begin(), name.end(), part.begin(), [](char a, char b) { return tolower((unsigned char)a) == tolower((unsigned char)b); })) { at = entry.path(); found = true; break; }
        }
        if (!found) return 0;
    }
    return TypingVoiceOverrideFrames(at.string());
}

// The length in frames of a voice line (op 0x74 waits while the voice stream plays, FUN_004b9380). The bank has no audio payloads (the audio output reads
// the game folder), so the length comes from the game folder's WAV (GameWavFrames); an active language's own recording replaces it.
int VoiceFrames(World::Impl& w, uint32_t id) {
    static std::map<uint32_t, int> cache;
    static std::string cacheLanguage;
    if (cacheLanguage != TypingLanguageCode()) { cache.clear(); cacheLanguage = std::string(TypingLanguageCode()); }
    const uint32_t plain = id & ~kTypingSoundFlag;
    auto it = cache.find(plain);
    if (it != cache.end()) return it->second;
    int frames = 0;
    const TypingReferenceSound* sound = w.typingReference.Sound(plain | kTypingSoundFlag);
    if (!sound) sound = w.typingReference.Sound(plain);
    if (sound) {
        frames = w.typingReference.SoundFrames(sound->path);
        // The format 6 bank embeds no WAV payloads, so the bank knows no length: read it off the game folder's file (else every English line counts 0 frames,
        // op 0x74 never waits and the pages run on while the voice is still speaking).
        if (frames == 0) frames = GameWavFrames(w.gameDir, sound->path);
        const std::string translated = TypingVoiceOverride(sound->path);   // the active language's recording (its length drives the lesson)
        if (!translated.empty()) if (const int own = TypingVoiceOverrideFrames(translated)) frames = own;
    }
    if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "voice %x (%s): %d frames\n", id, sound ? sound->path.c_str() : "no sound", frames);
    return cache[plain] = frames;
}

// Actor 0x63 (Todus 0x423E00): waits until Enter is pressed (0xA0EF98 is set by the controller's key check), then goes; lessons show no prompt.
struct PauseTask : WTask { int age = 0; };
void PauseActorFrame(Task& task) {  // 0x423E20: dies when the page is no longer skippable (2C 0); Enter starts the skip (0xA0FD94): every wait and page up to the next 2C 0 is passed at once
    auto& world = *CurrentWorld();
    const uint32_t b = world.pressed;
    const int pauseAge = ++task.As<PauseTask>().age;
    if (!world.runner->skippable) { --world.tutorial.pauseActors; world.ts.KillCurrent(); return; }
    if (pauseAge > 1 && ((((b & 0xFFF) | ((b >> 16) & 0xFFF)) & 0xC))) {
        world.runner->skipping = true;
        --world.tutorial.pauseActors;
        world.ts.KillCurrent();
    }
}

// 0x49C2D0 (kinds != 0): the instructor. First visit of set 0: a 760-frame lecture (centred and close, then he walks to the corner);
// afterwards idle motions in the corner. Original pose (14, -12, 0) is shifted by the camera calibration (+2.8 y, +3 z).

// ---- flag 8 (0x49ABA0): the helper actors of the 3D scenes on the lesson screen, seen through the open lid. Set 0: the thief
// (kind 7) runs in and kicks James (kind 0x39, the instructor's skeleton); set 2: a thief runs towards the camera. Spawned by
// 0x49ABF0 (anim init 0x4742D0: draw flags 3 = root motion moves the actor, rotation order 5), frame 0x49AC90; they leave with
// flag 9 (0xA37A49) or when the lid is no longer open.
struct HelperSpawn { int kind, motion; float pos[3]; int rot[3]; };
constexpr HelperSpawn kHelper58BE40 = {7, 0x401, {10.f, 2.f, 43.f}, {0, 0x4000, 0}};
constexpr HelperSpawn kHelper58BE60 = {0x39, 0x20C, {-24.f, 1.f, 43.f}, {0, 0xE000, 0}};
constexpr HelperSpawn kHelper58BE80 = {7, 0x401, {0.f, -9.f, 20.f}, {0, 0, 0}};
struct HelperTask : EnemyTask { int set = 0, todMotion = 0; };

void HelperSetMotion(World::Impl& w, HelperTask& h, int tod) {  // 0x4758C0
    h.todMotion = tod;
    w.AnimSetMotion(h, tod);
    h.anim.counter[0] = 0;
}
void HelperFrame(Task& task) {
    auto& w = *CurrentWorld();
    auto& h = task.As<HelperTask>();
    auto& r = *w.runner;
    if (r.flags[9] == 1 || (w.tutorial.keyboardState >= 0 && w.tutorial.keyboardState != 4)) {
        --w.tutorial.keyTasks;
        r.flags[9] = 0;
        w.ts.KillCurrent();
        return;
    }
    const int len = w.MotionTicks(h.anim.motion[0]);  // 0x502438[motion]
    const int counter = h.anim.counter[0];
    if (h.anim.kind == 7) {
        if (h.set == 0) {
            if (h.todMotion != 0x401) {
                h.pos[0] = -14.f;
                h.rot[1] = h.rot[1] < 0x8000 - 0x0600 ? h.rot[1] + 0x0600 : 0x8000;  // turns through his front to face the camera (rot Y 0x8000; 0 shows his back) in ~11 frames
                // Not the original: instead of kicking the agent the runner dances, through the motion list of the credits' released men
                // (0x597F5C, credits_roll.cpp); no kick sounds or voices (the 0x17A9 step sound stays).
                if (counter == len - 1) {
                    static constexpr int kDance[23] = {0x101, 0x102, 0x103, 0x104, 0x105, 0x107, 0x108, 0x109, 0x10A, 0x10B, 0x10C, 0x10D,
                                                       0x10E, 0x10F, 0x110, 0x111, 0x112, 0x113, 0x115, 0x116, 0x117, 0x118, 0x119};
                    int next = 0;
                    for (int i = 0; i < 23; ++i) if (kDance[i] == h.todMotion) next = (i + 1) % 23;
                    h.todMotion = kDance[next];
                    w.AnimBlendTo(h, kDance[next], 0, 5);
                }
            } else if (h.pos[0] < -14.f) { w.AnimBlendTo(h, 0x101, 0, 5); h.todMotion = 0x101; w.TypingSound(0x17A9); }
        } else if (h.set == 2) {
            if (h.todMotion != 0x401) {
                h.pos[2] = -21.f;
                if (counter == len - 16) {
                    w.TypingSound(0x316A9); w.TypingSound(0x1EA9);
                    r.flags[9] = 1; r.flags[7] = 0;  // 0x49AC90: DAT_00a37a49 = 1, DAT_00a37a47 = 0
                    w.TypingSound(0x200000B7);
                }
            } else if (h.pos[2] < -21.f) { HelperSetMotion(w, h, 0x3FC); w.TypingSound(0x17A9); }
        }
    }
    ++h.anim.counter[0];
    SceneLight(w);
    w.AnimDraw(h);
}
// Anim setup and model residency of an actor of the lesson screen (anim init 0x4742D0: draw flags 3, rotation order 5).
void PrepareModelActor(World::Impl& w, EnemyTask* h, int kind, const float pos[3], const int rot[3]) {
    h->anim.kind = kind;
    h->anim.drawFlags = 3;
    h->anim.rotOrder = 5;
    h->nodeCb = 0x00411050;
    h->framed = false;
    for (int k = 0; k < 3; ++k) { h->pos[k] = pos[k]; h->rot[k] = rot[k]; }
    const Skeleton& skeleton = w.EnemySkeleton(kind);
    auto resident = [&](int model) {
        if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
    };
    for (const auto& node : skeleton.nodes) {
        if (node.index < 0 || node.index >= int(h->anim.nodes.size())) continue;
        auto& slot = h->anim.nodes[size_t(node.index)];
        slot.model = int(node.modelId);
        slot.used = true;
        resident(slot.model);
    }
    const uint32_t attachment = w.exe.U32(tod::kEnemyAttachPtrs + uint32_t(kind) * 4);
    if (w.exe.InData(attachment)) {
        const uint32_t definitions = w.exe.U32(attachment + 4);
        for (uint32_t i = 0; i < w.exe.U32(attachment) && i < 32; ++i) {
            const uint32_t definition = w.exe.U32(definitions + 4 * i);
            if (definition && w.exe.InData(definition)) resident(int(w.exe.U32(definition)));
        }
    }
}
void SpawnHelper(World::Impl& w, const HelperSpawn& sp, int set) {  // 0x49ABF0
    auto* h = w.NewTask<HelperTask>(HelperFrame, 0x0049AC90);
    h->set = set;
    h->fn = 0x0049AC90;
    PrepareModelActor(w, h, sp.kind, sp.pos, sp.rot);
    HelperSetMotion(w, *h, sp.motion);
    ++w.tutorial.keyTasks;
    if (getenv("TOD_TUT_TRACE")) {
        fprintf(stderr, "frame %d helper kind %x motion %x -> native %x (%d ticks)\n", w.frame, sp.kind, sp.motion, h->anim.motion[0], w.MotionTicks(h->anim.motion[0]));
    }
}
void HelperFlag(World::Impl& w, int type) {  // 0x49ABA0
    if (type == 0) { SpawnHelper(w, kHelper58BE40, 0); SpawnHelper(w, kHelper58BE60, 0); }
    else if (type == 2) SpawnHelper(w, kHelper58BE80, 2);
    else return;  // other sets: the flag belongs to the flag-7 handler
    w.runner->flags[8] = 0;
}

void Instructor(World::Impl& w, ControllerTask& c, int type, bool menu = true) {  // menu = false: drawn while a lesson entry runs (no greeting / idle reminders)
    if (c.lecture < 0) {
        TodLessonProgressLoad(w);  // a direct start (--tutorial) skips the lesson select
        const bool first = type == 0 && w.front.lesson.progress[0] == 0;
        c.lecture = first ? 0 : 0x2F8;
        c.apos[0] = 0; c.apos[1] = -11.5f; c.apos[2] = -21.f; c.arot = 0;
        if (c.lecture == 0x2F8) { c.apos[0] = 14.f; c.apos[1] = -12.f; c.apos[2] = 0.f; c.arot = 0x1000; }
    }
    int& L = c.lecture;
    if (L == 5) w.TypingSound(0x20000099);
    if (L < 700) { if (L < 0x2F8) ++L; }
    else if (L < 0x2F8) {
        if (c.apos[0] < 14.f) c.apos[0] += .23333333f;
        if (-12.f < c.apos[1]) c.apos[1] -= .0083333338f;
        if (c.apos[2] < 0.f) c.apos[2] += .35f;
        if (c.arot < 0x1000) c.arot += 0x800;
        ++L;
    } else { c.apos[0] = 14.f; c.apos[1] = -12.f; c.apos[2] = 0.f; c.arot = 0x1000; }
    if (L == 0x2F7) w.TypingSound(type == 0 ? 0x2000003b : 0x2000003c);
    ++c.menuAge;
    const Motion* m = w.EnemyMotion(c.motion, w.exe.S16(tod::kEnemyNodeSlots + 0x39 * 2));
    const int len = m && !m->data.empty() ? std::max(1, m->ticks) : 1;
    for (const auto& snd : w.sounds)  // the original asks the voice stream (0x4B9380); the port estimates 3 s per voice line
        if (((snd.id & ~kTypingSoundFlag) >> 28) == 2) {
            const int frames = VoiceFrames(w, snd.id);
            c.voiceLeft = std::max(frames, 1);
            w.tutorial.voiceUntil = w.frame + frames;
        }
    if (w.tutorial.voiceCut) { w.tutorial.voiceCut = false; c.voiceLeft = 0; }
    if (c.voiceLeft > 0) --c.voiceLeft;
    if (menu && c.menuAge == 1) {  // 0x49D0xx: the set menu's first frame says the greeting (type 0: 0x3B, type 1: 0x3C) and points
        if (type == 0) w.TypingSound(0x2000003b); else if (type == 1) w.TypingSound(0x2000003c);
        c.motion = 0x3EC; c.motionAge = 0;
    }
    // At the end of a motion: pointing only during the lecture (greeting), then idle 0x3F1 (1009); reminders at menuAge 0x5DC/0x960 = 0x3F3 (1011, neck squeeze), 0xE10 = 0x3F4 (1012, head shake) -- ids as named by the user 2026-11-17.
    // (The decompile picks a random 0x3EB.. gesture there; on the original only the pointing and the idle motion were seen.)
    if (L == 5) { c.motion = 0x3EB; c.motionAge = 0; }  // 0x49C2D0: the lecture opens with 0x3EB
    if (++c.motionAge >= len) {
        c.motionAge = 0;
        // 0x49C2D0, at the end of every motion. Lecture: 0x3EB / 0x3EF at random. After it: while a voice line plays (FUN_004B9380 on the voice
        // stream) a random gesture 0x3EB + rand % 8 (the roll 2 becomes 6, so 0x3ED is never used: 3EB 3EC 3F1 3EE 3EF 3F0 3F1 3F2), else the idle 0x3F1
        // (id 1009, confirmed by the user 2026-11-17). The earlier checks of the original ran without sound, where the voice stream is always idle.
        if (L < 0x2F8) c.motion = (w.Rand(0x0049C2D0) & 1) ? 0x3EF : 0x3EB;
        else if (c.voiceLeft > 0) { int n = int(w.Rand(0x0049C2D0) % 8); if (n == 2) n = 6; c.motion = 0x3EB + n; }
        else c.motion = 0x3F1;
        if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d instructor motion %x (voice left %d, lecture %d)\n", w.frame, c.motion, c.voiceLeft, L);
    }
    if (menu && (c.menuAge == 0x5DC || c.menuAge == 0x960)) { w.TypingSound(c.menuAge == 0x5DC ? 0x2000003d : 0x2000003e); c.motion = 0x3F3; c.motionAge = 0; }
    if (menu && c.menuAge == 0xE10) { w.TypingSound(0x2000003f); c.motion = 0x3F4; c.motionAge = 0; }
    if (const char* sheet = getenv("TOD_TUT_SPRITES")) {  // debug: contact sheet "first,count[,columns]" (hex first) of sprite ids, each labelled, page number read from the file TOD_TUT_SPRITES_PAGE (default none = page 0) so a script can step through; run together with TOD_TUT_GALLERY=1 (no lesson UI)
        unsigned first = 0xC00, count = 24, columns = 2;
        sscanf(sheet, "%x,%u,%u", &first, &count, &columns);
        columns = std::clamp(columns, 1u, 4u);
        static unsigned page = 0;
        if (w.frame % 10 == 0) if (const char* name = getenv("TOD_TUT_SPRITES_PAGE")) if (FILE* f = fopen(name, "r")) { if (fscanf(f, "%u", &page) != 1) page = 0; fclose(f); }
        first += count * page;
        const float cellW = 640.f / float(columns), cellH = 30.f;
        for (unsigned i = 0; i < count; ++i) {
            const float cx = float(i % columns) * cellW, y = []{ const char* e = getenv("TOD_TUT_SPRITES_Y0"); return e ? float(atof(e)) : 12.f; }() + float(i / columns) * cellH;
            char label[16];
            snprintf(label, sizeof label, "%X", first + i);
            ui::Text(w, cx + 90, y + 14, label, 12, 0xFFFFFFFFu, false);
            w.TypingSprite(int(first + i), cx + cellW * .5f + 20.f, y + cellH * .5f, 1, 10, 0xA, 0x0049E970);
        }
        return;
    }
    if (const char* gallery = getenv("TOD_TUT_GALLERY")) {  // debug: 2 rows x 4 instructor motions, each subtitled with its Todus id (comma separated hex)
        SceneLight(w);
        int ids[8] = {0x3EA, 0x3EB, 0x3EC, 0x3ED, 0x3EE, 0x3EF, 0x3F0, 0x3F1};
        int count = 0;
        { const char* q = gallery; while (*q && count < 8) { ids[count++] = int(strtol(q, const_cast<char**>(&q), 16)); if (*q == ',') ++q; } }
        float gx = 23.f, gy = 17.f, ox = 0.f, oy = -7.f;
        if (const char* e = getenv("TOD_TUT_GALLERY_POS")) sscanf(e, "%f,%f,%f,%f", &gx, &gy, &ox, &oy);
        const size_t first = w.draws.size();
        for (int i = 0; i < count; ++i) {
            const int col = i & 3, row = i >> 2;
            const int native = ids[i];
            const Motion* gm = w.EnemyMotion(native, w.exe.S16(tod::kEnemyNodeSlots + 0x39 * 2));
            const int glen = gm && !gm->data.empty() ? std::max(1, gm->ticks) : 1;
            const float pos[3] = {ox + (col - 1.5f) * gx, oy + (row ? -gy : gy), 6.f};
            const int rot[3] = {0, 0x1000, 0};
            if (getenv("TOD_TUT_TRACE") && w.frame % 120 == 0) fprintf(stderr, "gallery %d: id %x native %x len %d pos %.1f %.1f %.1f draws %zu\n", i, ids[i], native, glen, pos[0], pos[1], pos[2], w.draws.size());
            TodLessonAgent(w, native, int(w.frame % glen), pos, rot);
            char text[32];
            snprintf(text, sizeof text, "%d (%d)", ids[i], glen);  // digits only: the label font lacks hex letters
            float x = 80.f + col * 160.f - 8.f * float(strlen(text)) * .5f;
            const float y = row ? 440.f : 200.f;
            for (const char* ch = text; *ch; ++ch, x += 9.f) w.hud.keyLabels.push_back({x, y, 16.f, uint32_t(*ch), 0xFFFFFFFFu, 0, 0, 0});
        }
        auto bright = std::make_shared<ModelEdit>();
        bright->diffuseScale = 1.6f;
        for (size_t i = first; i < w.draws.size(); ++i) if (!w.draws[i].edit) w.draws[i].edit = bright;
        return;
    }
    SceneLight(w);
    float pos[3] = {c.apos[0], c.apos[1] + 0.1f, c.apos[2]};  // fitted against the original (2026-11-06): ~5 px higher than the first fit
    int rot[3] = {0, c.arot, 0};
    if (const char* e = getenv("AGP")) sscanf(e, "%f,%f,%f,%d,%d,%d", &pos[0], &pos[1], &pos[2], &rot[0], &rot[1], &rot[2]);
    const size_t first = w.draws.size();
    TodLessonAgent(w, c.motion, std::min(c.motionAge, len - 1), pos, rot);
    // The original shows the instructor only through the open lid: a raised hand must not stick out above or beside the lid (the lid itself
    // already hides what is behind it). Black covers over the black background outside the lid, in front of every depth.
    {
        auto cover = [&](float x1, float y1, float x2, float y2) {
            Spr(w, 0xCFC, x1, y1, .5f, 5 | 0x2000, 1, (x2 - x1), (y2 - y1) * .125f);  // the piece is 1 x 8 px
            if (!w.hudSprites.empty()) { w.hudSprites.back().tinted = true; w.hudSprites.back().tint[0] = w.hudSprites.back().tint[1] = w.hudSprites.back().tint[2] = 0.f; }
        };
        cover(0, 0, 640, 37);
        cover(0, 37, 20, 300);
        cover(620, 37, 640, 300);
    }
    auto bright = std::make_shared<ModelEdit>();
    const char* env_agd = getenv("AGD");
    bright->diffuseScale = env_agd ? float(atof(env_agd)) : 1.6f;
    for (size_t i = first; i < w.draws.size(); ++i) if (!w.draws[i].edit) w.draws[i].edit = bright;
}

// Flag 7 handler 0x499980, scene 9 (lesson 3) = 0x49AAE0: "n/ total", then one random registered key at a time, each asked `reps` times.
void KeyTrainingDrill(World::Impl& w, ControllerTask& c) {
    auto& r = *w.runner;
    auto& t = w.tutorial;
    static constexpr int kReps[5] = {3, 5, 10, 20, 30};  // 0x58C460
    const int n = int(c.keys.size()), reps = kReps[std::clamp(c.repsIdx, 0, 4)];
    Counter(w, t.count, n * reps);
    if (t.keyTasks != 0) return;  // DAT_00a378c6 != 1
    t.used[0xff] = 0;
    int left = 0;
    for (int i = 0; i < n; ++i) if (t.used[i] < reps) ++left;
    if (left == 0) { r.flags[3] = 0; r.flags[7] = 0; r.flags[6] = 1; return; }
    int idx;
    do idx = w.Rand(0x0049AAE0) % n; while (t.used[idx] >= reps);
    ++t.used[idx];
    SpawnKey(w, 0, (unsigned char)c.keys[size_t(idx)]);
}

// Lesson 3, controller state 0 (0x49C680): KEY REGISTRATION (up to eight keys), then the letter-frequency menu. START (variant 2, the drill)
// and EXIT (variant 3, leave) are chosen through the cursor: the script variant is cursor + 2 (0x49BA30).
void KeyTrainingMenu(World::Impl& w, ControllerTask& c, int type, const std::function<void()>& startEntry) {
    auto& t = w.tutorial;
    static constexpr int kReps[5] = {3, 5, 10, 20, 30};  // 0x58C460
    static constexpr int kRowSprite[10] = {0xDCA, 0xDCC, 0xDC4, 0xDC6, 0xDC8, 0xDC9, 0xDCB, 0xDC3, 0xDC5, 0xDC7};  // 0x58C44C: selected / plain
    if (!c.regInit) {  // frame counter 1: the voice, the list is cleared
        c.regInit = true;
        w.TypingSound(0x10000027);
        uint8_t& seen = w.front.lesson.progress[2];  // 0xA3C95C: the first visit also unlocks lesson 4
        if (seen == 0) { seen = 1; TodLessonProgressSave(w); w.TypingSound(0x2000014E); } else w.TypingSound(0x2000014F);
        c.keys.clear(); c.sub = 0; c.cursor = 0; c.repsIdx = 0; c.menuAge = 0;
        t.typed.clear();
    }
    ++c.menuAge;
    Instructor(w, c, type);
    Spr(w, kSetLabel[type], 102, 58, 10, 0xA);
    Spr(w, kSetHeading[type], 376, 72, 10, 0xA);
    Box(w, 186, 56, 570, 264);
    Box(w, 186, 80, 570, 0);
    const float a = std::min(c.menuAge, 10) * .1f;
    const uint32_t b = w.pressed;
    const uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
    Box(w, 225, 112, 528, 0);  // 0x49B3C0: the line under the heading
    if (c.sub == 0) {
        std::string typed;
        typed.swap(t.typed);
        if (buttons & 2 && !c.keys.empty()) { w.TypingSound(0x21A9); c.keys.pop_back(); c.menuAge = 0xB4; }  // Backspace (0x49C680: key 0x2A)
        for (char ch : typed) {
            unsigned char u = (unsigned char)ch;
            if (u < 0x20 || u > kIsoKeyChar) continue;  // the ISO key can be registered too
            if ((u == '\\' && !KeyLayoutHasIsoKey(KeyLayout(w.tutorial.layout))) || u == '|' || u == '`' || u == ' ') { w.TypingSound(0x20000151); continue; }  // an ISO keyboard's backslash position is a key of its own (German #)
            if (u >= 'a' && u <= 'z') u -= 0x20;
            if (c.keys.size() >= 8) { w.TypingSound(0x20000152); continue; }
            if (c.keys.find(char(u)) != std::string::npos) { w.TypingSound(0x20000150); w.TypingSound(0x200A9); continue; }
            w.TypingSound(0x300A9);
            c.keys.push_back(char(u));
            c.menuAge = 0xB4;
        }
        if (!c.keys.empty()) {
            ui::KeyHelp(w, 94, HelpLabel(0x1004, "Delete a Letter:"), {"Bksp"});  // sprite 0xDD9: "Delete a Letter: BS / Start the Lesson: Enter"
            ui::KeyHelp(w, 130, HelpLabel(0x1005, "Start the Lesson:"), {"Enter"});
            LightSpecial(w, 2, 4);                 // the laptop's Enter key glows blue
            if (buttons & 0xC) {  // Enter (0x8 in the original; the port's Enter/Space arrive as 0xC like in the other lesson screens)
                w.TypingSound(0x121A9);
                c.menuAge = 2; c.repsIdx = 1; c.cursor = 1; c.sub = 1;
            }
        }
        Spr(w, 0xDCD, 375, 97, 10, 0xA, a);  // KEY REGISTRATION
        for (int i = 0; i < 8; ++i) {
            const float x = float(i % 4) * 97.5f + 228.75f, y = 147.f + 75.f * float(i / 4);
            if (i < int(c.keys.size())) BigKey(w, (unsigned char)c.keys[size_t(i)], x, y - 5.f, 10, a);  // the label of the layout's key
            if (i < int(c.keys.size())) BigKey(w, (unsigned char)c.keys[size_t(i)], x, y - 5.f, 10, a);  // the label of the key's position on this keyboard
            // 0x49E9C0 pulses the slot the next key goes to
            Spr(w, 0xD0B, x, y, 10, 0xA, i == int(c.keys.size()) ? 1.f - float(w.frame % 30) / 60.f : a);
        }
        return;
    }
    // sub-state 1: the letter-frequency menu
    if ((buttons & 0x10) && c.cursor > 0) { w.TypingSound(0xA9); --c.cursor; }
    if ((buttons & 0x20) && c.cursor < 2) { w.TypingSound(0xA9); ++c.cursor; }
    if (buttons & 2) c.cursor = 2;
    if (c.cursor == 0) {
        if ((buttons & 0x40) && c.repsIdx > 0) { w.TypingSound(0xA9); --c.repsIdx; }
        else if ((buttons & 0x80) && c.repsIdx < 4) { w.TypingSound(0xA9); ++c.repsIdx; }
    } else if (buttons & 0xC) {
        if (c.cursor == 1 && c.menuAge > 0x3C) {  // START TRAINING
            w.TypingSound(0x80000000u); w.TypingSound(0x80000002u); w.TypingSound(0x121A9);
            c.cursor = 0; c.regInit = false; startEntry();
            return;
        }
        if (c.cursor == 2) {  // EXIT
            w.TypingSound(0x100A0); w.TypingSound(0x80000002u); w.TypingSound(0x500A9);
            c.cursor = 1; startEntry();
            return;
        }
    }
    (void)kReps;
    Spr(w, 0xDCE, 375, 97, 10, 0xA, a);  // LETTER FREQUENCY
    if (c.cursor == 0) {
        const bool blink = (w.frame % 30) < 15;
        Spr(w, 0xCC2 + blink, 516, 155, 10, 0xA, a);
        Spr(w, 0xCC4 + blink, 234, 155, 10, 0xA, a);
    }
    Spr(w, kRowSprite[(c.cursor != 0 ? 5 : 0) + c.repsIdx], 375, 155, 10, 0xA, a);
    Spr(w, 0xDDC - (c.cursor != 1), 375, 185, 10, 0xA, a);
    Spr(w, 0xCD1 + (c.cursor != 2), 375, 215, 10, 0xA, a);
}

// Flag 7 handler 0x49A350, scene 7 (lesson 5): the free words drill. The room (model 0x1D25) is drawn at (0,0,16) every frame; zombies are
// made by the arcade spawn (FUN_004200D0, record type 0x30) whenever few live, and the typing engine gives them words from the chosen
// sentence group. "Rest NNN" counts the remaining zombies (only up to 50).
void FreeDrill(World::Impl& w, ControllerTask& c) {
    auto& r = *w.runner;
    auto& t = w.tutorial;
    static constexpr int kCount[5] = {10, 20, 30, 50, 101};
    static constexpr int kGroup[6] = {100, 300, 500, 700, 900, 2000};  // 0x58C360
    const int length = t.freeOpt[0], limit = kCount[std::clamp(t.freeOpt[3], 0, 4)];
    auto pickWords = [&] {  // 0x49AAA0
        const int base = kGroup[length];
        w.TypingWords(-1, base + w.Rand(0x0049AAA0) % (kGroup[length + 1] - base));
    };
    if (t.freeAge == 0) {
        t.fullScene = true; t.freeSpawned = 0; t.freeSpot = 0; t.freeEnd = 0;
        std::string exclude;
        if (t.freeOpt[1] == 1) exclude += "0123456789";
        if (t.freeOpt[2] == 1) exclude += "\\.,?!_[]-%'$#@";  // the string at 0x5E8870
        w.typing.setWordCharacterPreference(exclude.empty() ? 0 : 2, exclude);
        pickWords();
    }
    ++t.freeAge;
    w.canShoot = 1;                  // the typing engine only works while shooting is allowed
    w.playerPos[0] = 0; w.playerPos[1] = 0; w.playerPos[2] = -37.f;  // the zombies walk up to the held camera (fitted against the original)
    {   // the room
        const int model = 0x1D25;
        if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
        Mat4 m = Mat4::Identity();
        mx::Translate(m, 0.f, 0.f, 16.f);
        if (model > 0) if (auto* d = w.Draw(model, m, 7, -1.f, false, -1, false)) d->noMeshCull = true;
    }
    int live = 0;
    for (Task* task : w.ts.Live()) {
        if (!task->alive || !task->data) continue;
        if (auto* e = dynamic_cast<EnemyTask*>(task->data.get())) {
            if (e->hp > 0) ++live;
            e->typingFlags |= 0x200u;  // the lesson camera counts as an event camera, which hides words unless flag 0x200 forces them (0x4B1719)
        }
    }
    if (limit < 51) {  // FUN_004A9AD0(0xD, count - spawned): Rest NNN x head
        const int rest = std::max(0, limit - t.freeSpawned) + live;
        auto sprite = [&](int id, float x, float y) {  // as the Drill mode's counters (world_typing_drill_game.cpp Sprite): raw TOD sprite ids
            SpriteDef d;
            d.id = id; d.x = x; d.y = y; d.depth = .1f; d.flags = 5;
            d.sx = d.sy = 1.f; d.alpha = 1.f; d.source = 0x004A6170;
            w.hudSprites.push_back(d);
        };
        sprite(0xE80, 232, 76);
        for (int i = 0; i < 3; ++i) sprite(0xE72 + (rest / (i == 0 ? 100 : i == 1 ? 10 : 1)) % 10, 285.f + 24 * i, 75);
        sprite(0xE7F, 365, 75); sprite(0xE82, 382, 75);
    }
    if (t.freeSpawned >= limit && limit < 101) {  // all spawned: when the last is gone the screen fades and the drill ends (flag 6)
        if (live == 0) {
            ++t.freeEnd;
            if (t.freeEnd == 1) w.TypingSound(0x10000025);
            if (t.freeEnd > 0x3C) {  // a black quad (model 0x96F, scale 26.9, at z -34.9) sinks down the screen over the last 60 frames
                const int model = 0x96F;
                if (model > 0 && size_t(model) < w.modelLoaded.size() && !w.modelLoaded[size_t(model)]) w.ProcessRequest({0x50, uint32_t(model)});
                Mat4 m = Mat4::Identity();
                mx::Translate(m, 0.f, 5.74f - float(t.freeEnd - 0x3C) * (1.f / 60.f) * 1.901f + 0.12f, -34.9f);
                mx::RotX(m, -0x8000); mx::RotY(m, 0); mx::RotZ(m, 0);
                mx::Scale(m, 26.9f, 26.9f, 26.9f);
                if (model > 0) if (auto* d = w.Draw(model, m, 8, -1.f, false, -1, false)) d->noMeshCull = true;
            }
            if (t.freeEnd > 0x77) {
                t.fullScene = false; t.freeAge = 0;
                r.flags[7] = 0; r.flags[6] = 1;
            }
        }
        return;
    }
    if (live < (length < 2 ? 3 : 2)) {  // 0x49A350: fewer than four (three) live actors including the controller
        if (t.freeSpawned != 0 && t.freeSpawned % 10 == 0) pickWords();
        ++t.freeSpawned;
        static constexpr float kSpot[3][3] = {{24.81f, 0.f, 45.61f}, {0.f, 0.f, 51.f}, {-24.81f, 0.f, 45.61f}};  // 0x58C260
        static constexpr uint8_t kKind[4] = {14, 7, 16, 11};   // 0x58C22C
        SpawnRecord rec;
        rec.type = 0x30; rec.flags = 0x30000;
        memcpy(rec.pos, kSpot[t.freeSpot % 3], 12);
        rec.state = 10; rec.lo = 0;
        const int k = length + 1 > 3 ? 0 : length + 1;  // 0x49A350: the kind row follows the word length
        rec.params[0] = kKind[k]; rec.params[1] = k == 0 ? 1 : 0; rec.params[2] = 1;
        w.SpawnFromRecord(0x09, rec);
        ++t.freeSpot;
    }
}

// Lesson 5, controller state 0 (0x49BAB0): FREE WORDS TRAINING. Rows: word length (5 values), numbers, shift special keys (ON = 0, OFF = 1),
// number of zombies (10 / 20 / 30 / 50 / endless), START TRAINING (cursor 4: variant 2) and EXIT (cursor 5: variant 3 = leave).
void FreeWordsMenu(World::Impl& w, ControllerTask& c, int type, const std::function<void()>& startEntry) {
    static constexpr int kMax[4] = {4, 1, 1, 4};                          // 0x58C430
    static constexpr int kLabel[6] = {0xCC9, 0xCCB, 0xCCD, 0xCCF, 0xCC7, 0xCD1};  // list 0x58C3B8
    static constexpr int kZombies[5] = {0xCE5, 0xCE3, 0xCE1, 0xCE9, 0xCE7};     // 0x58C440
    int* opt = w.tutorial.freeOpt;
    if (!c.regInit) { c.regInit = true; c.cursor = 0; c.menuAge = 0; w.tutorial.typed.clear(); }
    ++c.menuAge;
    Instructor(w, c, type);
    if (c.menuAge == 4) { w.TypingSound(0x10000027); w.TypingSound(0x20000058); }  // 0x49BAB0 on its second frame (before its counter increments): the menu's music and the instructor's line (Instructor() also counts menuAge)
    Spr(w, kSetLabel[type], 102, 58, 10, 0xA);
    Spr(w, kSetHeading[type], 376, 72, 10, 0xA);
    Box(w, 186, 56, 570, 264);
    Box(w, 186, 80, 570, 0);
    const float a = std::min(c.menuAge, 10) * .1f;
    const uint32_t b = w.pressed;
    uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
    if ((buttons & 0x10) && c.cursor > 0) { w.TypingSound(0xA9); --c.cursor; }
    if ((buttons & 0x20) && c.cursor < 5) { w.TypingSound(0xA9); ++c.cursor; }
    if (buttons & 2) { if (c.cursor == 5) buttons |= 0xC; else { w.TypingSound(0xA9); c.cursor = 5; } }  // Backspace: to EXIT, then confirm
    if (c.cursor < 4) {
        if (buttons & 0x40) { w.TypingSound(0xA9); if (--opt[c.cursor] < 0) opt[c.cursor] = kMax[c.cursor]; }
        if (buttons & 0x80) { w.TypingSound(0xA9); if (++opt[c.cursor] > kMax[c.cursor]) opt[c.cursor] = 0; }
    }
    const bool blink = (w.frame % 30) < 15;
    for (int i = 0; i < 6; ++i) {
        const float y = float(i * 28 + 104);
        const int plain = i != c.cursor;
        if (i < 4) {
            Spr(w, kLabel[i] + plain, 312, y, 10, 0xA, a);
            int value = i == 3 ? kZombies[opt[3]] + plain : (i == 0 ? 0xCD3 : 0xCDD) + opt[i] * 2 + plain;  // 0x58C438
            Spr(w, value, 440, y, 10, 0xA, a);
            if (i == c.cursor) {
                Spr(w, 0xCC2 + blink, 516, y, 10, 0xA, a);
                Spr(w, 0xCC4 + blink, 234, y, 10, 0xA, a);
            }
        } else {
            Spr(w, kLabel[i] + plain, 376, y, 10, 0xA, a);
        }
    }
    if ((buttons & 0xC) && c.cursor >= 4) {
        if (c.cursor == 4) {  // START TRAINING
            w.TypingSound(0x121A9); w.TypingSound(0x10000021);
            c.cursor = 0; c.regInit = false; startEntry();
        } else {              // EXIT
            w.TypingSound(0x80000000u);
            c.cursor = 1; startEntry();
        }
    }
}

// Actor 0x6F (Todus 0x49B6E0): the lesson controller; the record's kind selects the state (0 select, 1..5 the lesson sets).
// Kinds 1 and 2 start in the set menu 0x49CF30 (lesson set = kind - 1, "type" 0xA379F0).
void ControllerFrame(Task& task) {
    auto& world = *CurrentWorld();
    auto& c = task.As<ControllerTask>();
    auto& r = *world.runner;
    // Script flag 6 (0x00A37A46) clears the persistent lesson objects; the original's flag handlers drop it again.
    if (c.seenClear) { r.flags[6] = 0; c.seenClear = false; }
    if (r.flags[6]) c.seenClear = true;
    if (c.age == 0) {  // 0x49B9A0: the camera of the lesson screen, (0, 3, -40) looking at (0, 3, 0); the keyboard task 0x49F100
        world.NewTask<KeyboardTask>(KeyboardFrame, 0x0049F160);
        world.tutorial.keyboardState = 0; world.tutorial.closing = false;
        world.tutorial.cameraHeld = true;
    }
    ++c.age;
    if (c.age == 5 && getenv("TOD_TUT_TRACE")) fprintf(stderr, "pool models: 6712->%d 6892->%d ripple 5604->%d 5784->%d\n", (6712), (6892), (5604), (5784));
    // test hook: starts at the first frame the lid is open (not at a fixed frame: the script's text would show on the closed laptop)
    if (!c.variantHooked && c.age >= 30 && (world.tutorial.keyboardState < 0 || world.tutorial.keyboardState == 4)) {
        c.variantHooked = true;
        if (const char* v = getenv("TOD_TUT_VARIANT")) {
            r.variant = atoi(v);
            r.script = world.mem.Script(r.mode, r.scene, r.variant);
            r.yield = false;
            r.waitCounter = -1;
            c.state = 2;
            if (const char* j = getenv("TOD_TUT_JUMP")) {  // test hook: continue the script at an address (e.g. 0x9792B4 = lesson 2's first Final Test)
                r.script = uint32_t(strtoul(j, nullptr, 0));
                r.flags[5] = r.flags[6] = r.flags[7] = r.flags[8] = r.flags[9] = 0;
            }
        }
    }
    const int type = std::clamp(c.kind - 1, 0, 4);
    world.tutorial.type = type;
    auto startEntry = [&] {
        r.variant = c.cursor + 2;
        r.script = world.mem.Script(r.mode, r.scene, r.variant);
        r.yield = false; r.waitCounter = -1;
        r.flags[0xF1] = 1; r.flags[0xF2] = 0; r.flags[0xF4] = 0;
        world.tutorial.pauseActors = 0; world.tutorial.modWaits = 0; world.tutorial.keyTasks = 0; world.tutorial.practiceIndex = 0; world.tutorial.typed.clear();
        c.menuAge = 0;
        c.state = 2;
    };
    // The screen content (instructor, lesson text, menus) shows only while the laptop's lid is open (keyboard state 4) or no laptop exists.
    const bool open = (world.tutorial.keyboardState < 0 || world.tutorial.keyboardState == 4) && !world.tutorial.fullScene;
    {   // port: F6 / F7 set the pace of lesson 2's timed prompt (12.5 % steps, 12.5 %..100 %), in its set menu and while a prompt runs
        auto& t = world.tutorial;
        const uint8_t keys = t.paceKeys;
        t.paceKeys = 0;
        const bool menuShown = c.kind == 2 && c.state == 0 && open && c.lecture >= 0x2F8;
        const bool promptLive = c.kind == 2 && world.frame - t.promptFrame <= 30;  // (also the short gap between two prompts)
        if (keys && (menuShown || promptLive)) {
            int& pace = world.front.lesson.paceEighths;
            const int before = pace;
            if (keys & 1) pace = std::max(1, pace - 1);
            if (keys & 2) pace = std::min(8, pace + 1);
            t.paceToast = 150;  // the value shows again (and the timer restarts) on every press, also at a limit
            if (pace != before) TodLessonProgressSave(world);
        }
        if (t.paceToast > 0) --t.paceToast;
        if (promptLive) PaceToast(world, true);
    }
    bool inputUsed = false;  // a press already handled this frame (the result screen's NO)
    {   // diagnosis: who raised flag 6 (the script's "go on") while the Final Test (flag 2) was still running?
        static int prev6 = 0;
        if (r.flags[6] == 1 && prev6 == 0 && r.flags[2] == 1)
            fprintf(stderr, "frame %d tutorial: flag 6 raised during the Final Test (state %d, variant %d, flags 3=%d 7=%d 9=%d, buttons %X, typed %zu, skipping %d, zombies %zu, modWaits %d, endTimer %d)\n",
                    world.frame, c.state, int(r.variant), int(r.flags[3]), int(r.flags[7]), int(r.flags[9]), unsigned(world.pressed), world.tutorial.typed.size(), int(r.skipping),
                    world.tutorial.zombieList.size(), world.tutorial.modWaits, world.tutorial.endTimer);
        prev6 = r.flags[6];
    }
    if (c.state == 4) {  // 0x49DD50: the laptop has closed and spun away -> scene 0, the lesson select
        if (world.tutorial.keyboardState >= 0) return;
        world.tutorial.closing = false;
        world.hudSprites.clear();
        world.FrontAfterStart();
        world.front.menuCursor = 2;
        world.front.modeRequest = 4;
        {   // the select returns to the lesson just played (type -> cursor; matters for a --tutorial direct start, the menu path already has it)
            static constexpr int kCursorOfType[5] = {0, 1, 3, 4, 2};
            world.front.lesson.cursor = kCursorOfType[type];
        }
        if (world.front.cfgMenu.launch) {   // the Configuration Mode editor was left: back to the language's menu
            ConfigMenuReturnFromEditor(world);
            world.front.todSel = 0; world.front.todScreenAge = 0;
            world.ts.KillCurrent();
            return;
        }
        TodLessonSelectInit(world);
        world.front.todScreen = TodScreen::kLessonSelect; world.front.todSel = 0; world.front.todScreenAge = 0;
        world.ts.KillCurrent();
        return;
    }
    if (c.state == 2) {  // 0x49D3C0: the per-flag handlers (table 0x5E8848) run every frame for a flag equal to 1
        if (r.flags[4] == 1 && type == 0) {  // 0x49B590: the hands (set 0 only)
            r.flags[4] = 0;
            world.NewTask<HandsTask>(HandsFrame, 0x0049B5D0); ++world.tutorial.keyTasks;
        }
        if (r.flags[0] == 1) r.flags[0] = 0;  // 0x4995B0 plays the pointing gesture 0x343 (native 0x31A, an entrance walk with this pose): not used yet
        if (r.flags[5] == 1) { r.flags[5] = 0; ResetDrill(world); }  // 0x4995D0
        if (r.flags[7] == 1 && c.kind == 1) PracticeFlag(world, r.variant);
        if (r.flags[7] == 1 && c.kind == 2) DrillFlag(world, r.variant);
        if (r.flags[7] == 1 && c.kind == 5) KeyTrainingDrill(world, c);
        if (r.flags[7] == 1 && c.kind == 4) FreeDrill(world, c);
        if (r.flags[9] == 1 && type != 0) ResultFrame(world, type);
        if (r.flags[8] == 1) HelperFlag(world, type);  // 0x49ABA0: the helper actors of the 3D scene
    }
    if ((c.kind != 1 && c.kind != 2) || c.state == 2 || c.state == 3) {  // (kind 5 shares the script screens)
        // The lesson screen while an entry runs: the lesson label, the frame and the entry's own title bar (0x49C000; 0xC21 The Road, 0xC23 Left Hand,
        // 0xC24 Right Hand, 0xC25 Shift, observed on the original, set 0), the SKIP hint while the script waits for Enter.
        if (c.state == 2 && r.inTimedWait && !r.skippable && !r.skipping && r.flags[7] != 1 && r.flags[9] != 1 && c.menuAge > 1) {
            // port extension: Enter also ends an animation page (a timed wait outside the script's own skippable pages, e.g. the thief scene) at once
            const uint32_t b = world.pressed;
            if (((b & 0xFFF) | ((b >> 16) & 0xFFF)) & 0xC) {
                r.skipping = r.timedSkip = true;
                world.TypingSound(0x80000002u);
                world.tutorial.voiceUntil = world.frame; world.tutorial.voiceCut = true;
            }
        }
        auto practiceScreen = [&] {
            if (!open) return;  // 0x49D3C0 draws 0x49C000 / 0x49C2D0 only while the lid is open
            if (r.flags[0x10] != 0) { ScreenMasks(world); return; }  // 0x49C000: flag 0x10 (DAT_00a37a50) draws only the masks (the 3D scene of the Final Test)
            if (!(c.state == 5 && r.flags[7] == 1)) Instructor(world, c, type, false);  // 0x49DA00 draws only the frame while the thief runs
            static constexpr int kEntryTitle0[4] = {0xC21, 0xC23, 0xC24, 0xC25};
            Spr(world, kSetLabel[type], 102, 58, 10, 0xA);
            // The entry's title (0x49C000): lesson 1 per entry, lesson 2 per entry and stage (Basic / Adv. / Final Test, table 0x58BF18)
            static constexpr int kTitle1[] = {0xC75, 0xC74, 0xC76, 0xC78, 0xC79, 0xC7A, 0xC7B, 0xC7C, 0xC7D, 0xC7E, 0xC7E, 0xC7E};
            int title = kSetHeading[type];
            if (type == 0 && c.cursor < 4) title = kEntryTitle0[c.cursor];
            else if (type == 1 && r.variant >= 2 && r.variant <= 5) title = kTitle1[(r.variant - 2) * 3 + std::min<int>(world.tutorial.used[0xff], 2)];
            Spr(world, title, 376, 72, 10, 0xA);
            if (type == 1 && world.tutorial.worstKey[0] != 0 && r.flags[7] == 1) Spr(world, 0xCA8, 376, 100, 10, 0xA);  // the worst keys are practised
            const bool results = r.flags[9] == 1 && type != 0;
            if ((r.skippable && !r.skipping && c.state == 2) || results) ui::KeyHelp(world, 98, HelpLabel(0x1003, "SKIP:"), {"Enter"});  // SKIP : Enter (DAT_00a0fdb8, op 0x2C; 0x136C = 3 in the result), drawn with the keycaps of Configuration Mode
            Box(world, 186, 56, 570, 264);
            Box(world, 186, 80, 570, 0);
        };
        if (c.state == 2 && r.flags[0xF2] == 1) {  // 0x49D3C0: the script is done; flag 0xF4 leaves (0x49DD50), else the result screen
            fprintf(stderr, "frame %d tutorial: script done (variant %d) flags 2=%d 3=%d 6=%d 7=%d 9=%d 0x10=%d F4=%d, zombies %zu, keyTasks %d\n", world.frame, int(r.variant),
                    int(r.flags[2]), int(r.flags[3]), int(r.flags[6]), int(r.flags[7]), int(r.flags[9]), int(r.flags[0x10]), int(r.flags[0xF4]), world.tutorial.zombieList.size(), world.tutorial.keyTasks);
            const bool leave = r.flags[0xF4] == 1;
            r.flags[0xF2] = r.flags[0xF4] = 0;
            if (leave) {  // 0x49D3C0: the lesson objects leave (flag 6), sounds and voice stop, the laptop closes; 0x49DD50 waits for it
                r.flags[6] = 1;
                world.TypingSound(0x80000001u); world.TypingSound(0x80000002u);
                world.tutorial.closing = true;
                c.state = 4; c.menuAge = 0;
                return;
            }
            if (type == 2) { c.state = 5; c.resultCursor = 0; c.menuAge = 0; r.flags[7] = 0; }  // 0x49D3C0: lesson 4 asks "Did you understand everything?" (0x49DA00)
            else if (type < 2 || type >= 3) { c.state = 3; c.resultCursor = 1; c.menuAge = 0; }  // 0x49D3C0: cursor = NO, state 0x49D560
            else {
                uint8_t* progress = &world.front.lesson.progress[type];
                if (type < 4 && *progress < r.variant - 1) { *progress = uint8_t(r.variant - 1); TodLessonProgressSave(world); }
                r.flags[0xF1] = 0;
                c.cursor = 0; c.menuAge = 0; c.state = 0;
                r.variant = 1;
                r.script = world.mem.Script(r.mode, r.scene, 1);
                r.yield = false; r.waitCounter = -1;
            }
        }
        if (c.state == 5) {  // 0x49DA00: lesson 4's question (rows 0xCB1 / 0xCB3 / 0xCB5), flag 7 = the thief runs (the menu is not drawn)
            practiceScreen();
            if (r.flags[7] != 1) {
                ++c.menuAge;
                const uint32_t b = world.pressed;
                const uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
                if ((buttons & 0x10) && c.resultCursor > 0) { world.TypingSound(0xA9); --c.resultCursor; }
                if ((buttons & 0x22) && c.resultCursor < 2) { world.TypingSound(0xA9); ++c.resultCursor; }  // Backspace (2) moves down as well
                const float a = std::min(c.menuAge, 10) * .1f;
                Spr(world, 0xCC0, 375, 110, 10, 0xA, a);
                static constexpr int kQuestion[3] = {0xCB1, 0xCB3, 0xCB5};  // 0x58C498
                for (int i = 0; i < 3; ++i) Spr(world, kQuestion[i] + (i != c.resultCursor), 372, float(161 + 28 * i), 10, 0xA, a);
                (void)a; ui::KeyHelp(world, 80, HelpLabel(0x1001, "SELECT:"), {"Up", "Down"}); ui::KeyHelp(world, 116, HelpLabel(0x1002, "OK:"), {"Enter"});  // SELECT / OK
                if (buttons & 0xC) {
                    world.TypingSound(0x121A9);
                    uint8_t& progress = world.front.lesson.progress[3];  // 0xA3C95D: lesson 5 opens
                    if (progress < r.variant - 1) { progress = uint8_t(r.variant - 1); c.dirty = true; TodLessonProgressSave(world); }
                    c.menuAge = 0;
                    if (c.resultCursor == 0) { c.cursor = 0; startEntry(); return; }  // tell me again: the lecture (variant 2)
                    if (c.resultCursor == 1) {  // type my own way: the thief runs in (0x49ABA0 table 0x58BE80), flag 7 hides the menu
                        r.flags[7] = 1; c.resultCursor = 0;
                        SpawnHelper(world, kHelper58BE80, 2);
                        return;
                    }
                    c.cursor = c.dirty ? 1 : 2;  // yes: variant 3 (the unlock sequence) after a new unlock, else 4 (leave)
                    startEntry();
                    return;
                }
            }
            return;
        }
        if (c.state == 3 && (c.kind == 1 || c.kind == 2 || c.kind == 4 || c.kind == 5)) {  // 0x49D560: "TRAINING IS OVER!", RETRY? YES / NO
            practiceScreen();
            ++c.menuAge;
            const float a = std::min(c.menuAge, 10) * .1f;
            Spr(world, 0xC5A, 375, 110, 10, 0xA, a);
            Spr(world, 0xC57, 372, 160, 10, 0xA, a);
            Box(world, 288, 145, 457, 240);
            if (c.menuAge == 1) world.TypingSound(type == 0 ? 0x20000040 : 0x20000041);
            const uint32_t b = world.pressed;
            uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
            if (getenv("TOD_TUT_AUTO") && c.menuAge == 150) {  // test hook: NO, or YES the first time with TOD_TUT_RETRYYES
                static int answered = 0;
                if (getenv("TOD_TUT_RETRYYES") && answered++ == 0) c.resultCursor = 0;
                buttons |= 0x8;
            }
            if ((buttons & 0x10) && c.resultCursor > 0) { world.TypingSound(0xA9); --c.resultCursor; }
            if ((buttons & 0x22) && c.resultCursor < 1) { world.TypingSound(0xA9); ++c.resultCursor; }
            static constexpr int kYesNo[2] = {0xC72, 0xC55};
            for (int i = 0; i < 2; ++i) Spr(world, kYesNo[i] + (i != c.resultCursor), 372, float(189 + 28 * i), 10, 0xA, a);
            if (buttons & 0xC) {
                world.TypingSound(0x121A9);
                auto toMenu = [&] {  // the set / registration / options screen again (script variant 1)
                    c.regInit = false;
                    r.flags[0xF1] = 0;
                    c.cursor = 0; c.menuAge = 0; c.state = 0;
                    r.variant = 1;
                    r.script = world.mem.Script(r.mode, r.scene, 1);
                    r.yield = false; r.waitCounter = -1;
                    inputUsed = true;  // the menu below runs this frame too: the same Enter must not start the first entry again
                };
                if (c.resultCursor == 0) {  // YES (0x49D560): lesson 3 chooses its keys again, the others run the entry's script again
                    world.TypingSound(0x20000044 + (world.frame & 3));
                    if (type == 4) toMenu();
                    else { startEntry(); return; }
                } else if (type == 4) {  // NO in lesson 3 leaves the lesson (0x49DD50)
                    r.flags[6] = 1;
                    world.TypingSound(0x80000001u); world.TypingSound(0x80000002u);
                    world.tutorial.closing = true;
                    c.state = 4; c.menuAge = 0;
                    return;
                } else {  // NO: lessons 1, 2 save the progress (0x49DCC0) and show their set menu, lesson 5 its options (0x49BAB0)
                    if (type < 2) {
                        world.TypingSound(0x20000048 + (world.frame & 3));
                        uint8_t* progress = &world.front.lesson.progress[type];
                        if (*progress < r.variant - 1) { *progress = uint8_t(r.variant - 1); TodLessonProgressSave(world); }
                    }
                    const int played = c.cursor;
                    toMenu();
                    if (type < 2) {  // the menu preselects the training after the one just finished (Return after the last, or while the next is locked)
                        const int last = kListCount[type] - 1, next = played + 1;
                        c.cursor = next < last && next <= int(world.front.lesson.progress[type]) ? next : last;
                    }
                }
            }
            if (c.state == 3) return;
        }
        if (c.state == 2) {
            practiceScreen();
            return;
        }
    }
    if (c.kind == 6) {  // Configuration Mode: the laptop with its keyboard and the dictionary editor on its screen
        if (!world.tutorial.config) world.tutorial.config = std::make_shared<ConfigEditor>();
        auto& editor = *world.tutorial.config;
        if (open) {
            Box(world, 186, 56, 570, 264);
            Box(world, 186, 80, 570, 0);
            const uint32_t b = world.pressed;
            const uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
            const bool editing = editor.State() == EditorState::Editing;
            const auto before = editor.State();
            const int position = editor.Position();
            if (buttons & 0x10) editor.Key(EditorKey::Up);
            if (buttons & 0x20) editor.Key(EditorKey::Down);
            if ((buttons & 0x30) && editor.Position() != position) world.TypingSound(0xA9);  // the lesson menus' cursor sound
            if (buttons & 0x40) editor.Key(EditorKey::Left);
            if (buttons & 0x80) editor.Key(EditorKey::Right);
            if (buttons & 0xC) { editor.Key(EditorKey::Enter); world.TypingSound(0x121A9); }  // the lesson menus' confirm sound
            if (buttons & 2) editor.Key(EditorKey::Backspace);
            std::string typed;
            typed.swap(world.tutorial.typed);
            for (size_t at = 0, n; at < typed.size(); at += n) {   // UTF-8 text and Escape (queued like a record name)
                char32_t cp = 0;
                n = NameDecode(typed, at, cp);
                if (!n) { n = 1; continue; }
                if (cp == 0x1B) editor.Key(EditorKey::Escape);
                else if (cp == '\b') editor.Key(EditorKey::Backspace);
                else if (cp >= 1 && cp <= 4) editor.Key(cp == 1 ? EditorKey::Home : cp == 2 ? EditorKey::End : cp == 3 ? EditorKey::PageUp : EditorKey::PageDown);   // from play.cpp
                else editor.Text(cp);
            }
            (void)editing; (void)before;
            if (editor.TextRejected()) { world.TypingSound(0x20000151); editor.ClearRejected(); }
            std::string language = "English (UK)";
            for (const auto& info : TypingLanguagesInstalled()) if (info.code == TypingLanguageCode()) language = info.menu;
            ui::Editor(world, editor.View(), language);
        }
        if (editor.Done()) {   // Escape at the top level leaves, like the lessons' last entry
            world.tutorial.config.reset();
            r.flags[6] = 1;
            world.TypingSound(0x80000001u); world.TypingSound(0x80000002u);
            world.tutorial.closing = true;
            c.state = 4; c.menuAge = 0;
        }
        return;
    }
    if (c.kind == 4) {  // lesson 5: the free words options (0x49BAB0)
        if (c.state == 0 && open) FreeWordsMenu(world, c, type, startEntry);
        return;
    }
    if (c.kind == 3) {  // lesson 4 has no menu either: 0x49BA30 starts variant 2 (the lecture) at once
        if (c.state == 0 && open) { c.cursor = 0; startEntry(); }
        return;
    }
    if (c.kind == 5) {  // lesson 3 has no set menu: the key registration (0x49C680)
        if (c.state == 0 && open) KeyTrainingMenu(world, c, type, startEntry);
        return;
    }
    if (c.kind != 1 && c.kind != 2) return;
    if (!open) return;  // 0x49CF30: nothing (instructor, menu, input) until the lid is open
    // ---- the set menu 0x49CF30 (the 760-frame first-visit lecture of the agent, 0x49C2D0, is not ported: the menu shows at once)
    if (getenv("TOD_TUT_MASKS")) { DrawWarehouse(world); ScreenMasks(world); }  // test hook
    const int* list = kLists[type];
    const int count = kListCount[type];
    const int unlocked = type < 4 ? world.front.lesson.progress[type] : 0;
    Instructor(world, c, type);
    if (c.lecture < 0x2F8) return;  // the menu waits for the lecture
    Spr(world, kSetLabel[type], 102, 58, 10, 0xA);  // "Lesson_N"
    Spr(world, kSetHeading[type], 376, 72, 10, 0xA);  // the set's heading
    if (c.help) { const float off = getenv("TOD_TUT_GALLERY") ? -400.f : 0.f; ui::KeyHelp(world, 80 + off, HelpLabel(0x1001, "SELECT:"), {"Up", "Down"}); ui::KeyHelp(world, 116 + off, HelpLabel(0x1002, "OK:"), {"Enter"}); }  // SELECT / OK
    Box(world, 186, 56, 570, 264);
    Box(world, 186, 80, 570, 0);
    if (c.kind == 2) PaceToast(world, false);
    const uint32_t b = inputUsed ? 0u : world.pressed;
    uint32_t buttons = (b & 0xFFF) | ((b >> 16) & 0xFFF);
    if (c.state == 0) {
        if (buttons & 0x10) {
            if (c.cursor > 0) { world.TypingSound(0xA9); --c.cursor; }
            if (unlocked < c.cursor) c.cursor = 0;
        }
        if (buttons & 0x20) {
            if (c.cursor < count - 1) { world.TypingSound(0xA9); ++c.cursor; }
            if (unlocked < c.cursor) c.cursor = count - 1;
        }
        if (buttons & 2) {
            if (c.cursor == count - 1) buttons |= 0xC;
            else { world.TypingSound(0xA9); c.cursor = count - 1; }
        }
        c.help = true;
    }
    for (int i = 0; i < count; ++i) {
        if (i != count - 1 && i > unlocked) continue;
        Spr(world, list[i] + (i != c.cursor), 376, float(104 + 32 * i), 300, 0xA, std::min(c.menuAge, 10) * .1f);
    }
    if (c.state == 0 && (buttons & 0xC)) {  // 0x49CF30 confirm -> 0x49D280
        world.TypingSound(0x121A9);
        if (c.cursor != count - 1) world.TypingSound(int(kEntryVoice[type]) + c.cursor);
        c.help = false;
        c.state = 1;
    }
    // 0x49D280: the entry's script variant starts when the voice stream is idle (FUN_004B9380 == 0 or 5): the entry's own comment ("Verstehe, ...") plays to the end
    // first; the voice channel is a single one, so the lecture's first line would otherwise cut it after a word.
    if (c.state == 1 && world.frame >= world.tutorial.voiceUntil) startEntry();
}
}  // namespace

void World::Impl::TutorialCamera() {
    // The lesson camera stands still, so the script's camera waits (op 0x43 etc.) must never hang on the director's own "settled" state: that flag
    // is cleared by a skipped camera block and a Final Test's zombies and nothing in the held lesson scene sets it again (a lesson wait stuck forever).
    runner->camera.settled = true;
    CameraContext& x = runner->camera.ctx[runner->camera.activeCtx & 3];
    // measured against the original: the lesson screen sits 24 px lower than the plain (0, 3) camera of 0x49B9A0 gives
    x.pos[0] = 0; x.pos[1] = 3.16f; x.pos[2] = -40;
    x.target[0] = 0; x.target[1] = 3.16f; x.target[2] = 0;
    if (tutorial.fullScene) x.target[1] += 40.f * 100.f / focal;  // lesson 5's drill: the original's scene sits ~100 px lower (fitted by eye)
    ContextLookAngles(x, x.target, 0);
    BuildViews();
}

bool World::Impl::SpawnTutorial(Task& task, SpawnTask& spawn) {
    if (cfg.eventMode == 8 && getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d spawn record %08X type %X flags %X pos %.1f %.1f %.1f\n", frame, spawn.rec.addr, spawn.rec.type, spawn.rec.flags, spawn.rec.pos[0], spawn.rec.pos[1], spawn.rec.pos[2]);
    if (cfg.portTyping && typingReferenceActive && spawn.rec.type == 0x63 && cfg.eventMode == 8) {  // the "press Enter" pause (0x423E00 / 0x423E20)
        ++tutorial.pauseActors;
        task.data = std::make_unique<PauseTask>();
        task.fn = PauseActorFrame;
        return true;
    }
    if (!cfg.portTyping || !typingReferenceActive || spawn.rec.type != 0x6F || cfg.eventMode != 8) return false;
    auto data = std::make_unique<ControllerTask>();
    data->fn = 0x0049B6E0;
    data->kind = (front.cfgMenu.launch || getenv("TOD_CONFIG")) ? 6 : static_cast<int16_t>(spawn.rec.flags & 0xFFFF);
    task.data = std::move(data);
    task.fn = ControllerFrame;
    return true;
}

void World::Impl::LessonCommand(int id, int sub) {
    if (cfg.eventMode == 6 && cfg.portTyping && typingReferenceActive) { TrainingCommand(id, sub); return; }  // Training Mode (world_training.cpp)
    if (sub < 0) { tutorial.id = id; return; }  // operand != 0: the lesson id
    switch (sub) {
    case 1: tutorial.markerActive = true; tutorial.id = 0; tutorial.flagA = 0; tutorial.toggle = 0; tutorial.clearObjects = false; break;
    case 0: tutorial.markerActive = false; break;
    case 2: tutorial.flagA = 1; break;
    case 3: tutorial.toggle ^= 1; break;
    default: break;
    }
}

void World::Impl::LessonObjects(const std::vector<uint32_t>& records) {
    if (runner->skipping) return;  // 0x49ED90 creates nothing while the skip runs
    for (uint32_t record : records) {
        uint32_t w[6] = {};
        bool ok = true;
        for (int i = 0; i < 6; ++i) ok = ok && mem.Read(record + 4 * i, &w[i]);
        if (!ok) { Note("lesson object record unreadable"); continue; }
        auto* t = NewTask<LessonObjectTask>(LessonObjectFrame, 0x0049EA10);
        auto& o = *t;
        o.sprite = static_cast<int>(w[0]);
        if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "frame %d lesson object sprite %x at %.0f,%.0f life %d persist %u\n", frame, o.sprite, *reinterpret_cast<float*>(&w[1]), *reinterpret_cast<float*>(&w[2]), int(w[4]), w[5]);
        memcpy(&o.x, &w[1], 4); memcpy(&o.y, &w[2], 4); memcpy(&o.depth, &w[3], 4);
        o.life = static_cast<int>(w[4]) + 0x14;
        o.persist = w[5] != 0;
        o.model3d = w[0] == 0 && w[5] == 0;
    }
}

bool World::Impl::LessonResultDone(int) { return runner->skipping || frame >= tutorial.voiceUntil; }  // op 0x74: skipping, or the voice stream is idle (FUN_004b9380)  // the key practice actor (0x00A39E30[slot]) is not ported yet: only the Enter pause holds

int World::KeyIndexForChar(unsigned char c) {
    if (c == kIsoKeyChar) return kIsoIndex;
    if (c < 0x20 || c > 0x7E) return -1;
    return c == ' ' ? -1 : kKeyIndex[c - 0x20];
}

bool World::TutorialKeyboardActive() const { return impl_->frame - impl_->tutorial.litFrame <= 2; }

// The glowing keys by key-table index (see world.h). The model ids of kKeys0 are not all different (index 47 and 49 share one), so
// a lit id reports every index that has it.
std::vector<std::pair<int, float>> World::TutorialLitKeys() const {
    std::vector<std::pair<int, float>> out;
    if (!TutorialKeyboardActive()) return out;
    const auto& lit = impl_->tutorial.lit;
    for (const auto& [id, c] : lit) {
        const float level = std::max({c[0], c[1], c[2]});
        if (id == kIsoLitId) { out.push_back({kIsoIndex, level}); continue; }
        for (int i = 0; kKeys0[i]; ++i) if (kKeys0[i] == id) out.push_back({i, level});
    }
    std::sort(out.begin(), out.end());
    return out;
}

// The lesson pages are timed (op 0x42) to the English voice. A translated recording is usually longer (German about 1.3 to 1.5 times), so the next
// page's voice would cut the first one: a voice line that starts stretches the timed waits under it by (translated length / English length).
void World::Impl::NoteVoiceStart(uint32_t id) {
    const uint32_t plain = id & ~kTypingSoundFlag;
    const TypingReferenceSound* sound = typingReference.Sound(plain | kTypingSoundFlag);
    if (!sound) sound = typingReference.Sound(plain);
    tutorial.waitScale = 1.f; tutorial.waitScaleUntil = 0;
    if (!sound) return;
    int english = typingReference.SoundFrames(sound->path);
    if (english == 0) english = GameWavFrames(gameDir, sound->path);   // the bank has no payloads (format 6)
    const int own = VoiceFrames(*this, id);   // the translated recording's length when there is one
    tutorial.voiceUntil = frame + own;        // the voice stream is busy until then (op 0x74, the entry start of the lesson menu)
    if (const char* force = getenv("TOD_TUT_WAITSCALE")) {  // debug: stretch the waits under every voice line by this factor
        tutorial.waitScale = std::max(1.f, float(atof(force))); tutorial.waitScaleUntil = frame + int(float(english) * tutorial.waitScale);
    } else if (english > 0 && own > english) { tutorial.waitScale = float(own) / float(english); tutorial.waitScaleUntil = frame + own; }
    if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "voice %x at frame %d: %d frames (English %d), timed waits x%.2f\n", id, frame, own, english, tutorial.waitScale);
}
int World::Impl::TimedWaitFrames(int frames) {
    if (frames < 8 || tutorial.waitScale <= 1.f || this->frame >= tutorial.waitScaleUntil) return frames;   // one-frame waits are handshakes with the controller
    const int scaled = int(std::ceil(float(frames) * tutorial.waitScale));
    if (getenv("TOD_TUT_TRACE")) fprintf(stderr, "timed wait %d -> %d frames at frame %d\n", frames, scaled, this->frame);
    return scaled;
}

}  // namespace game
