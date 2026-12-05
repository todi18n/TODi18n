#include "typing_vscpu_brain.h"

namespace vscpu {

namespace {
const Skill kSkills[kOpponents] = {
    {2, 1, 1, 3, 2},
    {3, 3, 3, 3, 4},
    {4, 2, 3, 4, 3},
    {4, 4, 5, 5, 4},
    {5, 5, 5, 4, 5},
};
const uint8_t kAccDenominator[6] = {0, 3, 15, 30, 50, 100};  // 0x58CEF7
}  // namespace

const Skill& skillOf(int opp) { return kSkills[opp < 0 ? 0 : opp >= kOpponents ? kOpponents - 1 : opp]; }

Brain::Brain(int opp, int slot) : opp_(opp), slot_(slot) {}

// rand() % table[P4] == 0
bool Brain::accErr(World& w) const {
    return w.rand() % kAccDenominator[skillOf(opp_).p4] == 0;
}

// Shared WAIT part (no locked target). Returns true when the handler is finished for this frame.
// The caller applies the per-handler clear of the burst state (handlers 3, 4: while c < limit).
bool Brain::waitPhase(World& w, Events& ev, bool clearBurstWhileWaiting) {
    const int c = ++idle_;
    const int limit = 200 / skillOf(opp_).p3;
    // 0x4A4B2E..: chapter 3 while the script set piece and the scene hold both run, the idle time doubles
    const bool doubled = w.chapterMode() == 2 && w.scriptTyping() && w.sceneHold();
    if (c < (doubled ? 2 * limit : limit)) {
        if (clearBurstWhileWaiting) { burst3_ = false; burst4_ = false; }
        return true;
    }
    ev.lock = true;
    idle_ = 0;
    return true;
}

Events Brain::step(World& w) {
    Events ev;
    const int slot = slot_;
    const int other = 1 - slot;
    const bool locked = w.target(slot) != -1;

    switch (opp_) {
    case 0: {  // A CITIZEN
        if (!locked) { waitPhase(w, ev, false); return ev; }
        // normal trial; the divider byte is incremented before the roll, the roll only runs once > 4
        if (++divider_ <= 4) { idle_ = 0; return ev; }
        uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
        if (x % (35 / skillOf(0).p0) != 0) { idle_ = 0; return ev; }
        divider_ = 0;
        if (!accErr(w)) { ev.character = true; idle_ = 0; return ev; }
        if (w.chapterMode() == 4 && w.scriptTyping()) {   // 0x4A4C12: chapter 5 set pieces: only a special-state owner may press SPECIAL, 1 time in 13
            Prompt t = w.lockedPrompt(slot);
            if (!t.valid) return ev;
            if (!t.ownerSpecialState || w.rand() % 13 != 0) { idle_ = 0; return ev; }
        }
        ev.special = true;
        idle_ = 0;
        return ev;
    }
    case 1: {
        if (!locked) {
            waitPhase(w, ev, false);
            if (ev.lock) mash_ = false;
            return ev;
        }
        if (mash_) {
            if (w.frame() % 10 != 0) { idle_ = 0; return ev; }
            ev.special = true;
            if (w.rand() % 20 == 0) mash_ = false;
            idle_ = 0;
            return ev;
        }
        if (++divider_ <= 4) { idle_ = 0; return ev; }
        uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
        if (x % (35 / skillOf(1).p0) != 0) { idle_ = 0; return ev; }
        divider_ = 0;
        if (!accErr(w)) { ev.character = true; idle_ = 0; return ev; }
        Prompt t = w.lockedPrompt(slot);
        if (!t.valid) return ev;
        if (!t.ownerSpecialState) {
            mash_ = true; ev.special = true; idle_ = 0; return ev;
        }
        if (w.rand() % 13 != 0) { idle_ = 0; return ev; }
        mash_ = false; ev.special = true; idle_ = 0;
        return ev;
    }
    case 2: {
        if (!locked) { waitPhase(w, ev, false); return ev; }
        if (++divider_ <= 4) { idle_ = 0; return ev; }
        uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
        if (x % (35 / skillOf(2).p0) != 0) { idle_ = 0; return ev; }
        Prompt t = w.lockedPrompt(slot);
        if (!t.valid) return ev;
        divider_ = 0;
        if (w.target(other) != -1 && w.rand() % 12 == 0 && w.target(slot) != w.target(other)) {
            ev.retarget = true; ev.retargetTo = w.target(other); idle_ = 0; return ev;
        }
        const char c = t.next;
        bool sp;
        if (!((c >= 'A' && c <= 'Z') || c == ' ')) sp = (w.rand() % 14 != 0);
        else sp = accErr(w);
        (sp ? ev.special : ev.character) = true;
        idle_ = 0;
        return ev;
    }
    case 3: {
        if (!locked) { waitPhase(w, ev, true); return ev; }
        bool ok;
        if (burst3_) {
            uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
            divider_ = 6;
            ok = (x % 6 == 0);
        } else {
            uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
            ++divider_;
            ok = (x % (35 / skillOf(3).p0) == 0) && divider_ > 4;
        }
        if (!ok) { idle_ = 0; return ev; }
        Prompt t = w.lockedPrompt(slot);
        if (!t.valid) return ev;
        divider_ = 0;
        int i = w.singleLetterPrompt(slot);
        if (i != -1) { ev.retarget = true; ev.retargetTo = i; idle_ = 0; return ev; }
        if (w.target(other) != -1 && w.rand() % 7 == 0 && w.target(slot) != w.target(other)) {
            ev.retarget = true; ev.retargetTo = w.target(other); idle_ = 0; return ev;
        }
        if (t.par < 0x1E && w.rand() % 5 == 0) burst3_ = true;
        bool err;
        if (t.typed > 10 && w.rand() % 5 == 0) {
            if (w.rand() % 13 == 0) return ev;               // gives up this frame, counter not cleared
            err = (w.rand() % 4 == 0);
        } else {
            err = accErr(w);
        }
        (err ? ev.special : ev.character) = true;
        idle_ = 0;
        return ev;
    }
    default: {  // 4
        if (!locked) { waitPhase(w, ev, true); return ev; }
        bool ok;
        uint32_t x = (w.rand() % 5 == 0) ? w.rand() : w.frame();
        if (burst4_) {
            divider_ = 6;
            ok = ((x & 3) == 0);
        } else {
            ++divider_;
            ok = (x % (35 / skillOf(4).p0) == 0) && divider_ > 4;
        }
        if (!ok) { idle_ = 0; return ev; }
        Prompt t = w.lockedPrompt(slot);
        if (!t.valid) return ev;
        divider_ = 0;
        int i = w.singleLetterPrompt(slot);
        if (i != -1) { ev.retarget = true; ev.retargetTo = i; idle_ = 0; return ev; }
        if (w.target(other) != -1) {
            Prompt h = w.lockedPrompt(other);
            if (!h.valid) return ev;
            const int own = t.typed, hn = h.typed;
            if (w.target(slot) != w.target(other)) {
                if (hn < 3) { ev.retarget = true; ev.retargetTo = w.target(other); idle_ = 0; return ev; }
            } else if (hn > own && hn - own > 5) {
                int j = w.freePrompt(slot);
                if (j != -1) { ev.retarget = true; ev.retargetTo = j; idle_ = 0; return ev; }
            }
        }
        if (t.typed > 10 && w.rand() % 5 == 0) burst4_ = true;
        (accErr(w) ? ev.special : ev.character) = true;
        idle_ = 0;
        return ev;
    }
    }
}

Brain::Tick Brain::tick(World& w, bool paused, bool slotFlag20, bool running) {
    Tick t;
    if (paused) { idle_ = 0; return t; }
    if (!slotFlag20) {
        ++frames_;
        if (!running) { idle_ = 0; return t; }
        t.ev = step(w);
        t.forceLives = true;
    }
    return t;
}

}  // namespace vscpu
