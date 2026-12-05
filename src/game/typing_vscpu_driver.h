// VS CPU: adapts the port's typing prompts to the original's CPU brain (typing_vscpu_brain.h).
// Pure: the stage hands in a snapshot of the live prompts each frame and applies the returned action
// to the CPU slot's TypingModeController (select a word, type its next character).
#pragma once
#include "typing_vscpu_brain.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vscpu {

struct PromptView {
    uint32_t serial = 0;
    std::string text;
    size_t progress = 0;
    int selectedBy = -1;      // -1 nobody, otherwise the slot that has it locked (the CPU wins when both hold it)
    int par = 60;             // TypingPrompt::measure (frames)
    bool lockable = true;     // the actor may be locked (not hidden, owner flag 0x800000 clear)
    bool ownerSpecial = false; // the owner actor has typing flag 0x200000 (the stage 5 Magician; table 0x5A1848 entry 0x32)
    // The human's side of the same word (s106). The original keeps one typed counter per slot record (prompt +0x99 is rewritten from
    // the slot's record each time the brain syncs it, measured on refbox), so on a word both slots hold the brain sees two different
    // counts; `progress` is the CPU controller's, `humanProgress` the human controller's.
    bool heldByHuman = false;
    size_t humanProgress = 0;
};

struct Action {
    uint32_t select = 0;      // lock this word for the CPU slot (steals it if the human holds it)
    char type = 0;            // type this character into the CPU slot's current word (0 = none); a lock also types the word's first character in the same frame (0x4B33F4)
    bool special = false;     // this Action's wrong key is the brain's SPECIAL (trace only)
    bool forceLives = false;  // the original forces both lives words to 3 every frame
};

// The two script globals the brain reads, as measured on the original (s95, Arcade run, warp 4): offsets are game frames
// since the scene (kind [0xA0FBF4]) began. chapter = 0-based [0xA0EF88]. Only chapters 3 and 5 have such scenes that matter.
//   chapter 3 (2): scene 0xB (the boss):  [0x879C08] 0..2956, [0xA12728] from 388 to the scene end
//   chapter 5 (4): scene 1 from 426, scene 3 from 56, scene 7 from 583, each to the scene end (the port's scene numbers 0 1 2 3 4 5 7
//                  are the original's kind sequence)
// The port's chapter 3 does not use the original's scene numbers (0 3 4 5 6 13 against 0 7 8 2 0xB 0xC), so there the window is
// anchored on the boss's health bar appearing: both flags count from then (the doubled stretch is 2956 - 388 = 2568 frames long).
struct StepContext { int chapter = 0; bool scriptTyping = false, sceneHold = false, wordExists = true, sceneCleared = false; };   // what Driver::step hands the brain besides the prompts
struct SceneContext { bool scriptTyping = false, sceneHold = false; };
SceneContext SceneFlags(int chapter, int scene, int frameInScene, int framesSinceBossBar = -1);

class Driver : private World {
public:
    Driver(int opponent, int slot, std::function<uint32_t()> rng);
    // The stage state the brain reads besides the prompts (see World::chapterMode / scriptTyping / sceneHold).
    Action step(const std::vector<PromptView>& prompts, uint32_t frame, bool paused, bool running, StepContext ctx = {});
    int opponent() const { return opp_; }

private:
    int target(int slot) override;
    Prompt lockedPrompt(int slot) override;
    int singleLetterPrompt(int slot) override;
    int freePrompt(int slot) override;
    int firstLockable() const;
    uint32_t rand() override { return rng_() & 0x7FFFFFFFu; }
    uint32_t frame() override { return frame_; }
    int chapterMode() override { return ctx_.chapter; }
    bool scriptTyping() override { return ctx_.scriptTyping; }
    bool sceneHold() override { return ctx_.sceneHold; }
    bool live(const PromptView& p) const { return p.progress < p.text.size(); }

    int opp_, slot_;
    Brain brain_;
    std::function<uint32_t()> rng_;
    const std::vector<PromptView>* prompts_ = nullptr;
    uint32_t frame_ = 0;
    StepContext ctx_;
};

}  // namespace vscpu
