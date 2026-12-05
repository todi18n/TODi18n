#include "typing_vscpu_driver.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace vscpu {

Driver::Driver(int opponent, int slot, std::function<uint32_t()> rng)
    : opp_(opponent), slot_(slot), brain_(opponent, slot), rng_(std::move(rng)) {}

int Driver::target(int slot) {
    for (size_t i = 0; i < prompts_->size(); ++i)
        if (live((*prompts_)[i]) && ((*prompts_)[i].selectedBy == slot || (slot != slot_ && (*prompts_)[i].heldByHuman))) return int(i);
    return -1;
}

Prompt Driver::lockedPrompt(int slot) {
    Prompt p;
    const int t = target(slot);
    if (t < 0) return p;
    const PromptView& v = (*prompts_)[t];
    p.valid = true;
    const size_t progress = (slot != slot_ && v.heldByHuman) ? v.humanProgress : v.progress;   // that slot's own count (s106)
    p.typed = int(progress);
    p.par = v.par;
    p.ownerSpecialState = v.ownerSpecial;
    // the original's key buffer (+0x58) is the upper-cased text ("CELEB-SPOTTING" next to the display copy "Celeb-spotting"), s98
    p.next = char(std::toupper(static_cast<unsigned char>(v.text[std::min(progress, v.text.size() - 1)])));
    return p;
}

// First live one-letter word nobody else holds.
int Driver::singleLetterPrompt(int slot) {
    for (size_t i = 0; i < prompts_->size(); ++i) {
        const PromptView& v = (*prompts_)[i];
        if (live(v) && v.text.size() == 1 && (v.selectedBy == -1 || v.selectedBy == slot)) return int(i);
    }
    return -1;
}

// First live word that nobody has locked.
int Driver::freePrompt(int) {
    for (size_t i = 0; i < prompts_->size(); ++i)
        if (live((*prompts_)[i]) && (*prompts_)[i].selectedBy == -1) return int(i);
    return -1;
}

// The "next target" lock (flag bit 4) is not a search by the brain: every prompt task (0x4B2C80) offers itself to
// each slot without a target through 0x4B32D0, and the FIRST prompt in task order that is lockable takes it.
// The original does not skip a word the other slot holds, and neither does the port (VS CPU lets both slots hold one word).
int Driver::firstLockable() const {
    for (size_t i = 0; i < prompts_->size(); ++i) {
        const PromptView& v = (*prompts_)[i];
        if (live(v) && v.lockable) return int(i);
    }
    return -1;
}

SceneContext SceneFlags(int chapter, int scene, int t, int sinceBar) {
    SceneContext c;
    if (chapter == 2) { c.scriptTyping = sinceBar >= 0; c.sceneHold = sinceBar >= 0 && sinceBar < 2956 - 388; }
    else if (chapter == 4) {
        const int from = scene == 1 ? 426 : scene == 3 ? 56 : scene == 7 ? 583 : -1;
        c.scriptTyping = from >= 0 && t >= from;
    }
    return c;
}

Action Driver::step(const std::vector<PromptView>& prompts, uint32_t frame, bool paused, bool running, StepContext ctx) {
    prompts_ = &prompts;
    ctx_ = ctx;
    frame_ = frame;
    Action a;
    // gameRunning() = 0x4AE410 is "a prompt task with a non-empty word exists" (0x4AEB50: task tag 0xDC, then length +0x98 != 0):
    // without a word the brain resets its WAIT counter every frame (spec 16), so a human who clears words fast starves the CPU.
    const Brain::Tick t = brain_.tick(*this, paused, ctx.sceneCleared, running && ctx.wordExists);
    a.forceLives = t.forceLives;
    if (t.ev.retarget && t.ev.retargetTo >= 0 && size_t(t.ev.retargetTo) < prompts.size()) {
        const PromptView& v = prompts[t.ev.retargetTo];
        a.select = v.serial;
        if (v.progress < v.text.size()) a.type = v.text[v.progress];
    } else if (t.ev.lock) {
        const int f = firstLockable();
        if (f >= 0) {
            a.select = prompts[f].serial;
            a.type = prompts[f].text[prompts[f].progress];
            if (static const bool tr = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; tr) std::fprintf(stderr, "vscpu LOCK f%u\n", frame);   // lock-on from no target (the original's CPULOCK)
        }
    } else if (t.ev.character) {
        const int own = target(slot_);
        if (own >= 0) a.type = prompts[own].text[prompts[own].progress];
    }
    // Event SPECIAL (key byte 0x10) is the CPU's deliberate mistake, and the same byte a human's wrong key produces in 0x4B3540: it clears
    // the slot's PERFECT counter (0x836B98), marks the locked prompt so its completion does not count as perfect, plays the slot's
    // mistake sound and never touches the typing record; on an owner with flag 0x200000 (the stage 5 Magician) it additionally clears
    // every prompt (spec 7). The port's mistype path does all of that, so the CPU sends a wrong character.
    static const bool forceSpecial = std::getenv("HOTD2_VSCPU_FORCE_SPECIAL") != nullptr;   // debug: every CPU character on a Magician-owned word becomes SPECIAL
    bool special = t.ev.special;
    if (forceSpecial && t.ev.character && !t.ev.special && lockedPrompt(slot_).ownerSpecialState) { special = true; a.type = 0; }
    if (special && !a.type && !a.select) {
        const int own = target(slot_);
        if (own >= 0) {
            const char next = prompts[own].text[prompts[own].progress];
            a.type = (next == '#') ? '~' : '#';
            a.special = true;
        }
    }
    prompts_ = nullptr;
    return a;
}

}  // namespace vscpu
