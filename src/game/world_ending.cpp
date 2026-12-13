// game::World - the ending after the final boss: game mode 6 sub-state 7 (0x00431550: event mode 9, the ending root
// 0x00431740), sub-state 8 (0x00431660: the ending scenes until Stage_End: the typed credits roll, credits_roll.cpp) and
// sub-states 9 / 10, which hand over to the typing report (typing_report.h); back to the title from there.

#include <cmath>
#include <cstring>

#include "game/world_modes.h"
#include "game/world_tod_menu.h"
#include "game/world_st6.h"
#include "game/typing_report.h"
#include "game/credits_roll.h"

namespace game {

using namespace st6;

namespace {

// 0x00436200(p, n): score class of player p (0: 80000 and more .. 7: below 24000)
static int ScoreClass(World::Impl& w, int p) {
    const int s = w.player[p & 1].score;
    if (79999 < s) return 0;
    if (71999 < s) return 1;
    if (63999 < s) return 2;
    if (55999 < s) return 3;
    if (45999 < s) return 4;
    if (35999 < s) return 5;
    return s < 24000 ? 7 : 6;
}

// Actor type 0x33 state 11 (0x00432FF0 -> 0x00434260, first run next frame): the ending music by score class (the
// top class: 0x1000000C, else 0x1000000D), then removed
static void TaskEndingBgm(Task& t) {
    World::Impl& w = *CurrentWorld();
    EnemyTask& e = t.As<EnemyTask>();
    bool top = false;
    if (w.players == 2) top = ScoreClass(w, 0) == 0 || ScoreClass(w, 1) == 0;
    else if (w.players == 1) top = ScoreClass(w, w.playersInGame) == 0;
    w.Sound(top ? 0x1000000Cu : 0x1000000Du);
    w.EnemyDestroy(e);  // 0x00409CC0
}

}  // namespace

bool World::Impl::SpawnEnding(Task& t, SpawnTask& s) {
    const SpawnRecord r = s.rec;
    if (r.type == 0x54 || r.type == 0x55 || r.type == 0x56) {
        // Reference ctor table5A2230..40 maps these former shooting-game
        // credit/result actors to4BD820, a persistent no-op task.
        s.fn = 0x004BD820;
        t.fn = [](Task&) {};
        return true;
    }
    if (r.type == 0x33 && r.state == 11) {
        auto d = st5::FromRecord<EnemyTask>(r, 0x00434260);
        st5::RegisterSlot(*this, *d);  // 0x00409270
        t.data = std::move(d);
        t.fn = TaskEndingBgm;
        return true;
    }
    if (r.type == 0x65) {  // 0x00436140: route branch 0x009C88A4 by the score (top class 1, a round score 2)
        int& br = runner->camera.routeBranch;
        br = 0;
        int last = 0;
        bool top = false;
        if (players == 2) {
            last = (player[0].score + player[1].score) % 10;
            top = ScoreClass(*this, 0) == 0 || ScoreClass(*this, 1) == 0;
        } else {
            last = (playersInGame == 0 ? player[0].score : player[1].score) % 10;
            if (players == 1) top = ScoreClass(*this, playersInGame) == 0;
        }
        if (top) br = 1;
        else if (last == 0) br = 2;
        ts.KillCurrent();
        return true;
    }
    return false;
}

// shared tail of 0x00431550 / 0x00431660: after Stage_End (0x009C71C0) the typing report (sub-state 9)
static void EndingCheck(World::Impl& w) {
    auto it = w.runner->globals.find(tod::g::kStageEnd);
    if (it != w.runner->globals.end() && it->second != 0) {
        w.subState = 9;
        ++w.front.modeFrames;
        return;
    }
    ++w.front.modeFrames;
}

void World::Impl::EndingFrame() {
    if (subState == 7) {  // 0x00431550
        WorldConfig c = cfg;
        c.eventMode = 9;
        nextEventMode = -1;
        std::string err;
        if (!LoadStageTable(9, &err)) Note("ending: " + err);  // Evt_LoadTable 0x00413160
        c.scene = players == 2 ? 2 : (playersInGame != 0 ? 1 : 0);
        c.startFrame = frame;
        c.seedCounter = seedCounter;
        c.firstSerial = ts.NextSerial();
        c.carry = MakeCarry();
        for (int p = 0; p < 2; ++p) {
            if (c.carry.player[p].state != 9) c.carry.player[p].state = 7;
            c.playerState[p] = c.carry.player[p].state;
        }
        // (resources: 0x0041D510 / 0x0041D540 / pol 0x183 + 0x17D or 0x17B, textures 0xC / 0x15, motions 0x26 / 0x25 /
        // 0x31: the model residency of the ending is not modelled)
        endingRoot = true;
        const uint32_t keep5900 = flags5900;
        StartStage(c);  // Mem_Init, Task_InitRoot(0x00431740), Stage_ResetState (world.cpp)
        endingRoot = false;
        SetCurrentWorld(this);  // (StartStage leaves no current world)
        flags5900 = (keep5900 & ~2u) | 0x10;
        front.modeFrames = 0;  // 0x009A5C44
        subState = 8;
        if (cfg.portTyping && typingReferenceActive) StartCreditsRoll(*this);  // 0x0041EA80 / 0x0041EBA0: the typed roll
        ts.RunFrame();  // Task_RunFrom(root)
        EndingCheck(*this);
        return;
    }
    if (subState == 8 && credits && cfg.portTyping && typingReferenceActive) {
        if (CreditsRollFrame(*this)) {  // the roll ended: the exit of the skip below
            credits.reset();
                        projCenter[0] = 320.0f;
            projCenter[1] = 240.0f;
            SoundStopAll();
            StageEnd();
            EndingCheck(*this);
        }
        return;
    }
    if (subState == 8) {  // 0x00431660
        // Port: either player's fresh trigger/click or Start/Enter finishes the credits.
        // Follow the normal ending exit so a qualifying score still reaches name entry.
        if (cfg.portFeatures && (pressed & 0x000C000Cu)) {
                        projCenter[0] = 320.0f;
            projCenter[1] = 240.0f;
            SoundStopAll();
            StageEnd();
            EndingCheck(*this);
            return;
        }
        ts.RunFrame();
        EndingCheck(*this);
        return;
    }
    if (subState == 9) {  // the typing report (name entry, rankings) takes over
        StartTypingReport(*this, true);
        return;
    }
    TypingReportFrame(*this);
}

}  // namespace game
