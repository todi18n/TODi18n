#include "game/typing_sound_groups.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include "game/sound_table.h"

namespace game {
const char* const kTypingSoundGroupLabels[kTypingSoundGroups] = {"Menu sound volume", "Gunshot sound volume", "Impact sound volume",
    "Zombie groan volume", "Footstep volume", "Voice volume", "Typing sound volume", "Damage sound volume", "Result screen volume", "Boss and weapon volume", "Ambient and other volume", "Music volume"};
const char* const kTypingSoundGroupKeys[kTypingSoundGroups] = {"menusound", "gunsound", "impactsound", "zombiesound", "stepsound", "voicesound", "typingsound", "damagesound", "resultsound", "bosssound", "othersound", "music"};

namespace {
struct Entry { uint32_t id; int group; };
#include "game/typing_sound_groups_samples.inc"
constexpr Entry kEntries[] = {
#include "game/typing_sound_groups.inc"
};
constexpr uint32_t kSamples[kTypingSoundGroups] = {TYPING_SOUND_SAMPLES};
}  // namespace

int TypingSoundGroupOf(uint32_t id) {
    if (!(id & kTypingSoundFlag)) return kGroupNone;
    const uint32_t plain = id & ~kTypingSoundFlag;
    if ((plain >> 28) == 1) return kGroupMusic;
    if ((plain >> 28) == 2) return kGroupVoice;
    const auto at = std::lower_bound(std::begin(kEntries), std::end(kEntries), plain, [](const Entry& e, uint32_t v) { return e.id < v; });
    return at != std::end(kEntries) && at->id == plain ? at->group : kGroupOther;   // not listed: the mistype sound, key clicks, ambience ...
}
uint32_t TypingSoundGroupSample(int group) {
    return group >= 0 && group < kTypingSoundGroups && kSamples[group] ? (kSamples[group] | kTypingSoundFlag) : 0;
}
void TypingSoundLevelsLoad(const std::string& iniPath, std::array<int, kTypingSoundGroups>& levels) {
    std::ifstream in(iniPath);
    std::string line;
    while (std::getline(in, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        for (int g = 0; g < kTypingSoundGroups; ++g) {
            if (line.compare(0, equal, kTypingSoundGroupKeys[g]) != 0) continue;
            try { levels[size_t(g)] = std::clamp(std::stoi(line.substr(equal + 1)), 0, 10); } catch (...) { continue; }   // a malformed level keeps the default
        }
    }
}
}  // namespace game
