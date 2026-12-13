// game::World - the end of a stage in the game types 2 (training) and 3 (boss mode): game mode 6 sub-state 6
// (0x004603B0) when its counter runs out. the old modes note (removed) (section 7); verified against
// build\scene_capture_modes_boss0.txt (stage end 2804, name entry 2805..6523, the select again from 6524).

#include "game/world_modes.h"
#include "game/world_tod_menu.h"
#include "game/typing_report.h"

namespace game {

namespace {
// Tod_e 0x004DA5E0: boss table {s16 stage, s16 scene} x 12 (read by the select 0x00408DD0 and here)
constexpr uint32_t kBossTable = 0x004DA5E0;
}  // namespace

// 0x004603B0, counter 0x007DCCCC at 0, game types 2 / 3 (false: another game type, the caller goes on). Sets the next
// event mode / scene (0x009A1A08 / 0x009A2BC0, Evt_LoadTable 0x00413160 + coli 0x0048A3B0 in ChainStage) with
// sub-state 1, or sub-state 9 (the name entry) for a qualifying boss time; 0x0049DFD0 (resources) in both cases.
bool ModesStageEnd(World::Impl& w) {
    const int gt = w.runner->cfg.gameType;
    if (gt != 2 && gt != 3) return false;
    if (gt == 2) {  // training: trnevtbl again (the scene as the lesson left 0x009A2BC0)
        w.nextEventMode = 6;
        w.subState = 1;
        return true;
    }
    ModesState& m = *w.modes;
    // The original fight timer has stopped and bossIndex still identifies the fight
    // just won. A rush records only after Emperor, using its accumulated timer.
    if(m.a2bbc==0||(m.a2bbc==1&&m.bossIndex==8))
    if (w.cfg.portTyping && w.typingReferenceActive && m.a2bbc == 0) {  // Typing of the Dead: its own result page
        StartTypingBossResult(w);
        return true;
    }
    if (m.a2bbc == 0 || (m.a2bbc == 1 && m.bossIndex == 8)) {
        if (BossRankCheck(w, 0) != -1 || BossRankCheck(w, 1) != -1) {
            if (m.a2bbc == 1) ++m.bossIndex;
            w.subState = 9;
            return true;
        }
    }
    if (m.bossRecord == 1) m.Store(w);  // Game_Save 0x004011F0
    if (m.a2bbc == 1) {  // boss rush: the next boss (Tod_e 0x004DA5E0 {stage, scene}; 9 = the select)
        ++m.bossIndex;
        const uint32_t e = kBossTable + static_cast<uint32_t>(m.bossIndex) * 4;
        w.nextEventMode = w.exe.S16(e);
        w.runner->scene = BossTableScene(w, m.bossIndex);
    } else {
        w.nextEventMode = 0;
        w.runner->scene = 0x10;  // the boss select
    }
    w.subState = 1;
    return true;
}

}  // namespace game
