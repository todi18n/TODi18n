// Sound settings groups (typing_sound_groups.h): the table made by tools/make_sound_groups.py and the id ranges.
#include <cstdio>
#include "game/sound_table.h"
#include "game/typing_sound_groups.h"
using namespace game;
static int g_failures = 0;
#define EXPECT(c) do { if (!(c)) { ++g_failures; std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
int main() {
    const uint32_t F = kTypingSoundFlag;
    EXPECT(TypingSoundGroupOf(0x5517A9) == kGroupNone);                    // no flag: not a TOD sound
    EXPECT(TypingSoundGroupOf(0x5517A9 | F) == kGroupTyping);              // COMMON2\\MISINPUT1: the mistype sound
    EXPECT(TypingSoundGroupOf(0x121A9 | F) == kGroupMenu);                 // START_COIN\\START1
    EXPECT(TypingSoundGroupOf(0x116A9 | F) == kGroupImpact);               // COMMON\\BLOOD01
    EXPECT(TypingSoundGroupOf(0x1917A9 | F) == kGroupZombie);
    EXPECT(TypingSoundGroupOf(0x10000001u | F) == kGroupMusic);            // BGM ids
    EXPECT(TypingSoundGroupOf(0x20000005u | F) == kGroupVoice);            // the voice table
    EXPECT(TypingSoundGroupOf(0x7FFFA9 | F) == kGroupOther);               // an effect the table does not list: the rest
    for (int g = 0; g < kTypingSoundGroups; ++g) {
        EXPECT(kTypingSoundGroupLabels[g] && kTypingSoundGroupKeys[g]);
        if (g != kGroupMusic) EXPECT(TypingSoundGroupSample(g) != 0);       // every group but music has a sound to hear
        else EXPECT(TypingSoundGroupSample(g) == 0);
        if (g != kGroupMusic && g != kGroupVoice) EXPECT(TypingSoundGroupOf(TypingSoundGroupSample(g)) == g || g == kGroupOther);
    }
    if (g_failures == 0) std::printf("typing_sound_groups_test: ok\n");
    return g_failures ? 1 : 0;
}
