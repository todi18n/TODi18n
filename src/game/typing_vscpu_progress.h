// VS CPU mode: which chapters the human has won against each opponent (spec docs/tod-parity/vscpu/VSCPU-SPEC.md section 8).
// The original keeps one byte per opponent at 0xA3C95F[opp]; bit (chapter-1) is set when the human finished that chapter
// with strictly more lives than the CPU. Pure data + rules, no I/O: the profile file lives in world_tod_password.cpp.
#pragma once
#include "game/typing_vscpu_brain.h"

#include <cstdint>

namespace vscpu {

constexpr int kChapterBits = 0x3F;      // only the six low bits count (0x4A58BA masks with 0x3F)
constexpr int kWinsToOpenNext = 3;      // popcount needed against opponent k to open opponent k+1

struct Progress {
    uint8_t bits[kOpponents] = {};

    // 0x4A57C5: opp 0..4, chapter 1-based. True if the bit was new (the original saves then).
    bool recordWin(int opp, int chapter);
    bool cleared(int opp, int chapter) const;
    int wins(int opp) const;                // chapters cleared against this opponent (the stars on the card)
    // 0x4A58BA: 1 + number of opponents 0..3 beaten in >= 3 chapters. 1..5; opponent index < unlocked() can be played.
    int unlocked() const;
    bool open(int opp) const { return opp >= 0 && opp < unlocked(); }
    bool allOpen() const { return unlocked() > 4; }   // selects the "all open" arrow/text variant (0xF0A)
};

// The rule of 0x4A57C5: the chapter counts only when the CPU ends with fewer lives than the human
// (the winner's extra life from the score compare; a draw or a loss records nothing).
inline bool humanWon(int humanLives, int cpuLives) { return cpuLives < humanLives; }

}  // namespace vscpu
