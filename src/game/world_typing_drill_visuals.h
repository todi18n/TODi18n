#pragma once

#include "game/world.h"

namespace game {

// English PC Drill selection art, using the prepared original sprite bank.
bool TypingDrillSelectionVisuals(World::Impl& world);

// Tutorial mode's lesson select (Todus 0x49E000): draws one frame and handles the input; returns 0 = stay, 1 = back to the menu, 2 = lesson chosen.
int TodLessonSelectFrame(World::Impl& world, bool left, bool right, bool confirm, bool cancel);
void TodLessonSelectInit(World::Impl& world);
// The unlocked-entry counts of the four lesson sets (Todus 0xA3C95A..): read once from / written to a file next to the port's save (`<save>.typing.lessons`).
void TodLessonProgressLoad(World::Impl& world);
void TodLessonProgressSave(World::Impl& world);
void TodSelectAgent(World::Impl& world, int age, int firstMotion = 0x31A, int second = 0x31C, float yOffset = 0.f);   // yOffset: view-space units added to the agent's y (-22), negative = down
void TodLessonAgent(World::Impl& world, int motion, int counter, const float pos[3], const int rot[3]);

} // namespace game
