#pragma once

// game::World - the native world runtime: one deterministic per-frame simulation of a stage, built from the ported
// subsystems (task system, CRT rand stream, event VM + camera director, props, enemies, demo auto-gun + hit system,
// rain / sky / billboard effects). See the old world note (removed) for the stage start, the frame order, what is ported and
// how it is verified (tests/world_test.cpp, frame by frame against a capture of the original).
//
// Frame model (Game_Frame 0x0049E220 -> Game_Update 0x0040E730 -> mode 5 0x00426800 -> 0x004606D0):
//   - StartStage() is the frame in which the mode's init calls Stage_Start 0x00460030: srand, Mem_Init, the stage
//     tasks are created by Task_InitRoot(0x00460710) (no task runs in that frame), rail reset, Stage_ResetState.
//   - Step() is one later frame: the resource queue is stepped, then every task runs once in creation order
//     (Task_RunFrom 0x004A7240), then Game_UpdateRank 0x004607B0 and the per-player timers, then Task_FreeDead.
//
// Renderer interface: after StartStage()/Step(), Draws() lists every model the original submits in that frame, in
// submission order, with its WORLD matrix (the engine draws world * view; Camera().view is that view), the pass-1
// draw mode in effect (0x004A79F0) and the draw path (alpha / alt model). Stage section objects are listed with
// cull = true (the original frustum-culls them per object, Stage_DrawSection 0x00401260; the renderer does that).
// Hud() carries the 2D-relevant state (letterbox, aim, shots); sprites themselves are drawn by the port's sprite code.
//
// Game mode 6 (a game started from the title, the old gameplay note (removed)): StartStage() with cfg.gameMode = 6 is mode 6
// sub-state 0 (0x0045FEF0 -> Stage_Start); SetInput() feeds the players' guns before each Step(); the players join from
// cfg.playerState (0 = start pressed); Step() runs sub-states 2 (play), 3 / 4 (continue countdown) and stops at the
// switch to game mode 7 (game over), or with cfg.gameOver runs the game-over screen to the title (mode 3). Two players,
// joining / continuing / pausing with start and the game over: the old twoplayer note (removed).

#include <array>
#include "game/dmath.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/anim.h"          // Mat4
#include "game/menu_scroll.h"
#include "game/stage_results.h"
#include "game/typing_mode.h"
#include "game/event_runner.h"  // EventRunner::Exec
#include "game/sprite.h"        // SpriteDef

