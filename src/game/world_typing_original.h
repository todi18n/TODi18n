#pragma once
#include "game/world.h"

namespace game {
void TypingOriginalHud(World::Impl& world);
uint32_t TypingOriginalSharedFlags(const World::Impl& world);
// Returns true only when the typing-owned item path consumed the source id.
bool TypingOriginalPickup(World::Impl& world,int player,int item);
// The 3D icon model (tod_item.bin) of an item id, -1: none known. The civilians' item records carry Hod2's item models, whose textures
// do not exist in the TOD data (they draw white), so a civilian holds the icon of the pickup card instead.
int TypingOriginalIconModel(int item);
}
