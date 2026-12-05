#pragma once
// Options > Sound settings (todi18n's list, ported): the volume of twelve groups of sounds, each off or 10..100 %.
#include <array>
#include <cstdint>
#include <string>

namespace game {
constexpr int kTypingSoundGroups = 12;
enum TypingSoundGroup : int { kGroupMenu, kGroupGun, kGroupImpact, kGroupZombie, kGroupStep, kGroupVoice, kGroupTyping, kGroupDamage, kGroupResult, kGroupBoss, kGroupOther, kGroupMusic, kGroupNone = -1 };
extern const char* const kTypingSoundGroupLabels[kTypingSoundGroups];   // "Menu sound volume" ...
extern const char* const kTypingSoundGroupKeys[kTypingSoundGroups];     // settings file keys: menusound, gunsound ...
// The group of a TOD sound (id with kTypingSoundFlag, as the world plays it): music (0x1xxxxxxx) and the voice table (0x2xxxxxxx)
// by id range, sound effects by tools/make_sound_groups.py's table, every other sound effect is kGroupOther (ambience and the rest); kGroupNone for ids without the flag.
int TypingSoundGroupOf(uint32_t id);
// The sound played when the group's level changes (a TOD sound id with the flag), 0 for music.
uint32_t TypingSoundGroupSample(int group);
// Reads the group levels (keys menusound ... music, values 0..10) from a typing settings file; keys that are missing keep `levels`.
void TypingSoundLevelsLoad(const std::string& iniPath, std::array<int, kTypingSoundGroups>& levels);
}  // namespace game