namespace game {
class TypingDrillController;
struct TypingDrillResult;
struct TypingDrillGameState;

// The light a submission is drawn with (renderer state, no game logic): Mdl_Submit 0x004A7E50 snapshots the light
// globals 0x007E7998.. (colour, intensity, direction; set by 0x004AA0A0 / 0x004AA070 / 0x004AA0E0) and builds the D3D
// light from them (0x004AA120); alternative-model submits (key bit 0x04000000, 0x004AA500) use the light table instead
// (0x004AA8B0, World::Lights().table).
struct WorldLight {
    bool table = false;       // light table 0x004AA8B0 (alt draws) instead of the single directional light
    float color[3] = { 1.0f, 1.0f, 1.0f };  // 0x007E7998.. (0x004AA0A0)
    float intensity = 0.7f;                 // 0x007E79A4 (0x004AA070)
    // direction toward the light = (0, 0, 1) * Rx(pitch) * Ry(yaw) in world space (0x0040E0B0 then 0x004AA0E0 with
    // the view of the camera context; the renderer works in world space)
    int pitch = 0, yaw = 0;
};

// Edits the original makes to a model's data in memory before drawing it (the global model, so they persist until
// the next edit): the bat / leech skeleton draw 0x0040F960 moves the seam vertices of each body segment onto the
// neighbouring segment and sets the diffuse colour of every material. Applied by the renderer to a copy of the model.
struct ModelEdit {
    struct Vertex {
        int index = 0;      // k-th inline 32-byte vertex record of the model (file order; references follow it)
        float pos[3] = {};  // new model-space position (x has its inline flag bit 0 set, as the original writes it)
    };
    std::vector<Vertex> vertices;
    float diffuse = -1.0f;  // >= 0: material words 12..14 (diffuse R, G, B) of every material = this value
    bool diffuseRgb = false;
    float diffuseScale = 1.0f;  // multiplies each material's own diffuse RGB (brightens a model without touching its textures)
    float color[3] = {1, 1, 1}; // 0x004885C0: authored per-channel material tint (typing posters / glyphs).
    // 0x0040F960 seam-normal cache: normal x of inline vertex `index` = the bits of normal z of inline vertex
    // `srcIndex` of model `srcModel` (as loaded from the file), | 1 (the code writes all three cached components to x)
    struct NormalX {
        int index = 0;
        int srcModel = 0;
        int srcIndex = 0;
    };
    std::vector<NormalX> normalX;
    // 0x004759C0(angle) (book page 0x7EE of the boss name cards): z of every inline vertex (flag bit 0 of x set) =
    // 4.8e-5 - game::dm::sin(angle) * 4 * game::dm::sin(ftol(x * 2058.112)) (angles in 1/65536 turns); INT_MIN: none
    int pageBend = INT32_MIN;
    // uv of inline vertex `index` (the stored words: v carries the flag bit 0 like the original writes it); the water
    // surfaces of komono kind 1 (0x0046E3A0) move them every frame
    struct Uv {
        int index = 0;
        float uv[2] = {};
    };
    std::vector<Uv> uvs;
    uint32_t tspOr = 0;  // OR-ed into every material's TSP word (0x0046E3A0: 0x2000, bilinear filtering)
    float alpha = -1.0f; // >= 0: material word 11 (0x004659D0: car glass reflection opacity)
    bool clearSpecular = false; // PC4AEB40: material exponent word9 becomes zero for authored typing UI models.
};

// One model submission.
struct WorldDraw {
    int model = 0;            // global model id (0x00418560 / 0x004185A0 / 0x004185E0 argument)
    Mat4 world;               // world matrix (row vectors); model-view = world * Camera().view
    bool viewSpace = false;   // true: `world` is already the model-view matrix (letterbox bars, hit sparks)
    uint32_t task = 0;        // serial of the task that submitted it (the capture's "^serial")
    uint32_t fn = 0;          // original task function of that task
    uint8_t drawMode = 8;     // pass-1 mode 0x004A79F0 in effect: 8 normal, 7 stage priority, 0xD shadow, 0xE effect
    float alpha = -1.0f;      // >= 0: translucent path 0x004185A0 with this factor (rain 0.5, fading enemies)
    bool alt = false;         // 0x004185E0 (Mdl_SelectAlt) instead of 0x00418560
    bool cull = false;        // stage section object: frustum-culled by the renderer (0x00401260 culls per object)
    int node = -1;            // skeleton node index for skeleton draws (enemies), else -1
    // Skinned enemy attachment (0x00419520 / 0x00419980): the model's vertex groups are moved by these node world
    // matrices relative to `world` (the base node) before drawing; the renderer applies the deformation.
    int skinCount = 0;
    Mat4 skin[4];
    // >= 0: models 0x1731..0x1734 carry the vertex wave of the decoration 0x0046DAB0 with this phase (game::DecorWave;
    // the original edits the loaded model, so every draw of the frame shows the frame's last edit)
    int wavePhase = -1;
    // != 0: meshes (bit i = mesh i of the model) that the original culls by setting the material sphere centre y to -1 (the TOD title's
    // TYPE OR DIE letters, Todus 0x497080)
    uint32_t meshHide = 0;
    bool noMips = false;      // no mipmaps (level zero only, as the original's D3D textures): the TOD menu drum's edge-on labels
    bool forceLinear = false; // bilinear sampling whatever the material says (the TOD title zombie)
    bool hudLayer = false;    // composited with the HUD sprites after the scene, in submission order (the lesson's hands over the key patches)
    bool noMeshCull = false;  // the TOD title zombie is close to the near plane: its meshes are never culled
    // >= 0: the sky panel uv scroll 0x00413560 (types 8 / 10 / 11) has run this many times on the loaded model: every
    // inline vertex v -= 0.005 per run (+3 on the run after one reached <= -2.995), stored with bit 0 set
    int uvScroll = -1;
    WorldLight light;         // the light in effect at the submission
    // 0x00418660 -> 0x004AA400 ran right before: the uv of the inline vertices of the strips with ctrl 0x100 were
    // rewritten in memory from the model-view normals (sphere map: u = (1 - nx) / 2, v = (ny + 1) / 2)
    bool envMap = false;
    // Rendering correction for scaled fish/leech bodies: keep specular highlight width
    // independent of the inverse-transpose normal's length (legacy PC artifact).
    bool unitSpecular = false;
    // Tall car-smoke sheets must blend far to near without moving unrelated world/HUD draws.
    bool sortBackToFront = false;
    // The model's strip control words have bit 0 flipped in memory (cull mode CW <-> CCW): a model of list 0x0057A280
    // (the sky domes 6048 / 6049 / 6307 / 6309) loaded on its own (op 0x50: Res_LoadModel 0x00418B68 -> 0x00419270;
    // a pol-file load does not flip). Where the world does not track the slots, a listed model counts as flipped.
    bool cullFlip = false;
    std::shared_ptr<const ModelEdit> edit;  // the model's in-memory edits at submission time (nullptr: none)
};

class ExeImage;
// Model ids of list 0x0057A280 (s16, -1 ends): Res_LoadModel's single load flips their cull bits (0x00419270) and
// turns their fog off (0x00419300, TSP | 0x800000; the four listed skies have it off in the file already).
bool CullFlipModel(const ExeImage& exe, int model);

// Frame-level render state of the world (no game logic): the environment (fog, scene light) and the light table.
struct WorldLights {
    bool valid = false;       // the world filled it (after StartStage / Step / Boot)
    bool fogOn = false;       // fog applies (materials with FOGENABLE)
    int fogColor[3] = { 0, 0, 0 };          // env block 0 +0x24.. (FOGCOLOR, 0x0040D5B0)
    float fogStart = 0, fogEnd = 0;         // FOGSTART / FOGEND (0x004ABDF0 on env +0x30 / +0x34)
    // Light table (0x004AA8B0, filled every frame by the task 0x00480970 when 0x009A2BB4 != 0): AMBIENT from
    // 0x009C71D4.. (0x004AA720; 0x0057A28C = 0.5 when the task does not set it) and the enabled slots of
    // 0x009A1A20 (D3DLIGHT7, world space; the engine moves them to view space with the frame's view, 0x004AA780).
    float tableAmbient[3] = { 0.5f, 0.5f, 0.5f };
    struct Light {
        int type = 1;                    // D3DLIGHTTYPE: 1 point, 2 spot, 3 directional
        float diffuse[3] = { 1, 1, 1 };
        float pos[3] = {}, dir[3] = { 0, 0, 1 };
        float range = 0, falloff = 1, att[3] = { 1, 0, 0 }, theta = 0, phi = 0;
    };
    std::vector<Light> table;
};

// The active camera context (0x009A6000 + 0x009C6F00 * 0x1A4) after the camera task.
struct WorldCamera {
    int ctx = 0;                    // 0x009C6F00
    float pos[3] = {};              // +0xC0
    int pitch = 0, yaw = 0, roll = 0;  // +0xCC / +0xD0 / +0xD4
    Mat4 view = Mat4::Identity();   // +0x00
    Mat4 inverse = Mat4::Identity();  // +0x40 (camera matrix)
    float playerPos[3] = {};        // 0x009C71E0 players' position (rail step / gameplay camera start; two players
                                    // in camera sub-mode 1/1: the midpoint of the two bodies, 0x0040C9C0)
    int playerPitch = 0, playerYaw = 0, playerRoll = 0;  // 0x009C71EC / 0x009C71F0 / 0x009C71F4
};

// One event-op handler call (the capture's E line).
struct WorldEventOp {
    int frame;
    uint32_t opcode, addr;
};

// Accepted gameplay events for local hardware feedback. Reset at every Step;
// presentation telemetry only, excluded from deterministic state/checkpoints.
struct WorldFeedback {
    bool shot[2] = {};
    bool damage[2] = {};
};

struct WorldHud {
    // Menu panels and text of the front-end pages drawn with the panel renderer (640 x 480 logical coordinates).
    struct MenuPanel { float left, top, right, bottom; uint32_t color; };
    std::vector<MenuPanel> menuPanels;
    struct MenuText { float x, y; std::string text; float scale; uint32_t color; };
    std::vector<MenuText> menuText;
    // TOD tutorial, non-US keyboard: a key cap or lesson key drawn over the US art (640 x 480 logical coordinates, x/y = centre,
    // h = glyph height). bgW > 0: a plain rectangle (bg colour) is drawn first to hide the US label underneath.
    struct KeyLabel { float x, y, h; uint32_t glyph; uint32_t color; float bgW, bgH; uint32_t bg; };
    std::vector<KeyLabel> keyLabels;
    bool keyLabelsUnderModels = false;  // the Home Position hands (translucent models) are drawn over the key patches: they sort before the models
    // Atlas glyphs of a language drawn as rendered glyphs (typing_language.h TypingGlyphAtlas), 640x480 screen px:
    // the word posters' text. x, y = top-left of the glyph box, w, h its size; color = ARGB tint.
    struct GlyphDraw { int glyph; float x, y, w, h; uint32_t color; bool names = false, overlay = false, ui = false, front = false; };  // names: a glyph of the name atlas (typing_names.h); overlay: of the language's letter-overlay atlas
    std::vector<GlyphDraw> glyphs;
    // Plain filled rectangles in 640x480 screen px (Configuration Mode's boxes and bars); color = ARGB. Drawn behind the glyphs.
    struct RectDraw { float x0, y0, x1, y1; uint32_t color; };
    std::vector<RectDraw> rects;
    // Pictures from <language dir>/flags/NAME.png (the Configuration Mode film strip), 640x480 screen px; color = ARGB tint.
    struct IconDraw { std::string name; float x, y, w, h; uint32_t color; float depth = 0; };   // depth 0: over every sprite and glyph; else a sprite depth (a later icon draws over an earlier one)
    std::vector<IconDraw> icons;
    std::vector<MenuScrollHint> menuScrollHints;
    bool rankingBook = false;  // the Rankings screen shows one of the original's book pages (its lettering is authored for the .5 near plane)
    int menuPage = -1;  // -1 off; front-end page drawn with menu panels: 9 Extras, 12 Drill (0 = the original menu)
    int menuRow = 0;
    bool typingHome = false;
    bool todFront = false;  // WorldConfig::portTodFront: the original TOD title / menu is drawn by the classic path
    int letterbox = 0;        // 0x009CA0F4 after the letterbox task (2 open; 1 opening; 4 bars)
    bool canShoot = false;    // 0x009C8E00 (letterbox open: shots count, ammo / reload HUD shown)
    int letterboxCounter = 0; // letterbox task +0x50 (0..40 while opening / closing)
    int gameMode = 5;         // 0x009C8E98: 5 attract demo, 6 game, 7 game over (World stops there)
    int subState = 0;         // 0x009C90A4 (mode 6: 2 playing, 3/4 continue countdown of the whole game)
    int continueTimer = 0;    // 0x009A2BB8 (mode 6 sub-state 4): 0x9FFF -> 0 by 0x2D per frame; digit = value >> 12
    int continueShown = -1;   // the CONTINUE screen task 0x00460530 ran this frame: 0x009A2BB8 as it drew it (before the
                              // -0x2D; hud.h ContinueScreen); -1: not drawn (0x009A2BB8 keeps its value after a continue)
    int rank = 0;             // 0x009C8E96 (0..15)
    int shake = 0;            // 0x009CA0E4 vertical view offset after a hit (Player_HitShake 0x00415270)
    bool skippable = false;   // 0x009A2D7C: the running cutscene can be skipped (reload / off-screen shot)
    bool typingCanSkip = false;
    bool skipping = false;    // 0x009A2D74
    uint32_t frameCounter = 0;  // 0x009A32A0 (the HUD animates the life torches with it: 0x004174A0)
    uint32_t flags5900 = 3;     // 0x009A5900 (bit 0: no cutscene, players join at once; bit 1: credit lines / join)
    // ---- two players / continue / game over (the old twoplayer note (removed)) ----
    bool paused = false;      // 0x009A1A00: start pressed by a playing player (0x0040E500); no task ran this frame.
                              // The original draws a dark overlay (model 0x93E, alpha 0.5) and "PAUSE" 0x8E7 / 0x8E8
    bool typingPauseScreen = false;  // port only: the typing build's own pause screen is drawn (no "PAUSE" label)
    int pausePlayer = 0;      // 0x007C1792: who paused (sprite 0x8E7 at x 160 for P1, 0x8E8 at x 480 for P2, y 240)
    StageResults stageResults;
    int credits = 0;          // 0x009C8E60 (shared credits; a join / continue without free play takes coinsStart /
                              // coinsContinue, 0x00406E10)
    int gameOverTimer = 0;    // 0x009CA0F8 in game mode 7 (counts down; sub-state 1: 200 frames, sub-state 3: 180)
    // 2D sprites the world's own tasks submit this frame (game mode 7: the "GAME OVER" letters 0x43A..0x43D of the
    // sprite-effect tasks 0x00499CE0, drawn by 0x00499F00 = hud.h SpriteFx::Def), in submission order. x / y: screen
    // pixels (640x480) as the original passes them.
    struct Effect {
        int sprite = 0;
        float x = 0, y = 0;
        float sx = 1.0f, sy = 1.0f;
        float alpha = 1.0f;
    };
    std::vector<Effect> effects;
    // Other 2D sprites world tasks submitted this frame (Spr_DrawSimple 0x0041C6D0 / Spr_Draw 0x0041C630 / the retained
    // list 0x0041C760, flags | 0x700), in submission order: boss health bar, boss name card, stage-clear screen.
    std::vector<SpriteDef> sprites;
    // Texture-file states 0x009C7328 (index = file, 4 = loaded) where the world tracks them (game modes 5 / 6 / 10 / 11);
    // empty elsewhere (every file counts as loaded). Spr_Draw 0x0041C630 skips a sprite whose file is not loaded.
    std::vector<uint8_t> texFiles;
    // Pol files (index into 0x004D0EF4) whose load the resource queue processed this frame: a whole file (op 0x52) or
    // one of its models (op 0x50, Res_LoadModel). The model textures live in the texture file of the same name; the port
    // decodes an asset pack's versions of them ahead of the first draw (play.cpp, AssetStore::PrefetchPolFile).
    std::vector<int> polFileLoads;
    // Subtitles of the live voice-line tasks 0x00435AA0 after this frame's update, in task order: {group (voice line
    // 0x0058B6B8), line (+0x38)}; the HUD draws them (game::SubtitleSprites).
    struct SubtitleLine {
        int group = 0, line = 0;
    };
    std::vector<SubtitleLine> subtitles;
    // The stage title card task (actor 0x60, 0x004342E0) ran this frame: its serial (a new serial starts a new card)
    // and the chapter (0x009A1A08); the HUD draws it (game::ChapterCard, 0x00436AD0). titleSerial 0: none.
    uint32_t titleSerial = 0;
    int titleChapter = 0;
    // Port tooling (ctl `state`): stage table (WorldConfig::eventMode), section 0x009A2224 and the rail tick 0x009C70AC.
    int stage = 0, section = 0, railTick = 0;
    // ctl `state` "stall": why the event script may not advance (script pc, lives, live enemies, camera settled/state, lock-on slots)
    int dbgScript = 0, dbgLiveEnemies = 0, dbgAttackers = 0, dbgCountA0E8 = 0, dbgPlayers = 0, dbgShake = 0, dbgRunning = 0;
    int dbgSettled = 0, dbgAimedOnce = 0, dbgCamState = 0, dbgCamStyle = 0, dbgCamMode = 0, dbgSlotMask = 0, dbgTicksRemaining = 0, dbgLives[2] = {};
    std::string dbgCiv;  // ctl `state` "civ": every civilian task (script block, wait flags, delay, wait path/time)
    int pickupSerial = 0, pickupItem = 0;  // item pickups in Typing Original/Arcade: counter and last item id (ctl `state`)
    // ---- front end (World::Boot; the old frontend note (removed)) ----
    int modeFrames = 0;       // 0x009A5C44: frames since the game mode's init (PRESS START needs > 3)
    uint32_t bootFrames = 0;  // 0x009A5C40: frames since boot (Game_UpdateInput); the PRESS START blink counter
                              // 0x005A4D44 follows it (0x004067D0) except while paused
    int demoIndex = 0;        // 0x009A3400: next attract demo (table 0x00589828)
    int menuCursor = 0;       // 0x009A2226: mode-select entry (0 arcade, 1 original, 2 training, 3 boss, 4 ranking,
                              // 5 option, 6 network, 7 exit)
    int gameType = 0;         // 0x009CA08C
    struct Player {
        int shots = 0;        // shots fired (+0x24)
        int state = 9;        // +0x02: 0 joining, 5 playing, 4 continue countdown, 6 out, 9 not joined
        int lives = 0;        // +0x06 (torches)
        int livesShown = 0;   // +0x08 (copied from +0x06 after the HUD draw)
        int score = 0;        // +0x0C
        int hits = 0;         // +0x26
        int continueTimer = 0;  // +0x68 (state 4: 0x9FFF -> 0 by 0x2D per frame; digit = value >> 12)
        int continueShown = -1; // per-player CONTINUE drawn this frame (0x00414280 -> 0x00416880 / 0x004168C0; not
                                // while the whole-game CONTINUE screen is up): +0x68 as drawn (hud.h ContinuePlayer); -1 none
        int hitTimer = 0;     // 0x009C8E08[p]: invulnerability after a hit / at the start (90 frames)
    } player[2];
};

// Per-player device input of one frame, as the port input layer writes it (Input_Poll 0x0040D590 / Game_UpdateInput):
// the device buttons and the typing keys. (There is no gun: the HOTD2 aim fields are gone.)
struct WorldInput {
    uint32_t held = 0, pressed = 0;  // device buttons (2 reload, 4 trigger, 8 start): device record +8 / +0x10
    std::string typingText;   // Ordered physical-key characters, applied with this simulation frame.
    bool typingCancel = false;
    uint8_t typingItems = 0;  // F1..F4 edges.
    std::string pauseKeys;    // network game: the pause screen's keys (World::PauseKey codes, or typed ASCII) of the player who paused, applied with this frame
    uint8_t typingMods = 0;   // physical Shift keys held: 0x02 left, 0x20 right (Todus 0x453EE0; the lesson's Shift pages tell the two apart)
    std::array<uint8_t, 32> typingHeld = {};  // every physical key held (bit n = USB usage n): the tutorial laptop lights them; a view of the keyboard only, not part of the network frame
};

// State a stage inherits from the previous one when it starts in the middle of a game (game mode 6 sub-state 1,
// 0x0045FFF0 -> Stage_Start 0x00460030): the globals Stage_Start / Stage_ResetState do not reset. Filled by a caller
// that starts the world at a later stage (world_test --stage-start reads it from the capture's last frame before the
// stage start); the old stage2 note (removed) lists what is carried and how it was verified. Applied by world_st2.cpp.
struct WorldCarry {
    bool valid = false;
    struct Player {           // player struct 0x009A5C60 / 0x009A5D90 before the stage start
        int state = 9;        // +0x02 (0x0045FFF0: 5 -> 2, the task starts at row 2 = 0x00413E40)
        int lives = 0, livesShown = 0;  // +0x06 / +0x08
        int score = 0;        // +0x0C
        int credit[4] = {};   // +0x2C..+0x38 credit snapshot
        int nextState = 0;    // +0x48
        uint32_t flags12C = 0;  // +0x12C
        // kept through the Stage_Start frame (the row-2 init 0x00414770 resets them one frame later)
        int outTimer = 0;     // +0x28
        int contTimer = 0;    // +0x68
        int hitTimer = -1;    // 0x009C8E08[p] (-1: not known)
    } player[2];
    int rank = 0;             // 0x009C8E96 (rank init 0x00460770 only runs in sub-state 0)
    int rankTimer = 1;        // 0x009C8A7C
    bool rankTimerOn = true;  // 0x009A2C30
    int players = 0;          // 0x009C8E80 (player rows 0 / 3 count it; row 2 does not)
    int rankPrevPlayers = 0;  // 0x009C8E82
    int route = 0;            // 0x009C8E84
    bool haveFlags5900 = false;
    uint32_t flags5900 = 3;   // 0x009A5900
    bool haveKomono40 = false;
    uint8_t komono40[12] = {};      // 0x007DCDB8: komono-40 variant-1 pieces not yet broken (0x00463680 at the game start)
    // civilians (stage 6: actor 0x64 compares the rescues with the civilians met; the ending lists the rescues)
    bool haveCivilians = false;
    int rescueTotal = 0, civTotal = 0;  // 0x009CA0EC / 0x009A21BA
    int16_t rescueCount[10] = {};      // 0x009C89C0
    int16_t rescueKinds[10][10] = {};  // 0x009C8EC0
    int16_t civCount[10] = {};         // 0x009C9100
};

// Network play (src/net, docs/NETWORK.md): the rules both machines must share, and what the Network screen needs from the host program,
// which owns the session. The world never touches sockets.
struct WorldNetSettings {
    int difficulty = 2, lives = 3, continues = 5, wordSize = 0;   // Options > Difficulty / Life / Continue / Word Size as saved (continues 0 = Free Play)
};
class WorldNetwork {
public:
    enum class State { Idle, Connecting, Review, Ready, Failed };   // Review: the host's word lists would replace the player's own; the screen asks, then Accept()
    virtual ~WorldNetwork() = default;
    virtual bool Host(const WorldNetSettings& mine) = 0;   // Create Session: wait for one other player
    virtual bool Join(const std::string& address) = 0;     // Join Session: the text typed on INPUT IP ADDRESS
    // Join Session first looks for hosts on the local network. Search() starts it (false: cannot search), SearchPoll() runs every frame
    // until it returns true, with the addresses found (Join() syntax, the host's own port when it is not the default).
    virtual bool Search() { return false; }
    // false: joining needs no typed address (the browser build: the page swaps connection codes), the screen goes to PLEASE WAIT at once
    virtual bool NeedsAddress() const { return true; }
    virtual bool SearchPoll(std::vector<std::string>& hosts) { hosts.clear(); return true; }
    virtual void SearchCancel() {}
    virtual State Poll() = 0;                              // every frame while the screen waits
    virtual void Cancel() = 0;                             // leave without playing
    virtual bool Accept() = 0;                             // after Review: use the host's word lists and go on
};

struct WorldConfig {
    int eventMode = 0;        // 0x009A1A08: stage table (0 = st1evtbl.bin)
    int scene = 4;            // 0x009A2BC0
    int gameMode = 5;         // 0x009C8E98 (5 = attract demo, 6 = game started from the title)
    int demoIndex = 0;        // 0x009A3400
    int difficulty = 2;       // 0x009C8E94 (the demo forces index 2 where it matters)
    uint32_t firstSerial = 0x10000;  // task serial counter 0x00598AA8 when the stage starts (history-dependent)
    int startFrame = 0;       // frame number of the StartStage frame (labels only)
    int resourceStepsPerFrame = 10;  // Game_Frame 0x0049E220 steps the resource queue 5 or 10 times per frame
    // ---- game mode 6 ----
    uint32_t seedCounter = 0; // 0x009A32A0 during the StartStage frame (Game_SeedRandom 0x004157D0 seeds with it;
                              // it counts game frames since boot, so it is history-dependent like the serial)
    int playerState[2] = { 9, 9 };  // 0x009A5C62 / 0x009A5D92 before the start (0 = start pressed, 9 = not joined)
    int livesSetting = 3;     // 0x009A34C4 (Hod2.ini lives)
    bool freePlay = true;     // 0x009C8E70 == 1 (continues need no credit)
    int credits = 0;          // 0x009C8E60
    int coinsStart = 1, coinsContinue = 1;  // 0x009C8E78 / 0x009C8E7C
    // false (default, the old behaviour): Step() stops at the switch to game mode 7. true: Step() also runs the
    // game-over screen (mode 7, 0x00460960: "GAME OVER", the map of the route played) until the switch to the title
    // (GameMode() == 3); Step() does nothing after that.
    bool gameOver = false;
    // valid: a later stage of a game (mode 6 sub-state 1) instead of the game start (sub-state 0)
    WorldCarry carry;
    // ---- front end (World::Boot; the old frontend note (removed)) ----
    // 0x009C9F25: the credits the mode select gives a game (0x00496B70 -> 0x00406F60: setting + 1 credits; -1 = free
    // play, 0x00407000). Hod2.ini; play.exe uses free play. The 2p captures fit 5 (6 credits, one taken by the start).
    int creditSetting = -1;
    // Sky_Create 0x004134D0 leaves the sky task's yaw (+0x48) uninitialised; the title starts from leftover memory. The
    // first title of a boot: 180687044 (+ 12 per frame from its first task frame) reproduces the captured title frames
    // (HYPOTHESIS, scenes/title_cam29.scene); later titles reuse it (their leftover differs: not modelled).
    int titleSkyYaw = 180687044;
    // The same leftover in story mode 10 (root 0x0041FAB0), whose sky stays type 0 for its first 200 frames: both
    // story-mode-10 runs of the attract capture fit 683979520 (0x28C4B300; any value with the same float-rounded angles
    // fits as well: the angle 0x004A9AE0 rounds to 2^-7 rad there, one step every 6..7 frames)
    int storySkyYaw = 683979520;
    // ---- game types / menu modes (the old modes note (removed)) ----
    int gameType = 0;              // 0x009CA08C for StartStage (0 arcade, 1 original, 2 training, 3 boss); the front end sets it
    std::string saveDir;           // directory with the original's save files (read only; "" = the game directory)
    std::string savePath;          // the port's own save file ("" = nothing is written; it is read first when present)
    bool applySaveSettings = false;  // Boot: lives / difficulty / credits from the save (0x0040AB50), as the original
    // Test setup: bytes written into the loaded save block (original addresses 0x009C9120..) before Boot copies it out;
    // the counterpart of the capture hook's TOD_POKE (e.g. training grades 0x009C9F29)
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> savePatch;
    // Port only (play.exe): behaviour the original lacks, off in the exactness tests: a back button (the selects' back
    // mask 0x00589170: reload / Backspace) on the original-mode item select, back to the mode select; the boot logos (SEGA, Empire) each skipped by a trigger / reload / start press
    // (world_front.cpp BootFrame).
    bool portFeatures = false;
    bool portTyping = false;  // native typing campaign; isolated from gun-mode records
    bool portNetwork = false;           // a network game (lock-step with a remote player in slot 1 / 0): both slots seat themselves, the rules come from netSettings
    WorldNetSettings netSettings;       // the host's rules, applied when the Arcade entry loads the saved options
    int vsCpuOpponent = -1;   // VS CPU mode (spec docs/tod-parity/vscpu): 0..4 = the computer plays slot 1 as that opponent, -1 = off
    bool typingOriginal = true;
    TypingRulesOptions typingOptions;
    bool portStartTypingHome = false; // Boot into the Typing of the Dead home menu instead of the House of the Dead 2 one.
    // The Typing of the Dead front end of the original game (docs/tod-parity/menu): TOD title scene and logo, night-street
    // menu with the 3D mode carousel. Needs typing_reference.bank; implies portStartTypingHome.
    bool portTodFront = false;
    int portDrillExercise = -1;  // --drill N: start this Drill exercise (controller order 0..12) as soon as the Drill page is up, locked or not; -1 = show the selection
    int portArcadeChapter = -1;  // --arcade [N]: skip the Mode Select (Story) and, with N, the Chapter Select too (chapter index 0..5, locked or not); -1 = off
    bool portTrainingStart = false;   // --training: the Mode Select confirms Training Mode (stage 6) at once
    bool portSkipModeSelect = false;  // --arcade: the Mode Select confirms Story at once
    int portBossEntry = -1;  // --boss N: the boss select confirms this carousel entry (0..9) at once, locked or not; -1 = show the select
    int portTodMenuEntry = -1;  // --drill etc.: confirm this TOD menu entry (drum index) the first time the menu runs; -1 = wait for the player
    bool portStageResults = false;  // chapter totals and a skippable results page; off in original-exactness tests
};

// Save-backed gameplay controls exposed to the port's unified Options tabs. Lives are the visible 1..5 value;
// credits == 0 means Unlimited (the native Free Play encoding). Availability is output-only metadata.
struct PortGameOptions {
    int difficulty = 2;
    int lives = 3;
    int credits = 5;
    int crosshair[2] = {0, 0};
    bool freePlayUnlocked = false;  // Unlimited is always available in port settings
    bool editable = false;
    bool typing = false;
    uint32_t livesMask = 0x3E;   // allowed values; metadata, not caller permissions
    uint32_t creditsMask = 0x3FE;
};

struct PortTypingPrompt : TypingPrompt {
    float x = 320, y = 240;  // projected 640x480 game coordinates
    bool waiting = false;  // a completed phrase awaits the boss's next valid opening
    bool civilian = false;  // the target is a citizen: completing its word is a mistake (Reflex 2 ends on it); the debug auto typer skips it
    bool quizAnswer = false, quizCorrect = false;  // an answer of the Hydra quiz, and the right one (debug auto typer: TOD_AUTOTYPE answers quizzes correctly)
};

class World {
public:
    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Loads the Tod_e.exe tables, comevtbl.bin + the stage event table, camera files (game directory layout).
    bool Load(const std::string& gameDir, int eventMode = 0, std::string* error = nullptr);

