#pragma once

// game::World - the game types (0x009CA08C: 1 original, 2 training, 3 boss) and the menu modes (8 ranking, 12 options,
// 15 network) of the mode select, the persistent data they read / write, the boss / training / item select screens and
// the name entry. the old modes note (removed) is the map (entry -> mode / game type / functions / globals / data files) and
// the verification record. Files: world_modes_*.cpp.

#include <cstdint>
#include <memory>
#include <string>

#include "game/save_data.h"
#include "game/world_internal.h"

namespace game {

struct ModesState {
    // ---- persistent data (Game_Load 0x004A0B60 / 0x0040AB50 copies; save_data.h)
    SaveData save;
    bool saveFromGame = false;      // the original's files were decoded (else defaults / the port's file)
    std::string savePath;           // the port's save file ("" = none: nothing is written)
    RankEntry tables[12][10];       // 0x0057A354[t]: 0x009A3420 arcade, 0x009C7120 original, 0x009A32C0.. boss 0..9
    int8_t trainGrades[10] = {};    // 0x009C8D40
    int8_t bossGrades[10] = {};     // 0x009A2C10
    int8_t items[33] = {};          // 0x009C90C0 (original mode inventory)
    void Load(World::Impl& w);      // at boot (World::Boot)
    void Store(World::Impl& w);     // Game_Save 0x004011F0: runtime copies -> save block -> the port's file
    int a2bbc = 0;                  // 0x009A2BBC: training lesson scene / boss rush flag (mode select: 0)

    // ---- mode 8: ranking (0x0041A5E0)
    struct RankRow {                // 0x008113A0 / 0x00811220 rows (0x24 bytes)
        float x = 0, y = 0, depth = 45.0f, vx = 0, targetX = 0, alpha = 1.0f;  // +0x00 .. +0x14
        int16_t delay = 0, r1A = 0, page = 0;                                  // +0x18 / +0x1A / +0x1C
        int table = 0, entry = 0;                                              // +0x20 entry pointer
    } rows[2][10];
    int8_t rankRepeat = 0;          // 0x007C216C (auto-repeat counter of a held L / R)
    int8_t rankRepeatDir = 0;       // 0x007C2174 (1 right, 2 left)
    bool rankAllPages = false;      // 0x007C216D (all eight boss grades > 0: pages 10 / 11 open)

    // ---- mode 12: options (0x004869E0)
    int8_t optCursor = 0;           // 0x009C8E20
    int8_t optDifficulty = 0, optLives = 0, optCredits = 0, optCross[2] = {}, optSound = 0;  // 0x009C8E22.. (copies)
    int16_t optBgm = 0;             // 0x009C8E32 sound test
    int8_t optVoice = 0;            // 0x009C8E34
    int16_t optRepeat = 0;          // 0x009C8E36 (sound tests: L / R held)
    int8_t optHidden = 0;           // 0x007DD030 (item 3 shown)
    int16_t optScroll = -1;         // 0x007DD028
    int optKind[2] = {};            // 0x007DD01C / 0x007DD020 (players' input kinds when the screen opened)
    int optState = 0;               // 0x009CA0F0 handler: 0 main list, 1 calibration (0x004882D0), 2 controller (0x00485F90)

    // ---- boss mode (game type 3)
    int bossIndex = 0;              // 0x009A2268 boss chosen (0..8; rush: the current one)
    int bossDiff = 0;               // 0x009C8FB0 difficulty chosen
    int bossRecord = 0;             // 0x009A34C0 (a grade / record improved: saved at the stage end)
    int bossTime = 0;               // 0x009C7060 fight time (frames)
    uint8_t bossJoinedPlayers = 0;  // local port Boss Mode: one entry per player in this attempt
    int timerStart = 0, timerBase = 0;  // 0x007DD174 / 0x007DD178 (the original: GetTickCount; here game frames)
    int clockOverride = -0x7FFFFFFF;    // World::SetWallClock: 0x0049DF20's value for this frame (tests)
    int Clock(int frame) const {        // 0x0049DF20
        return clockOverride != -0x7FFFFFFF ? clockOverride : (frame - timerStart) + timerBase;
    }
    struct Slot {                   // 0x007DC818 + k * 12 carousel entries
        float x = 0, a = 0;
        int16_t id = 0;
    } bossSlots[12];
    int16_t bossCur = 0, bossPrev = 0;   // 0x007DC89A / 0x007DC890
    int16_t bossAnim = 0, bossAnimCount = 0, bossSpin = 0;  // 0x007DC894 / 0x007DC892 / 0x007DC896
    int8_t bossRepeat = 0, bossRepeatDir = 0;  // 0x007DC810 / 0x007DC898
    int bossSelectFrame = -100;     // port: the last frame the boss select ran (its confirm Enter must not also pause the game)

