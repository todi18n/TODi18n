#pragma once

// Read-only view of Tod_e.exe for data tables (texture descriptors, etc.), addressed by VA.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "texture.h"

namespace game {

class ExeImage {
public:
    bool Load(const std::string& path);

    bool Read(uint32_t va, void* out, size_t size) const;
    uint8_t U8(uint32_t va) const;     // helper added in phase 3 (core)
    float F32(uint32_t va) const;      // helper added in phase 3 (core)
    uint32_t U32(uint32_t va) const;
    int16_t S16(uint32_t va) const;
    std::string CStr(uint32_t va, size_t maxLen = 64) const;  // empty if not a mapped ASCII string
    bool InData(uint32_t va) const;  // inside .rdata/.data

private:
    struct Section { uint32_t va, vsize, rawOffset, rawSize; bool data; };
    std::vector<uint8_t> file_;
    std::vector<Section> sections_;
    uint32_t imageBase_ = 0;
};

// Port event mode (World::cfg.eventMode: 0..5 stages, 6 training, 7 typing drill, 8 tutorial, 9 ending, 10 adv, 11 adv2)
// -> Tod_e stage mode DAT_00A0C3E8 (index of 0x005922FC / 0x00592334 / 0x005B3F94 / 0x005E45B0):
// 6 -> 6 (tra: the arcade's Training Mode, Tod_e 0x494531 sets chapter 6), 7 -> 9 (copy of stage 1, the Drill), 8 -> 8 (les), 9 -> 11,
// 10 -> 12, 11 -> 13; 0..5 unchanged.
// (phase 3 core helper; the port keeps its own event mode numbering)
inline int TodEventMode(int portMode) {
    static const int kMap[12] = { 0, 1, 2, 3, 4, 5, 6, 9, 8, 11, 12, 13 };
    return portMode >= 0 && portMode < 12 ? kMap[portMode] : portMode;
}

// Texture file tables (see notes/formats.md).
struct TextureFileEntry {
    int index;
    std::string name;       // file in tex\ (e.g. "common.bin")
    uint32_t descTable;     // VA of 16-byte descriptors
    int count;
};

std::vector<TextureFileEntry> ListTextureFiles(const ExeImage& exe);

// Static 16-colour ARGB1555 palette banks (Tod_e table 0x005B48E0, passed to FUN_004bee10 by FUN_004873d0).
std::vector<std::array<uint16_t, 16>> LoadPaletteBanks(const ExeImage& exe);
TextureDesc ReadTextureDesc(const ExeImage& exe, const TextureFileEntry& f, int i);

}  // namespace game