    // Load the requested stage's event/section tables, then run the Stage_Start frame. Safe after
    // Boot/title/lobby use too: those modes replace the section tables. False if the stage data is missing.
    bool StartStage(const WorldConfig& cfg, std::string* error = nullptr);
    void Step();                              // one following frame
    // The whole game from boot (the old frontend note (removed)): frame 0 of Game_Frame in game mode 16 (boot logos). Every
    // following Step() is one Game_Update 0x0040E730 for whatever mode the game is in: boot logos -> title (3) ->
    // how-to-play (9) -> attract demo (5) -> story sequences (11, 10) -> title ..., START -> mode select (4) -> game (6)
    // -> game over (7) -> title. Input comes from SetInput in every mode (buttons; mode 5 ignores the guns).
    void Boot(const WorldConfig& cfg);
    bool StartTypingAttract(int demoIndex, std::string* error = nullptr);
    bool StartTypingDrill(int exercise,const TypingDrillController& profile,uint32_t seed,std::string* error=nullptr,
                          const TypingRulesOptions* options=nullptr);
    const TypingDrillGameState& TypingDrillGame() const;
    TypingDrillResult TypingDrillOutcome() const;
    const std::array<uint16_t,256>& TypingDrillKeyWeights() const;
    bool PortTypingDrillPlaying() const;
    void PauseTypingDrill();
    void ReturnToTypingDrillMenu();
    // The typing build's pause screen (world_typing_pause.cpp): Resume / Exit to main menu, with a confirmation.
    // The host opens it with F10 (the start bit) and, while PortTypingPaused(), forwards its keys here.
    enum PauseKey { kPauseUp = 1, kPauseDown, kPauseConfirm, kPauseEscape, kPauseF10 };
    bool PortTypingPaused() const;        // a typing activity (the drill included) is paused and shows the screen
    void PortPauseKey(int key);           // a PauseKey, or a typed character (>= 32; a space selects unless a label is being typed)
    bool PortPauseReturnRequested();      // true once after the player confirmed "Exit to main menu"
    // The mode select's EXIT entry was confirmed (0x0049E930: the original quits).
    bool QuitRequested() const;
    // play.exe's pause menu "Return to Main Menu" (no counterpart in the original, which leaves a game only through the
    // game over): lifts the pause and commits game mode 3 (the title, Mode_Next 0x0040E960's target from mode 6) right
    // away, as ForceMode does; the next Step() runs the title's init frame. A world without the front end (StartStage)
    // only gets the mode switch. The caller stops the sounds (Snd_StopAll 0x0041D350) itself.
    void RequestTitle();
    // These touch only gameplay preference bytes in the existing save; scores, unlocks and device calibration stay
    // intact. Edits are available in idle local front-end menus, and apply to the next game. False = blocked/invalid.
    PortGameOptions GetPortGameOptions() const;
    bool SetPortGameOptions(const PortGameOptions& options);
    bool ResetPortGameOptions();
    bool PortTypingActive() const;
    // The boss / scene / item select is on screen (stage flags 0x18, as those tasks set them): the host treats Escape / Backspace as Back there, not as gameplay keys.
    bool PortSelectScreenActive() const;
    // The TOD tutorial (event mode 8) is running: its keys are read by physical position, not through the typing keyboard setting.
    bool PortTutorialActive() const;
    bool PortTutorialFreeWords() const;  // lesson 5's free-words drill: the full-screen arcade scene, whose zombies take words from the normal typing engine (typed like the arcade, not by key position)
    bool PortTutorialIsoKey() const;  // the tutorial's keyboard has the extra ISO key (key_layout.h kIsoKeyChar)
    // Configuration Mode's import / export asks the host for a file dialog: `serial` changes for every new request, kind 1 = open a file,
    // 2 = save a file, 0 = none pending. The host answers once with the result (status 0 chosen + path, 1 cancelled, 2 no dialog available).
    struct ConfigDialogRequest { int serial = 0, kind = 0; std::string location; };
    ConfigDialogRequest ConfigDialogPending() const;
    void ConfigFileDialogResult(int status, const std::string& path);
    // The physical layout the tutorial draws (game::KeyLayout as int; the host detects the OS layout).
    void SetKeyLayout(int layout);
    // The TOD front end's attract demo (game mode 6 started by the idle loop): the host types for the player.
    bool TodDemoActive() const;
    void TodDemoAbort();  // a key ends the demo: back to the title
    bool PortTypingNameActive() const;
    // Debug auto typer: which name dialog is up. 0 none, 1 editing the name, 2 "Is this name OK?" with No selected, 3 with Yes selected.
    int PortTypingNameStage() const;
    int PortTypingDrillPage() const;
    int PortTypingCoinPage() const;   // the Original mode's coin screen (1: the five coins, Enter goes on) or its unlock scroll (2); 0 elsewhere
    bool PortConfigEditorEntryView() const;   // ... and shows one entry (the Delete / Reset hot keys count there, also for input-method languages)
    bool PortConfigEditorActive() const;   // Configuration Mode's editor runs: Home / End / Page Up / Page Down are forwarded as typed control codes 1-4
    // TOD front end, Options > "Keyboard setup": the world draws the screen and takes the menu keys, the host reads the keyboards, keeps the
    // settings and detects the layout. Each frame the host pushes what to show (SetKeyboardSetupView) and answers the requests the screen made
    // (TakeKeyboardSetupRequest). While KeyboardSetupWaiting the screen waits for a key press on the keyboard of that player: the host reads it.
    struct KeyboardSetupView {
        std::string keyboard[2];   // OS name of the keyboard assigned to each player, "" = none yet
        std::string layout[2];     // the layout chosen for each player (a key_layout.h code), "" = detected automatically
        int autoLayout = 0;        // the KeyLayout the host detects for the attached keyboards
        std::string note;          // the host's message while it waits for a keyboard
        bool formKnown = true;     // false where the host cannot tell the keyboards' form (Android reports a US layout for any keyboard)
    };
    struct KeyboardSetupRequest {
        enum class Kind { Assign, ForgetKeyboard, SetLayout } kind = Kind::Assign;
        int player = 0;
        std::string code;          // SetLayout: the layout code, "" = automatic
    };
    bool KeyboardSetupScreen() const;
    bool KeyboardSetupWaiting() const;      // the screen waits for Enter on a player's keyboard (the host reads it)
    int KeyboardSetupWaitingPlayer() const;  // 0 / 1, -1 when not waiting
    bool KeyboardLayoutListActive() const;   // the layout list (filter box) is open: the host forwards typed text (LanguageSettingsType)
    void SetKeyboardSetupView(const KeyboardSetupView& view);
    void KeyboardSetupWaitEnded();           // the host saw the Enter (assigned) or Esc (cancelled)
    void KeyboardSetupDelete();              // the Del key: forget the row's keyboard, or set its layout back to automatic
    bool TakeKeyboardSetupRequest(KeyboardSetupRequest* request);
    // TOD front end, Options > Language settings: the screen filters its language list by what the host types (UTF-8; '\b' erases,
    // control codes 1-4 are Home / End / Page Up / Page Down).
    bool LanguageSettingsScreen() const;
    void LanguageSettingsType(std::string_view utf8);
    // TOD front end, Password Entry: the host forwards typed characters (as typed: capitals need Shift) and '\b' for Backspace.
    // TOD front end, Network screen: true while the address is typed (INPUT IP ADDRESS); the host forwards digits, '.' and '\b' for Backspace.
    bool NetworkTextScreen() const;
    // FAILED!! / CANCEL!! are left on any key, as in the original (0x476680 / 0x476830): the host reports every key press here while this is true.
    bool NetworkAnyKeyScreen() const;
    void NetworkAnyKey();
    // The host program provides the session (not owned); without one the screen only simulates a failed connection.
    void SetNetwork(WorldNetwork* network);
    // The session is up: the host program starts the network game now (a fresh World booted with cfg.portNetwork and the settings in force).
    bool NetworkStartRequested() const;
    // The network game was left from inside (Escape on the Mode Select: back to the main menu): the host program ends the session. EndNetwork turns the
    // world's network rules off (the front end that follows is a normal one).
    bool NetworkGameLeft() const;
    void EndNetwork();
    // The session failed (TIME OUT. DISCONNECTED. ...): the original draws the message for 800 frames and the game goes on locally. Call after EndNetwork. Placement as FUN_00477ea0 (US): white system-font text at y 456, x 0 for the host and x 440 for the client (`right`).
    void ShowNetworkMessage(const std::string& text, bool right);
    void NetworkType(std::string_view text);
    bool PasswordScreen() const;
    void PasswordType(std::string_view text);
    void PasswordResetKey();   // F10 on the Password Entry screen: asks whether to reset all password unlocks
    bool PortTypingReportActive() const;
    void PortTypingInput(const std::string& text, bool cancel = false, int player = 0);
    std::vector<PortTypingPrompt> PortTypingPrompts(int player = 0) const;
    char PortCreditsNextChar() const;   // the debug auto typer: the next letter of the typed credits roll, 0 = none
    TypingStats PortTypingStats(int player = 0) const;
    int VsCpuOutcome() const;  // VS CPU: 0 chapter running, 1 human won, 2 CPU won, 3 tie
    // The keys of the tutorial laptop that glow this frame: indices of the game's key table (the position of the key on a US keyboard,
    // 0-46 the typed keys, 47-49 unidentified, 50 Enter, 51 left Shift, 52 right Shift, 53 the ISO key) with the glow level
    // (0..~1.5, the pulse included). Empty outside the tutorial / drills. Used to light a real keyboard (tools/keychron_leds.py).
    std::vector<std::pair<int, float>> TutorialLitKeys() const;
    static int KeyIndexForChar(unsigned char usChar);  // key-table index of the key at the position of a US character (-1: none; kIsoKeyChar: the ISO key)
    bool TutorialKeyboardActive() const;  // the laptop keyboard task runs (so an empty TutorialLitKeys means "no key glows", not "no tutorial")
    bool PortTypingDrillActive() const;
    // The word the running Drill scene asks for (ctl.py autotype), empty text if none; progress = characters already typed.
    std::pair<std::string, size_t> PortTypingDrillPrompt() const;
    std::string PortTypingQuestion() const;
    float PortTypingQuestionSeconds() const;
    TypingRulesOptions PortTypingOptions() const;
    // Test hook (frontend_test --resync): commit game mode `mode` now, as Game_ApplyState would at the end of this
    // frame, with the task serial counter, CRT rand state and demo index the capture shows, so that a mode can be
    // compared on its own after an earlier mode drifted.
    void ForceMode(int mode, uint32_t nextSerial, uint32_t randState, int demoIndex);
    // Device input for the NEXT Step() (held until changed; edge fields are consumed by that step). Mode 5 ignores it.
    void SetInput(int player, const WorldInput& in);
    // The original's wall-clock timer 0x0049DF20 (GetTickCount since 0x0049DF00, in 1/60 s: the lessons' time and the
    // boss-mode fight time) for the NEXT Step() only (tests: the capture's value of that frame). Without it the timer
    // counts game frames.
    void SetWallClock(int count);
    // Test setup (the hook's TOD_POKE in game memory, applied before the NEXT Step()): bytes (little endian) at an
    // original address. Supported: 0x009CA0EC / 0x009A21BA (s16 civilians rescued / met), 0x009A5C6C / 0x009A5D9C (s32
    // player score): the route checks of actor 0x64. Returns false for other addresses / sizes.
    bool TestPoke(uint32_t addr, const std::vector<uint8_t>& bytes);
    // Game mode 0x009C8E98 after the last frame: 7 = game over (the original replaced the stage tasks by the game-over
    // screen in that frame; Step() does nothing more).
    int GameMode() const;

