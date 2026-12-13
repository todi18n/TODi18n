// game::SaveData - the original's persistent block 0x009C9120 (save_data.h; the old modes note (removed) section 2).

#include "game/save_data.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace game {

namespace {

uint32_t ReadU32(const std::vector<uint8_t>& b, size_t off) {
    uint32_t v = 0;
    if (off + 4 <= b.size()) memcpy(&v, &b[off], 4);
    return v;
}

}  // namespace

namespace {
uint32_t Checksum(const uint8_t* d, int n) {  // 0x004A06C0
    uint32_t s = 0;
    for (int i = 0; i < n; ++i) s -= d[i];
    return s;
}
}  // namespace

// Tod_e keeps its own save format in four data files (pol/bg_adv19.bin, ...: 2816 bytes each, scrambler and layout differ
// from the Hod2 block this class models), so there is nothing to decode: the port starts from the defaults and keeps its
// own copy (LoadNative / SaveNative).
bool SaveData::LoadOriginal(const std::string&, const ExeImage& exe, std::string* why) {
    if (why) *why = "the original Tod_e save files are not read; starting from defaults";
    Defaults(exe);
    return false;
}

// The settings part of the defaults (Hod2 0x00401130). Tod_e has no such table (checked: none of the Hod2 bytes at
// 0x4C42A0..0x4C4368 exist in it), so the values the port always started from are literals.
void SaveData::DefaultSettings(const ExeImage&) {
    if (raw_.size() != kSize) raw_.assign(kSize, 0);
    SetU8(0x009C9F20, 2);  // difficulty
    SetU8(0x009C9F25, 5);  // credits
    SetU8(0x009C9F28, 0);
    SetU8(0x009C9F21, 2);  // lives setting
    static const uint32_t kPlayer[2][0x14] = { { 0x4, 0x0, 0x0, 0x0, 0x2, 0x4, 0x4002, 0x400, 0x8000, 0x0, 0x4, 0x2, 0x1, 0x400, 0x0, 0x4, 0x2, 0x0, 0x0, 0x0 },
                                               { 0x40000, 0x0, 0x0, 0x0, 0x0, 0x40000, 0x40020000, 0x4000000, 0x80000000, 0x0, 0x40000, 0x20000, 0x10000, 0x4000000, 0x0, 0x40000, 0x20000, 0x0, 0x0, 0x0 } };
    static const uint32_t kTail[5] = { 0xf00000, 0x1e0, 0x1400000, 0x280, 0xf00000 };
    for (int p = 0; p < 2; ++p) {  // the players' crosshair / calibration defaults
        const uint32_t b = 0x009C9F64 + static_cast<uint32_t>(p) * 0x7C;
        SetU8(b - 4, 0);
        SetS32(b, 0x3F000000);
        for (int k = 0; k < 0x14; ++k) SetS32(b + 4 + 4 * k, static_cast<int32_t>(kPlayer[p][k]));
        SetS32(b + 0x54, 0x1400000);
        SetS32(b + 0x58, 0x280);
        for (int k = 0; k < 5; ++k) SetS32(b + 0x5C + 4 * k, static_cast<int32_t>(kTail[k]));
    }
}

void SaveData::Defaults(const ExeImage& exe) {
    raw_.assign(kSize, 0);  // no default ranking tables in Tod_e (the Hod2 ones are not among its data): empty
    SetU8(0x009C9F22, 1);
    SetU8(0x009C9F23, 1);
    SetU8(0x009C9F27, 1);
    SetU8(0x009C9F3D + 3, 1);  // starting items 3, 7, 16
    SetU8(0x009C9F44, 1);
    SetU8(0x009C9F4D, 1);
    SetU8(0x009CA05A, 0x90);
    SetU8(0x009CA05B, 0xC0);
    SetU8(0x009CA058, 7);
    SetU8(0x009CA05F, 7);
    DefaultSettings(exe);
}

int32_t SaveData::S32(uint32_t va) const {
    int32_t v = 0;
    if (In(va, 4)) memcpy(&v, &raw_[va - kBase], 4);
    return v;
}

void SaveData::SetS32(uint32_t va, int32_t v) {
    if (In(va, 4)) memcpy(&raw_[va - kBase], &v, 4);
}

RankEntry SaveData::Entry(int table, int i) const {
    RankEntry e;
    const uint32_t va = kRankings + static_cast<uint32_t>(table * 0xA0 + i * 0x10);
    if (!In(va, 16)) return e;
    memcpy(e.name, &raw_[va - kBase], 4);
    e.b4 = S8(va + 4);
    e.b5 = S8(va + 5);
    memcpy(&e.pad, &raw_[va - kBase + 6], 2);
    e.score = S32(va + 8);
    e.c = S32(va + 12);
    return e;
}

void SaveData::SetEntry(int table, int i, const RankEntry& e) {
    const uint32_t va = kRankings + static_cast<uint32_t>(table * 0xA0 + i * 0x10);
    if (!In(va, 16)) return;
    memcpy(&raw_[va - kBase], e.name, 4);
    SetU8(va + 4, static_cast<uint8_t>(e.b4));
    SetU8(va + 5, static_cast<uint8_t>(e.b5));
    memcpy(&raw_[va - kBase + 6], &e.pad, 2);
    SetS32(va + 8, e.score);
    SetS32(va + 12, e.c);
}

// The port's file: "TODI18N1" + the block (plain) + the checksum of 0x004A06C0
bool SaveData::LoadNative(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() != 8 + kSize + 4 || memcmp(b.data(), "TODI18N1", 8) != 0) return false;
    if (ReadU32(b, 8 + kSize) != Checksum(b.data() + 8, static_cast<int>(kSize))) return false;
    raw_.assign(b.begin() + 8, b.begin() + 8 + kSize);
    return true;
}

bool SaveData::SaveNative(const std::string& path) const {
    if (path.empty() || raw_.size() != kSize) return false;
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write("TODI18N1", 8);
    out.write(reinterpret_cast<const char*>(raw_.data()), kSize);
    const uint32_t s = Checksum(raw_.data(), static_cast<int>(kSize));
    out.write(reinterpret_cast<const char*>(&s), 4);
    return static_cast<bool>(out);
}
std::vector<uint8_t> SaveData::NativeBytes() const {
    if (raw_.size() != kSize) return {};
    std::vector<uint8_t> out{'H','O','T','D','2','R','E','1'};
    out.insert(out.end(), raw_.begin(), raw_.end());
    const uint32_t sum = Checksum(raw_.data(), static_cast<int>(kSize));
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(sum >> (i * 8)));
    return out;
}

}  // namespace game