    // ---- training (game type 2): the lesson select carousel (0x007DD0C0..0x007DD14A), lesson / difficulty
    int lesson = 0;                 // 0x009C8FB1 lesson chosen
    int lessonDiff = 0;             // 0x009C9118 difficulty chosen (also the event runner's playerVariant)
    bool trainSave = false;         // 0x009C6FF4 (a grade / item changed: saved when the result is dismissed)
    Slot trainSlots[10];            // 0x007DD0C8 + k * 12
    int16_t trainCur = 0, trainPrev = 0;          // 0x007DD148 / 0x007DD144
    int16_t trainAnim = 0, trainAnimCount = 0;    // 0x007DD142 / 0x007DD146
    int16_t trainSpin = 0;                        // 0x007DD140
    int8_t trainRepeat = 0, trainRepeatDir = 0;   // 0x007DD0C0 / 0x007DD14A

};

// world_modes_boss.cpp
bool SpawnModes(World::Impl& w, Task& t, SpawnTask& s);  // actor types 0x6C / 0x6D / 0x6E (the select screens)
void BossGameSetup(World::Impl& w);                       // 0x00425E90
void BossSwitchScene(World::Impl& w, int stage, int scene);
int BossTableScene(World::Impl& w, int index);            // the scene of boss-table entry `index` (0x0055CBBC {stage, scene})
void SelectAgentDraw(World::Impl& w, EnemyTask& a);       // 0x00497F80
void ModesDimCount(World::Impl& w);                       // 0x00413CC0
int BossRankCheck(World::Impl& w, int p);                 // 0x004157F0 for game type 3

// world_modes_train.cpp
bool SpawnLessonActor(World::Impl& w, Task& t, SpawnTask& s);  // actor types 0x1A / 0x1B (0x00498FF0 / 0x00499420)
void SpawnKomono67(World::Impl& w, const SpawnRecord& r);       // generic komono kind 67 (0x00461CF0 case 0x43)

// world_routes.cpp
void SpawnBarrelPiecesFrom(World::Impl& w, int idx, int group, int skel, const Mat4& mv);  // 0x00465170


// world_modes_end.cpp
bool ModesStageEnd(World::Impl& w);                       // 0x004603B0 at the count's end, game types 2 / 3

int ThrownWeaponsInFlight(World::Impl& w);  // thrown weapons still flying at their target (not yet shot down or arrived) (world_thrown.cpp)

// world_modes_menu.cpp
void ModesBoot(World::Impl& w);                 // the persistent data (World::Boot)
bool ModesMenuConfirm(World::Impl& w, int entry);  // 0x00496960: entries 2 / 3 (true: handled)
int ModesCredits(World::Impl& w, int entry);    // 0x00496B70

// world_modes_items.cpp
bool SpawnKomonoModes(World::Impl& w, const SpawnRecord& r, int kind);  // generic komono kinds 67 / 73..76

// world_st1b_boss.cpp
bool SpawnMount23(World::Impl& w, Task& t, const SpawnRecord& r);  // actor 0x23 from its own record (training lesson 4)

// Enemy Sweep's individual small enemies (their campaign variants move in groups).
void SpawnTrainBat(World::Impl& w, const SpawnRecord& r);  // actor 0x47, world_st1b_bats.cpp
const float* TrainBatPosition(const ActorTask& actor);
void SpawnTrainBird(World::Impl& w, Task& t, const SpawnRecord& r);  // actor 0x48, world_st3_birds.cpp

// world_modes_story.cpp
bool SpawnStory(World::Impl& w, Task& t, SpawnTask& s);  // mode-11 title card 0x00434DA0, actor type 0x50 (0x004997E0)


}  // namespace game