    int Frame() const;
    void Civilians(int* rescued, int* met) const;  // 0x009CA0EC / 0x009A21BA (actor 0x64's route check)
    const WorldCamera& Camera() const;
    // Screen point (640 x 480) the projection is centred on for this frame's draws: 0x00419490 sets 0x009C7300 /
    // 0x009C7304 (NDC x = px / 320 - 1, y = 1 - py / 240), Proj_Setup 0x004184C0 translates the projection by it at
    // the frame start. (320, 240) except during the staff roll (0x00431810: slide + 320); reset by a mode change.
    void ProjCenter(float* x, float* y) const;
    // The active context's position / angles as they are now (Camera() is the snapshot taken when the views were built;
    // a context can change after that in the same frame, e.g. the map screen setup). view / inverse are not filled.
    WorldCamera ContextNow() const;
    const std::vector<WorldDraw>& Draws() const;
    const WorldHud& Hud() const;
    const WorldFeedback& Feedback() const;
    // Fog, the env blocks and the light table after the last frame (renderer state).
    const WorldLights& Lights() const;
    const Environment& Env() const;

    // ---- state for verification / tools ----
    struct RandCall {
        uint32_t site;    // return address of the original call (0 = site not known)
        uint32_t serial;  // task running (0 = none)
        int value;
    };
    const std::vector<RandCall>& RandCalls() const;  // this frame, in order
    uint32_t RandState() const;
    struct TaskInfo {
        uint32_t serial, fn;
    };
    std::vector<TaskInfo> Tasks() const;                     // live tasks in execution order (the capture's K line)
    const std::vector<WorldEventOp>& EventOps() const;  // event ops executed this frame (E lines)
    struct EnemyInfo {
        uint32_t serial;
        int kind, hp, behaviour, sub, motion, counter;
        uint32_t flags34, flags136C;
        float pos[3];
        float body[3];     // +0x100 world body point (after the +4 of 0x00409B70)
        float viewPos[3];  // +0x70
        int rot[3];        // +0x64
        int tick;          // +0x19C
        int target;        // +0x121 target player (-1 none)
    };
    std::vector<EnemyInfo> Enemies(bool civilians = false, bool bosses = false) const;
    // Optional scripted actors let verification inspect boss timing and HP;
    // the default snapshot remains ordinary enemies only.
    // What the sound layer is asked to do, in order. kind 0 is Snd_PlayGameSound 0x0041CFD0(id) (the captures' U
    // lines); the others are the direct calls that bypass it (game::SoundDriver has one method for each).
    enum SoundKind : int {
        kPlayGameSound = 0,
        kStopAll = 1,    // Snd_StopAll 0x0041D350 (mode / scene changes)
        kCommand = 2,    // Snd_Command 0x004ABF80(_, id, _) (pause, civilian scream)
        kStopSlot = 3,   // Snd_StopSlot 0x0041D4F0(id) (pause)
        kOptionFeedback = 4,  // Port-only UI feedback; survives menu scene changes, separate from sound previews.
        kPreviewMusicStart = 5,
        kPreviewMusicPlay = 6,
        kPreviewMusicPause = 7,
        kPreviewMusicReset = 8,
        kPreviewEffect = 9,
        kPreviewStop = 10,
        kStrengthChainsawSound = 11,  // Strength's motor uses the Dreamcast sample loop region.
    };
    struct SoundEvent {
        uint32_t id;
        uint32_t serial;
        int kind = kPlayGameSound;
        int gameMode = 0;  // 0x009C8E98 when issued (with gameType: Snd_PlayGameSound's BGM table, sound_table.h)
        int gameType = 0;  // 0x009CA08C
    };
    const std::vector<SoundEvent>& Sounds() const;  // sound commands issued this frame
    // Unported code paths reached this frame (each a short text naming the original function).
    const std::vector<std::string>& Notes() const;
    const EventRunner& Events() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace game
