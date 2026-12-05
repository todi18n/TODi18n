#pragma once
#include "game/world.h"
#include <string_view>

namespace game {
// Typing of the Dead: the typed credits roll of the Arcade ending (docs/tod-parity/credits/CREDITS-SPEC.md).
void StartCreditsRoll(World::Impl& world);
void StartStaffRoll(World::Impl& world, int entry);   // Boss select entry 10 (AC) / 11 (DC)
bool StaffRollFrame(World::Impl& world);               // game mode 6 sub-state 0xD; true when it handed back to the select
bool CreditsRollActive(World::Impl& world);
bool QueueCreditsRollText(World::Impl& world, std::string_view text);
// One frame; true on the frame the roll has ended (Todus.exe 0x41F0CC sets 0xA379F8).
bool CreditsRollFrame(World::Impl& world);
}
