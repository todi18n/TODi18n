#pragma once
#include "game/world.h"

namespace game {
// Authored one-player English PC chapter result presentation (0x00492860).
// The actor owns timing and scoring; this function only submits its artwork.
// twoPlayers: the two-column page and the WIN / LOSE card (Tod_e 0x491F70 +0x36 == 2), see docs/tod-parity/phase3/two-player-results.md
void DrawTypingChapterResults(World::Impl& world, int phase, int remaining, float alpha, bool twoPlayers = false);
}
