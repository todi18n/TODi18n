// VS CPU mode: the computer opponent's input brain, ported 1:1 from the original
// (per-frame task 0x4A5E40, handlers 0x4A4AE0 / 0x4A4C90 / 0x4A4E90 / 0x4A50C0 / 0x4A53B0).
// Spec: docs/tod-parity/vscpu/VSCPU-SPEC.md section 4. The brain only decides which input
// event the CPU slot raises this frame; the stage turns the event into a key press.
#pragma once
#include <cstdint>

namespace vscpu {

constexpr int kOpponents = 5;

// Skill bytes of 0x5E8B5C + 5*opp. Only P0 (speed), P3 (reflexes), P4 (accuracy) are ever read.
struct Skill { uint8_t p0, p1, p2, p3, p4; };
const Skill& skillOf(int opp);

// What a handler can raise for the CPU slot in one frame (the original clears the flag word first,
// so at most one of CHAR / SPECIAL / RETARGET happens per frame; LOCK is separate).
struct Events {
    bool lock = false;        // "next target" key
    bool character = false;  // type the correct next character
    bool special = false;     // Special key (key byte 0x10)
    bool retarget = false;    // switch the lock-on to retargetTo
    int retargetTo = -1;
};

// The prompt a slot has locked (0x4A4990) as the brain sees it.
struct Prompt {
    bool valid = false;
    int typed = 0;            // +0x99
    int par = 0;              // +0x9E (frames)
    char next = 0;            // +0x58 + typed: the character to type next
    bool ownerSpecialState = false;  // owner player state bit 0x200000
};

// Everything the brain reads from the running stage.
class World {
public:
    virtual ~World() = default;
    virtual int target(int slot) = 0;                 // 0x496A00, -1 = none
    virtual Prompt lockedPrompt(int slot) = 0;        // 0x4A4990
    virtual int singleLetterPrompt(int slot) = 0;     // 0x4A49C0, -1 = none
    virtual int freePrompt(int slot) = 0;             // 0x4A4A40, -1 = none
    virtual uint32_t rand() = 0;                      // 0x4C48C0, non-negative
    virtual uint32_t frame() = 0;                     // [0xA0FDC8]
    // [0xA0EF88]: the 0-based chapter being played (s94 decode; the 2026-11-22 "always 0" probe only ran chapter 1).
    // Only chapters 3 (mode 2: the WAIT doubles) and 5 (mode 4: handler 0's special check) differ; chapter 6 cannot be played.
    virtual int chapterMode() { return 0; }
    // [0xA12728] != 0: a script-driven typing set piece is running (chapter 3's boss, scenes of chapter 5).
    virtual bool scriptTyping() { return false; }
    // [0x879C08] != 0: the first part of that chapter 3 boss scene (flag set with the scene, cleared ~2950 frames later).
    virtual bool sceneHold() { return false; }
};

class Brain {
public:
    // opp 0..4, slot = CPU player slot (1 in VS CPU mode).
    Brain(int opp, int slot);

    // One call of the handler (the part of 0x4A5E40 after the pause / "game running" tests).
    Events step(World& w);

    // Per-frame task wrapper 0x4A5E40: paused = [0xA377C8] == 1, slotFlag20 = 0x4B2980(slot),
    // running = 0x4AE410(). Sets lives[0] = lives[1] = 3 through the returned flag.
    struct Tick { Events ev; bool forceLives = false; };
    Tick tick(World& w, bool paused, bool slotFlag20, bool running);

    int idleCounter() const { return idle_; }   // obj[0x132C]

private:
    bool waitPhase(World& w, Events& ev, bool clearBurstWhileWaiting);
    bool accErr(World& w) const;

    int opp_, slot_;
    int idle_ = 0;
    int frames_ = 0;          // obj[0x1324]
    uint8_t divider_ = 0;     // byte 0x5E8B75 + opp (static in the original, so it survives chapters)
    bool mash_ = false;       // handler 1: [0x83638C]
    bool burst3_ = false;     // handler 3: [0x836394]
    bool burst4_ = false;     // handler 4: [0x836398]
};

}  // namespace vscpu
