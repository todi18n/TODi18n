#pragma once

#include <array>

// Native port front end. All gameplay selections feed the existing mode handlers.
#include "game/world.h"
#include "game/typing_vscpu_progress.h"
namespace game {
void NightShiftMenuFrame(World::Impl& w);
// The original TOD menu's drum entry 0..8 (Arcade, Original, Tutorial, Drill, Boss, Rankings, Options, Password Entry, Network).
void TodMenuConfirm(World::Impl& w, int entry);
// The original TOD's sub-screens of the front end (Mode Select ...); true while one is shown.
bool TodScreenFrame(World::Impl& w);
// Password Entry (todScreen 4, world_tod_password.cpp): the profile's reward flags (Todus 0xA3C948) and the screen.
void TodPasswordOpen(World::Impl& w);
// VS CPU mode (todScreen 10): the ATTENTION paper on the first visit, then the opponent select. TodVsCpuSelectFrame returns true while shown.
void TodVsCpuSelectOpen(World::Impl& w);
bool TodVsCpuSelectFrame(World::Impl& w, uint32_t buttons);
void TodVsCpuStart(World::Impl& w);   // world_nightshift.cpp: Chapter Select with cfg.vsCpuOpponent set
// VS CPU progress (5 chapter bitmasks, 0xA3C95F[opp]) in the same profile file; RecordWin takes a 1-based chapter, true if the bit was new.
vscpu::Progress TodVsCpuProgress(World::Impl& w);
bool TodVsCpuRecordWin(World::Impl& w, int opp, int chapter);
bool TodPasswordFrame(World::Impl& w, uint32_t buttons);
uint32_t TodRewardFlags(World::Impl& w);   // loaded from <save>.typing.unlocks on first use
// The arcade's Mode Select drawn over the library scene of a running stage (game mode 6). Returns 1: Story chosen, -1: back, 0: shown.
int TodModeSelectFrame(World::Impl& w);
void DrawTypingSelectBackdrop(World::Impl& w);
// The countdown digits of Todus 0x4ADF30 (3D models 0x1CAC+tens / 0x1CB6+ones at the top right); the tens digit only from 10 on unless alwaysTens.
void DrawTypingCounter(World::Impl& w, int value, bool alwaysTens, float brightness);
void LoadTypingMenuSettings(World::Impl& w);
bool SaveTypingMenuSettings(World::Impl& w);
// Connected-room presentation only; host input and mode selection stay in RoomFrame.
void NightShiftNetworkRoomFrame(World::Impl& w, const std::array<const char*, 10>& labels,
                                const std::string& difficulty);
// The original Game Options handlers supply these presentation-only rows. Their
// IDs and order also define the modern pointer bands; no settings live here.
struct NightShiftOptionRow {
    int id = 0;
    std::string label, value, secondValue;
    bool adjustable = false, enabled = true, secondEnabled = true;
};
inline constexpr float kNightShiftOptionsTop = 102, kNightShiftOptionsPitch = 21, kNightShiftOptionsHeight = 20;
inline constexpr float NightShiftOptionsPitch(size_t rows) { return rows > 14 ? 20.f : kNightShiftOptionsPitch; }
inline constexpr float NightShiftOptionsHeight(size_t rows) { return NightShiftOptionsPitch(rows)-1; }
void NightShiftGameOptionsFrame(World::Impl& w, const std::vector<NightShiftOptionRow>& rows, int cursor,
                                const std::string& help);
void PortLeaderboardBegin(World::Impl& w);
void PortLeaderboardPlayerJoined(World::Impl& w,int player);
void PortLeaderboardComplete(World::Impl& w,int table,int score,int stageOrDifficulty);
}
