// Native port of tools/import_typing_reference.py (+ typing_layouts, typing_civilian, typing_name_font): builds typing_reference.bank
// (TOTDREF1, version 6) from a pristine US Typing of the Dead folder.  The output is byte-identical to the Python importer's.
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

#include "game/prs.h"
#include "setup_core.h"
#include "sha256.h"

namespace setup {
namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void Fail(const std::string& m) { throw Error(m); }

// ---- typing_layouts.py: addresses in the pristine Tod_e.exe ----
constexpr const char* kExeSha256 = "5ae3647395e9be6fe2a38ec0014ef75a4ff379f5c0fb7563177b4b4eac656082";
constexpr uint32_t kExeTimestamp = 0x3B5B8887;
constexpr uint32_t POL_NAMES = 0x4EFB78, TEX_NAMES = 0x4F0108, MOTION_NAMES = 0x4F09A0, CAMERA_NAMES = 0x4F0A68;
constexpr uint32_t MOTION_IDS = 0x500B78, MOTION_COUNTS = 0x500C40, CAMERA_IDS = 0x4DAC40, CAMERA_COUNTS = 0x4DACA0;
constexpr uint32_t MODEL_IDS = 0x508688, MODEL_COUNTS = 0x508F20, MODEL_CANONICAL = 0x509370;
constexpr uint32_t TEXTURE_DESCRIPTORS = 0x5872C8, TEXTURE_COUNTS = 0x587B60, PALETTES = 0x5B48E0, ROUTES = 0x5E45B0;
constexpr uint32_t SPRITE_FILES = 0x5BC050, SPRITE_TEXTURES = 0x5BFE20, SPRITE_COUNT = 0xF74;
constexpr uint32_t PALETTE_CATEGORY = 0x492D84, PALETTE_RULES = 0x492D10;
constexpr uint32_t REWARD_MODELS = 0x592770, REWARD_SPRITES = 0x592718, REWARD_RECORDS = 0x5927C8;
constexpr uint32_t SE_TABLE = 0x5CA658, VOICE_TABLE = 0x5C3DB8, BGM_TABLE = 0x5C3CC0, BGM_ALT_TABLE = 0x5C3D68;
constexpr uint32_t SOUND_LOOPS = 0x5CE9C8, SOUND_OFFS = 0x5CEA80;
constexpr uint32_t DIALOGUE_CHOICES = 0x5958F8, DIALOGUE = 0x593FD8, DIALOGUE_RECORDS = 0x595EB0, DIALOGUE_SEGMENTS = 0x59BC70, GLYPH_MAP = 0x4DBCF8;
constexpr uint32_t NAME_GLYPH_INDEX = 0x592878, PUNCTUATION = 0x5AFDD8, PUNCTUATION_CODES = 0x5AFDF4, OUTLINE_DX = 0x4F13C4, OUTLINE_DY = 0x4F13CC;
constexpr uint32_t CIVILIAN_BASE = 0x50E400, CIVILIAN_END = 0x512F30, CIVILIAN_COUNT = 68;
constexpr uint32_t CIVILIAN_CALLBACKS[4] = {0x482520, 0x4825C0, 0x4826A0, 0x4826E0};
constexpr uint32_t CIVILIAN_NAMESPACE = 0x02000000;
constexpr int TITLE_FILE = 428;
constexpr uint32_t SOURCE_COMMON = 0x0CEB5800, SOURCE_STAGE = 0x0CEB5A00;
constexpr uint32_t VERSION = 6, WORDMARK_FILE = 0x10301, FONT_FILE = 0x10300, FONT_TEXTURE = 0x70000000;

struct StageRow { uint32_t mode; const char* file; uint32_t vm; };
constexpr StageRow STAGES[] = {{0, "st1evtbl.bin", 0}, {1, "st2evtbl.bin", 1}, {2, "st3evtbl.bin", 2}, {3, "st4evtbl.bin", 3},
                               {4, "st5evtbl.bin", 4}, {5, "st6evtbl.bin", 5}, {7, "trnevtbl.bin", 7}, {9, "endevtbl.bin", 11},
                               {6, "traevtbl.bin", 6}, {8, "lesevtbl.bin", 8}, {10, "advevtbl.bin", 12}, {11, "adv2evtbl.bin", 13}};

const char* const kBankResources[] = {
#include "bank_resources.inc"
};

Bytes ReadFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) Fail("cannot read " + p.string());
    return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// ---- little-endian helpers ----
uint32_t Le32(const Bytes& b, size_t at) {
    if (at + 4 > b.size()) Fail("read past the end of a file");
    return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}
uint16_t Le16(const Bytes& b, size_t at) {
    if (at + 2 > b.size()) Fail("read past the end of a file");
    return uint16_t(b[at] | b[at + 1] << 8);
}
void Put32(Bytes& b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (8 * i)); }

// ---- the executable's memory image (Executable in the importer) ----
struct Executable {
    uint32_t base = 0;
    Bytes image;
    std::string sha256;

    explicit Executable(const fs::path& path) {
        const Bytes raw = ReadFile(path);
        Sha256 h; h.Update(raw.data(), raw.size()); sha256 = h.Hex();
        if (sha256 != kExeSha256) Fail("Tod_e.exe is not the pristine English PC build (sha256 5ae36473...) the importer's tables describe");
        const uint32_t pe = Le32(raw, 0x3C);
        if (Le32(raw, pe + 8) != kExeTimestamp) Fail("unexpected Tod_e.exe PE timestamp");
        const uint32_t sections = Le16(raw, pe + 6), optional = Le16(raw, pe + 20);
        base = Le32(raw, pe + 24 + 28);
        const uint32_t size = Le32(raw, pe + 24 + 56), headers = Le32(raw, pe + 24 + 60);
        image.assign(size, 0);
        std::copy_n(raw.begin(), std::min<size_t>(headers, raw.size()), image.begin());
        for (uint32_t i = 0; i < sections; ++i) {
            const size_t o = pe + 24 + optional + size_t(i) * 40;
            const uint32_t virtualSize = Le32(raw, o + 8), va = Le32(raw, o + 12), rawSize = Le32(raw, o + 16), rawAt = Le32(raw, o + 20);
            const uint32_t n = virtualSize ? std::min(rawSize, virtualSize) : rawSize;
            if (size_t(va) + n > image.size() || size_t(rawAt) + n > raw.size()) Fail("bad PE section");
            std::copy_n(raw.begin() + rawAt, n, image.begin() + va);
        }
    }
    size_t Off(uint32_t va, size_t n) const {
        if (va < base || size_t(va - base) + n > image.size()) Fail("address outside Tod_e.exe image");
        return va - base;
    }
    uint32_t U32(uint32_t va) const { return Le32(image, Off(va, 4)); }
    int16_t I16(uint32_t va) const { return int16_t(Le16(image, Off(va, 2))); }
    uint8_t U8(uint32_t va) const { return image[Off(va, 1)]; }
    Bytes Span(uint32_t va, size_t n) const { const size_t o = Off(va, n); return Bytes(image.begin() + o, image.begin() + o + n); }
    std::vector<int16_t> Shorts(uint32_t va, int count) const {
        std::vector<int16_t> v;
        for (int i = 0; i < count; ++i) v.push_back(I16(va + uint32_t(i) * 2));
        return v;
    }
    // up to 128 bytes, "" when outside the image (Executable.string)
    std::string String(uint32_t va) const {
        if (va < base || va >= base + image.size()) return "";
        std::string s;
        for (size_t o = va - base; o < image.size() && s.size() < 128 && image[o]; ++o) s += char(image[o]);
        return s;
    }
    std::map<int, std::string> Names(uint32_t table, int maximum = 1024) const {
        std::map<int, std::string> out;
        int misses = 0;
        for (int i = 1; i < maximum; ++i) {
            const std::string name = String(U32(table + uint32_t(i) * 4));
            if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".bin") == 0) { out[i] = name; misses = 0; }
            else if (++misses == 8) break;
        }
        return out;
    }
};

// ---- output writer ----
struct Out {
    Bytes b;
    void Raw(const Bytes& d) { b.insert(b.end(), d.begin(), d.end()); }
    void Raw(const std::string& d) { b.insert(b.end(), d.begin(), d.end()); }
    void Word(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
    void Blob(const Bytes& d) { Word(uint32_t(d.size())); Raw(d); }
    void Blob(const std::string& d) { Word(uint32_t(d.size())); Raw(d); }
};

struct Resource {
    uint32_t kind, fileId;
    std::string name;
    Bytes data;
    std::vector<uint32_t> models;
    Bytes textures, texturePalettes, canonical;
};

// A size-prefixed PRS stream of literals only (typing_name_font.py / prepare_wordmark).
Bytes LiteralPrs(const Bytes& raw) {
    Bytes out;
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(raw.size() >> (8 * i)));
    for (size_t i = 0; i < raw.size(); i += 8) {
        out.push_back(0xFF);
        out.insert(out.end(), raw.begin() + i, raw.begin() + std::min(raw.size(), i + 8));
    }
    out.insert(out.end(), {0x02, 0x00, 0x00});
    return out;
}

Bytes Descriptor(int16_t w, int16_t h, uint32_t fmt, uint32_t offset, uint32_t texture) {
    Out o;
    o.b.push_back(uint8_t(w)); o.b.push_back(uint8_t(w >> 8)); o.b.push_back(uint8_t(h)); o.b.push_back(uint8_t(h >> 8));
    o.Word(fmt); o.Word(offset); o.Word(texture);
    return o.b;
}

// ---- palette selection of sprite texture files (source_palette) ----
int SourcePaletteRule(const Executable& exe, int file, int index) {
    if (!(0x164 <= file && file <= 0x222)) return 0;
    const int category = exe.U8(PALETTE_CATEGORY + uint32_t(file - 0x164));
    const uint32_t rule = exe.U32(PALETTE_RULES + uint32_t(category) * 4);
    static const std::map<uint32_t, int> constants = {{0x492B63, 1}, {0x492B69, 33}, {0x492B7C, 10}, {0x492B82, 11}, {0x492C4E, 20}, {0x492C54, 27},
                                                      {0x492C67, 26}, {0x492CE1, 48}, {0x492CE7, 52}, {0x492CED, 53}, {0x492CF3, 54}, {0x492CF9, 55},
                                                      {0x492CFF, 56}, {0x492D05, 57}, {0x492D0B, 0}, {0x492CC7, 45}};
    static const std::map<uint32_t, uint32_t> tables = {{0x492B6F, 0x5BC008}, {0x492BAD, 0x5BBFEC}, {0x492C0A, 0x5BBFE4}, {0x492C5A, 0x5BBF88}};
    if (auto c = constants.find(rule); c != constants.end()) return c->second;
    if (auto t = tables.find(rule); t != tables.end()) return exe.U8(t->second + uint32_t(index));
    switch (rule) {
        case 0x492B88: return index > 109 ? 13 : 43;
        case 0x492B9C: return index == 17 ? 16 : 0;
        case 0x492BBA: return index == 23 ? 16 : 0;
        case 0x492BCB: return index <= 13 ? 19 : 0;
        case 0x492BDC: return index <= 6 ? 16 : 0;
        case 0x492BED: return (index == 3 || index == 5 || index == 6) ? 18 : 0;
        case 0x492C17: return index == 1 ? 49 : (44 <= index && index <= 56) ? 50 : (3 <= index && index <= 15) ? 51 : 0;
        case 0x492C6D: return std::min(32, 28 + index / 75);
        case 0x492CCD: return (43 <= index && index <= 56) ? 47 : 0;
    }
    Fail("unsupported palette rule");
}
int SourcePalette(const Executable& exe, int file, int index) { return file < 0x164 ? 0 : SourcePaletteRule(exe, file, index) + 1; }

// ---- typing_civilian.py ----
void PrepareCivilian(const Executable& exe, const std::set<int>& motionIds, Bytes& data, std::vector<uint32_t>& roots) {
    const uint32_t base = CIVILIAN_BASE, end = CIVILIAN_END;
    data = exe.Span(base, end - base);
    std::vector<uint32_t> rootAddresses;
    for (uint32_t i = 0; i < CIVILIAN_COUNT; ++i) rootAddresses.push_back(exe.U32(end + i * 4));
    static const std::set<uint32_t> three = {0, 5, 0xD, 0x13, 0x16, 0x1A, 0x1F, 0x21, 0x24, 0x25, 0x26};
    std::set<uint32_t> seen;
    const auto put = [&](uint32_t address, uint32_t value) {
        if (!(base <= address && address <= end - 4)) Fail("civilian program operand outside bank");
        Put32(data, address - base, value);
    };
    const auto pointer = [&](uint32_t address) {
        const uint32_t value = exe.U32(address);
        if (base <= value && value < end) put(address, CIVILIAN_NAMESPACE + value - base);
        else if ((value & 0xFFF80000) == 0x0CE80000) put(address, value + 0xF3AC1A00);
        else if (value != 0 && value != 1 && value != 0xFFFFFFFE && value != 0xFFFFFFFF) Fail("civilian_data_pointer issue");
    };
    std::vector<uint32_t> pending = rootAddresses;
    for (size_t at = 0; at < pending.size(); ++at) {
        uint32_t address = pending[at];
        bool finished = false;
        for (int step = 0; step < 4096; ++step) {
            if (seen.count(address)) { finished = true; break; }
            if (!(base <= address && address <= end - 8)) Fail("civilian_program_bounds issue");
            seen.insert(address);
            const uint32_t op = exe.U32(address);
            if (op > 0x2D) Fail("civilian_program_opcode issue");
            uint32_t length = op == 1 ? 16 : three.count(op) ? 12 : 8;
            if (op == 0 || op == 1) {
                const uint32_t motion = exe.U32(address + 4);   // unsigned, as the importer compares it
                if (motion > 0x7FFFFFFF || !motionIds.count(int(motion))) Fail("civilian_program_motion issue");
            } else if (op == 0x10) {
                const uint32_t callback = exe.U32(address + 4);
                if (callback != 0 && std::find(std::begin(CIVILIAN_CALLBACKS), std::end(CIVILIAN_CALLBACKS), callback) == std::end(CIVILIAN_CALLBACKS))
                    Fail("civilian_program_callback issue");
                length = callback == 0x4826A0 ? 12 : callback == 0x4826E0 ? 20 : 8;
            } else if (op == 5 || op == 6 || op == 0xE || op == 0xF || op == 0x18 || op == 0x1E || op == 0x22 || op == 0x26) {
                if (op == 0xE || op == 0xF || op == 0x1E) { if (const uint32_t t = exe.U32(address + 4)) pending.push_back(t); }
                pointer(address + 4);
            } else if (op == 0x1F) {
                for (uint32_t operand : {4u, 8u}) if (const uint32_t t = exe.U32(address + operand)) pending.push_back(t);
                pointer(address + 4);
                pointer(address + 8);
            } else if (op == 0x24) {
                pointer(address + 8);
            } else if (op == 0x2B) {
                length = 24;
            }
            if (address + length > end) Fail("civilian_program_bounds issue");
            if (op == 0x2D) { finished = true; break; }
            address += length;
        }
        if (!finished) Fail("civilian_program_limit issue");
    }
    for (uint32_t a : rootAddresses) roots.push_back(CIVILIAN_NAMESPACE + a - base);
}

// ---- typing_name_font.py ----
void PrepareNameFont(const Executable& exe, const fs::path& root, Resource& resource, std::vector<std::pair<uint32_t, uint32_t>>& sprites) {
    const Bytes font = ReadFile(root / "word" / "font.bin");
    const Bytes punctuation = exe.Span(PUNCTUATION, 26), codes = exe.Span(PUNCTUATION_CODES, 52);
    int dx[8], dy[8];
    for (int i = 0; i < 8; ++i) { dx[i] = int8_t(exe.U8(OUTLINE_DX + i)); dy[i] = int8_t(exe.U8(OUTLINE_DY + i)); }
    std::vector<uint16_t> atlas(512 * 256, 0);
    for (int character = 32; character < 128; ++character) {
        int code;
        if (48 <= character && character <= 57) code = 0x824F + character - 48;
        else if (65 <= character && character <= 90) code = 0x8260 + character - 65;
        else if (97 <= character && character <= 122) code = 0x8281 + character - 97;
        else {
            const auto it = std::find(punctuation.begin(), punctuation.end(), uint8_t(character));
            if (it == punctuation.end()) continue;
            const size_t index = size_t(it - punctuation.begin());
            code = codes[index * 2] << 8 | codes[index * 2 + 1];
        }
        const int index = exe.I16(NAME_GLYPH_INDEX + uint32_t(code) * 2);
        if (index <= 0) continue;
        const size_t start = 16 + size_t(index) * 32;
        if (start + 144 > font.size()) Fail("name glyph runs past font.bin");
        std::array<uint16_t, 1024> glyph{};
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 24; ++x) {
                const int value = (font[start + size_t(y) * 6 + size_t(x / 4)] >> (6 - 2 * (x % 4))) & 3;
                if (value == 0) continue;
                const int gray = value == 1 ? (0x55 & 31) : value == 2 ? (0xAA & 31) : 31;
                const uint16_t pixel = uint16_t(0x8000 | (gray << 10) | (gray << 5) | gray);
                const int gx = x + 2, gy = y + 2;
                glyph[size_t(gy * 32 + gx)] = pixel;
                for (int k = 0; k < 8; ++k) glyph[size_t((gy + dy[k]) * 32 + gx + dx[k])] |= 0x8000;
            }
        const int column = (character - 32) % 16, row = (character - 32) / 16;
        for (int y = 0; y < 32; ++y) std::copy_n(glyph.begin() + y * 32, 32, atlas.begin() + (row * 32 + y) * 512 + column * 32);
    }
    Bytes raw;
    for (uint16_t v : atlas) { raw.push_back(uint8_t(v)); raw.push_back(uint8_t(v >> 8)); }
    resource = Resource{1, FONT_FILE, "typing_name_font.bin", LiteralPrs(raw), {}, Descriptor(512, 256, 0x900, 0, FONT_TEXTURE), Bytes{0}, {}};
    sprites.assign(96, {FONT_FILE, FONT_TEXTURE});
}

// ---- prepare_wordmark ----
void PrepareWordmark(const Executable& exe, const fs::path& root, Resource& resource, std::pair<uint32_t, uint32_t>& sprite) {
    if (exe.String(exe.U32(TEX_NAMES + TITLE_FILE * 4)) != "scr_title.bin") Fail("unexpected English PC title resource");
    const Bytes packed = ReadFile(root / "tex" / "scr_title.bin");
    const uint32_t rawSize = Le32(packed, 0);
    Bytes raw(rawSize);
    if (game::DecompressPrsSafe(packed.data() + 4, packed.size() - 4, raw.data(), raw.size()) != int(rawSize)) Fail("invalid original title texture stream");
    const uint32_t descriptors = exe.U32(TEXTURE_DESCRIPTORS + TITLE_FILE * 4);
    std::vector<uint16_t> pixels(640 * 512, 0);
    for (int strip = 0; strip < 5; ++strip) {
        const uint32_t d = descriptors + uint32_t(86 + strip) * 16;
        const int16_t width = exe.I16(d), height = exe.I16(d + 2);
        const uint32_t fmt = exe.U32(d + 4), offset = exe.U32(d + 8), texture = exe.U32(d + 12);
        if (width != 128 || height != 512 || fmt != 0x902 || texture != uint32_t(5236 + strip)) Fail("unexpected English PC logo strip descriptor");
        // layout 9: rectangle, linear 16-bit texels
        if (size_t(offset) + 128 * 512 * 2 > raw.size()) Fail("title strip outside texture");
        for (int y = 0; y < 512; ++y) {
            const size_t at = size_t(y) * 640 + size_t(strip) * 128;
            for (int x = 0; x < 128; ++x) pixels[at + size_t(x)] = Le16(raw, offset + (size_t(511 - y) * 128 + size_t(x)) * 2);
        }
    }
    // flood the alpha component of the title character that lies beyond the wordmark's right edge
    long seed = -1;
    for (int y = 0; y < 512 && seed < 0; ++y)
        for (int x = 512; x < 640; ++x)
            if (pixels[size_t(y) * 640 + size_t(x)] >> 12) { seed = y * 640 + x; break; }
    if (seed < 0) Fail("original title character component not found");
    std::vector<char> removed(640 * 512, 0);
    std::vector<long> pending{seed};
    removed[size_t(seed)] = 1;
    for (size_t i = 0; i < pending.size(); ++i) {
        const long x = pending[i] % 640, y = pending[i] / 640;
        for (int k = 0; k < 8; ++k) {
            static const int ox[8] = {-1, 1, 0, 0, -1, 1, -1, 1}, oy[8] = {0, 0, -1, 1, -1, -1, 1, 1};
            const long nx = x + ox[k], ny = y + oy[k];
            if (nx < 0 || nx >= 640 || ny < 0 || ny >= 512) continue;
            const size_t index = size_t(ny * 640 + nx);
            if (!removed[index] && (pixels[index] >> 12)) { removed[index] = 1; pending.push_back(long(index)); }
        }
    }
    long minX = 640, minY = 512, maxX = -1, maxY = -1;
    for (long p : pending) { minX = std::min(minX, p % 640); maxX = std::max(maxX, p % 640); minY = std::min(minY, p / 640); maxY = std::max(maxY, p / 640); }
    if (pending.size() != 19619 || minX != 434 || minY != 1 || maxX + 1 != 589 || maxY + 1 != 317) Fail("unexpected English PC character alpha component");
    for (long p : pending) pixels[size_t(p)] = 0;
    int handPixels = 0;
    static const int rects[3][4] = {{386, 55, 487, 85}, {428, 85, 487, 94}, {464, 94, 487, 101}};
    for (const auto& r : rects)
        for (int y = r[1]; y < r[3]; ++y)
            for (int x = r[0]; x < r[2]; ++x) {
                const size_t index = size_t(y) * 640 + size_t(x);
                handPixels += (pixels[index] >> 12) != 0;
                pixels[index] = 0;
            }
    if (handPixels != 1489) Fail("unexpected English PC attached-hand alpha pixels");
    long vminX = 640, vminY = 512, vmaxX = -1, vmaxY = -1;
    for (size_t i = 0; i < pixels.size(); ++i)
        if (pixels[i] >> 12) {
            const long x = long(i % 640), y = long(i / 640);
            vminX = std::min(vminX, x); vmaxX = std::max(vmaxX, x); vminY = std::min(vminY, y); vmaxY = std::max(vmaxY, y);
        }
    if (vminX != 9 || vminY != 17 || vmaxX + 1 != 498 || vmaxY + 1 != 321) Fail("unexpected English PC wordmark bounds");
    constexpr int width = 512, height = 320;
    Bytes output(size_t(width) * height * 2, 0);
    for (size_t i = 0; i < pixels.size(); ++i)
        if (pixels[i] >> 12) {
            const long x = long(i % 640) - 9, y = long(i / 640) - 17;
            const size_t at = (size_t(height - 1 - y) * width + size_t(x)) * 2;
            output[at] = uint8_t(pixels[i]); output[at + 1] = uint8_t(pixels[i] >> 8);
        }
    resource = Resource{1, WORDMARK_FILE, "typing_wordmark.bin", LiteralPrs(output), {}, Descriptor(width, height, 0x902, 0, 0x70000001), Bytes{0}, {}};
    sprite = {WORDMARK_FILE, 0x70000001};
}

// ---- prepare_audio ----
struct AudioEntry { uint32_t sound, flags; std::string path; };

std::string CleanPath(std::string path) {
    std::string out, part;
    const auto flush = [&] { if (!part.empty()) { if (!out.empty()) out += '/'; out += part; part.clear(); } };
    for (char c : path) {
        if (c == '\\' || c == '/') flush();
        else part += char(std::tolower(static_cast<unsigned char>(c)));
    }
    flush();
    return out;
}

void PrepareAudio(const Executable& exe, const fs::path& root, std::vector<AudioEntry>& entries, std::vector<Bytes>& dialogue) {
    std::set<std::string> present;
    for (const auto& e : fs::recursive_directory_iterator(root / "sound"))
        if (e.is_regular_file()) present.insert(CleanPath(e.path().lexically_relative(root / "sound").generic_string()));
    const auto text = [&](uint32_t address, size_t size) {
        const Bytes b = exe.Span(address, size);
        std::string s;
        for (uint8_t c : b) { if (!c) break; s += char(c); }
        return s;
    };
    std::vector<uint32_t> loops, offs;
    for (auto [base, values] : {std::pair<uint32_t, std::vector<uint32_t>*>{SOUND_LOOPS, &loops}, {SOUND_OFFS, &offs}}) {
        bool terminated = false;
        for (uint32_t i = 0; i < 128; ++i) {
            const uint32_t v = exe.U32(base + i * 4);
            if (v == 0xFFFFFFFF) { terminated = true; break; }
            values->push_back(v);
        }
        if (!terminated) Fail("unterminated original sound loop table");
    }
    const auto contains = [](const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    const auto entry = [&](uint32_t sound, const std::string& rawName, uint32_t flags) {
        const std::string name = CleanPath(rawName);
        if (name.empty()) { entries.push_back({sound, flags, ""}); return; }
        const bool off = name.size() >= 8 && name.compare(name.size() - 8, 8, "_off.wav") == 0;
        if (!present.count(name) && !off) Fail("missing original sound payload: " + name);
        entries.push_back({sound, flags, "sound/" + name});
    };
    for (uint32_t i = 0; i < 332; ++i) {
        const uint32_t address = SE_TABLE + i * 52, sound = exe.U32(address);
        entry(sound, "SE/" + text(address + 4, 48), (contains(loops, sound) ? 1u : 0u) | (contains(offs, sound) ? 2u : 0u));
    }
    for (uint32_t i = 0; i < 744; ++i) {
        const uint32_t address = VOICE_TABLE + i * 36;
        entry(0x20000000 + i, exe.I16(address + 2) == -1 ? "" : "Voice/" + text(address + 4, 32), 0);
    }
    for (auto [base, count, alternate] : {std::tuple<uint32_t, uint32_t, bool>{BGM_TABLE, 42, false}, {BGM_ALT_TABLE, 20, true}})
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t sound = 0x10000000 + i, pointer = exe.U32(base + i * 4);
            entry(sound | (alternate ? 0x80000000u : 0u), pointer ? "BGM/" + exe.String(pointer) : "", (sound == 0x10000009 || sound == 0x10000025) ? 0 : 1);
        }
    const auto span = [&](uint32_t a, uint32_t b) { return exe.Span(a, b - a); };
    dialogue = {span(DIALOGUE_CHOICES, DIALOGUE_RECORDS), span(DIALOGUE, DIALOGUE_CHOICES), span(DIALOGUE_RECORDS, DIALOGUE_SEGMENTS),
                span(DIALOGUE_SEGMENTS, DIALOGUE_SEGMENTS + 402 * 8), span(GLYPH_MAP, GLYPH_MAP + 128 * 2)};
}

// ---- EventFile.scene_count ----
int SceneCount(const Bytes& common, const Bytes& stage) {
    const auto u32 = [&](uint32_t address, bool& ok) -> uint32_t {
        const Bytes& data = address >= SOURCE_STAGE ? stage : common;
        const int64_t offset = int64_t(address) - (address >= SOURCE_STAGE ? SOURCE_STAGE : SOURCE_COMMON);
        ok = offset >= 0 && size_t(offset) + 4 <= data.size();
        return ok ? Le32(data, size_t(offset)) : 0;
    };
    int count = 0;
    for (uint32_t scene = 0; scene < 256; ++scene) {
        bool ok;
        const uint32_t variants = u32(SOURCE_STAGE + scene * 4, ok);
        if (!ok || variants == 0xFFFFFFFE) break;
        if (variants == 0xFFFFFFFF) continue;
        if (!(SOURCE_COMMON <= variants && variants < SOURCE_STAGE + stage.size())) Fail("invalid scene variant table");
        for (uint32_t variant = 0; variant < 128; ++variant) {
            const uint32_t script = u32(variants + variant * 4, ok);
            if (!ok || script == 0xFFFFFFFF) break;
            if (script) count = int(scene) + 1;
        }
    }
    return count;
}

}  // namespace

bool MakeBank(const fs::path& root, const fs::path& outPath, std::string* error, const Log& log) {
    try {
        const auto say = [&](const std::string& s) { if (log) log(s); };
        say("reading Tod_e.exe");
        const Executable exe(root / "Tod_e.exe");
        const auto polNames = exe.Names(POL_NAMES, (TEX_NAMES - POL_NAMES) / 4);
        const auto texNames = exe.Names(TEX_NAMES, (MOTION_NAMES - TEX_NAMES) / 4);
        std::map<std::string, int> texByName;
        for (const auto& [i, n] : texNames) texByName[n] = i;

        std::set<int> motionIds;
        for (const auto& [index, name] : exe.Names(MOTION_NAMES, (CAMERA_NAMES - MOTION_NAMES) / 4)) {
            const int count = exe.I16(MOTION_COUNTS + uint32_t(index) * 2);
            for (int16_t id : exe.Shorts(exe.U32(MOTION_IDS + uint32_t(index) * 4), count)) motionIds.insert(id);
        }
        std::set<int> models{0};
        for (const auto& [index, name] : polNames) {
            const int count = exe.I16(MODEL_COUNTS + uint32_t(index) * 2);
            if (!(0 <= count && count < 4096)) Fail("invalid model id table count");
            for (int16_t id : exe.Shorts(exe.U32(MODEL_IDS + uint32_t(index) * 4), count)) if (id > 0) models.insert(id);
        }

        say("civilian programs");
        Bytes civilianData;
        std::vector<uint32_t> civilianScripts;
        PrepareCivilian(exe, motionIds, civilianData, civilianScripts);

        say("event programs");
        const Bytes common = ReadFile(root / "evt" / "comevtbl.bin");
        struct Stage { uint32_t mode; Bytes stage, routes; };
        std::vector<Stage> stages;
        for (const StageRow& row : STAGES) {
            Bytes data = ReadFile(root / "evt" / row.file);
            const int scenes = SceneCount(common, data);
            const uint32_t routeAddress = exe.U32(ROUTES + row.vm * 4);
            const size_t want = size_t(scenes + 1) * 8, o = exe.Off(routeAddress, 0);
            Bytes routes(exe.image.begin() + long(o), exe.image.begin() + long(std::min(exe.image.size(), o + want)));
            stages.push_back({row.mode, std::move(data), std::move(routes)});
        }

        struct Camera { std::vector<int16_t> ids; Bytes data; };
        std::vector<Camera> cameras;
        for (const auto& [index, name] : exe.Names(CAMERA_NAMES, 24)) {
            const int count = exe.I16(CAMERA_COUNTS + uint32_t(index) * 2);
            cameras.push_back({exe.Shorts(exe.U32(CAMERA_IDS + uint32_t(index) * 4), count), ReadFile(root / "cam" / name)});
        }

        say("sprites");
        std::vector<std::pair<uint32_t, uint32_t>> sprites;
        std::set<int> spriteFiles;
        for (uint32_t sprite = 0; sprite < SPRITE_COUNT; ++sprite) {
            const uint32_t file = exe.U32(SPRITE_FILES + sprite * 4), texture = exe.U32(SPRITE_TEXTURES + sprite * 4);
            if (!texNames.count(int(file))) Fail("sprite references unknown texture file");
            const int count = exe.I16(TEXTURE_COUNTS + file * 2);
            const uint32_t start = exe.U32(TEXTURE_DESCRIPTORS + file * 4);
            bool found = false;
            for (int i = 0; i < count && !found; ++i) found = exe.U32(start + uint32_t(i) * 16 + 12) == (texture & 0x7FFFFFFF);
            if (!found) Fail("sprite has no matching texture descriptor");
            spriteFiles.insert(int(file));
            sprites.push_back({file, texture});
        }

        say("resources");
        const std::set<std::string> manifest(std::begin(kBankResources), std::end(kBankResources));
        std::set<int> wantedPol, wantedTex = spriteFiles;
        for (const auto& [index, name] : polNames) if (manifest.count(name)) wantedPol.insert(index);
        for (int index : wantedPol) {
            const std::string& name = polNames.at(index);
            const std::string texture = name.compare(0, 4, "pol_") == 0 ? name.substr(4) : name;
            if (const auto it = texByName.find(texture); it != texByName.end()) wantedTex.insert(it->second);
        }
        std::vector<Resource> resources;
        for (int kind = 0; kind < 2; ++kind) {
            const auto& wanted = kind == 0 ? wantedPol : wantedTex;
            const auto& names = kind == 0 ? polNames : texNames;
            for (int index : wanted) {
                Resource r{uint32_t(kind), uint32_t(index), names.at(index), {}, {}, {}, {}, {}};
                r.data = ReadFile(root / (kind == 0 ? "pol" : "tex") / r.name);
                if (kind == 0) {
                    const int count = exe.I16(MODEL_COUNTS + uint32_t(index) * 2);
                    for (int16_t id : exe.Shorts(exe.U32(MODEL_IDS + uint32_t(index) * 4), count)) {
                        r.models.push_back(id > 0 ? uint32_t(id) : 0);
                        r.canonical.push_back(exe.I16(MODEL_CANONICAL + uint32_t(int32_t(id) * 2)) == index ? 1 : 0);
                    }
                } else {
                    const int count = exe.I16(TEXTURE_COUNTS + uint32_t(index) * 2);
                    if (count < 0) Fail("invalid texture metadata: " + r.name);
                    r.textures = exe.Span(exe.U32(TEXTURE_DESCRIPTORS + uint32_t(index) * 4), size_t(count) * 16);
                    for (int i = 0; i < count; ++i) r.texturePalettes.push_back(uint8_t(SourcePalette(exe, index, i)));
                }
                resources.push_back(std::move(r));
            }
        }
        say("name font and wordmark");
        Resource font, wordmark;
        std::vector<std::pair<uint32_t, uint32_t>> glyphSprites;
        PrepareNameFont(exe, root, font, glyphSprites);
        resources.push_back(std::move(font));
        sprites.insert(sprites.end(), glyphSprites.begin(), glyphSprites.end());
        if (sprites.size() != 0xFD4) Fail("prepared wordmark sprite identity changed");
        std::pair<uint32_t, uint32_t> wordmarkSprite;
        PrepareWordmark(exe, root, wordmark, wordmarkSprite);
        resources.push_back(std::move(wordmark));
        sprites.push_back(wordmarkSprite);

        std::vector<Bytes> palettes;
        for (uint32_t address = PALETTES; exe.I16(address + 2) == 16 && exe.U32(address + 8) > 0; address += 12)
            palettes.push_back(exe.Span(exe.U32(address + 4), 32));

        say("audio tables");
        std::vector<AudioEntry> audio;
        std::vector<Bytes> dialogue;
        PrepareAudio(exe, root, audio, dialogue);

        struct Reward { uint32_t item, model, sprite; Bytes record; };
        std::vector<Reward> rewards;
        for (uint32_t item : {1u, 9u, 4u})
            rewards.push_back({item, exe.U32(REWARD_MODELS + item * 4), exe.U32(REWARD_SPRITES + item * 4), exe.Span(REWARD_RECORDS + item * 12, 12)});

        say("writing the bank");
        Out out;
        out.Raw(std::string("TOTDREF1"));
        out.Word(VERSION); out.Word(1);
        out.Word(0); out.Word(uint32_t(stages.size())); out.Word(uint32_t(cameras.size())); out.Word(uint32_t(motionIds.size())); out.Word(0);
        out.Word(uint32_t(resources.size())); out.Word(uint32_t(palettes.size()));
        out.Blob(common);
        for (const Stage& s : stages) { out.Word(s.mode); out.Blob(common); out.Blob(s.stage); out.Blob(s.routes); }
        for (const Camera& c : cameras) {
            out.Word(uint32_t(c.ids.size()));
            for (int16_t id : c.ids) out.Word(uint32_t(int32_t(id)));
            out.Blob(c.data);
        }
        for (int id : motionIds) { out.Word(uint32_t(id)); out.Word(uint32_t(id)); }
        for (const Resource& r : resources) {
            out.Word(r.kind); out.Word(r.fileId); out.Blob(r.name); out.Blob(r.data);
            out.Word(uint32_t(r.models.size()));
            for (uint32_t m : r.models) out.Word(m);
            out.Blob(r.textures); out.Blob(r.texturePalettes); out.Blob(r.canonical);
        }
        for (const Bytes& p : palettes) out.Raw(p);
        out.Word(0x02000000); out.Blob(civilianData); out.Word(uint32_t(civilianScripts.size()));
        for (uint32_t a : civilianScripts) out.Word(a);
        out.Word(uint32_t(sprites.size()));
        for (const auto& [f, t] : sprites) { out.Word(f); out.Word(t); }
        out.Word(uint32_t(rewards.size()));
        for (const Reward& r : rewards) { out.Word(r.item); out.Word(r.model); out.Word(r.sprite); out.Raw(r.record); }
        out.Word(uint32_t(models.size()));
        for (int m : models) { out.Word(uint32_t(m)); out.Word(uint32_t(m)); }
        out.Word(uint32_t(audio.size()));
        for (const AudioEntry& a : audio) { out.Word(a.sound); out.Word(a.flags); out.Blob(a.path); }
        out.Word(0); out.Word(0);
        for (const Bytes& d : dialogue) out.Blob(d);
        out.Word(0);

        std::error_code ec;
        if (outPath.has_parent_path()) fs::create_directories(outPath.parent_path(), ec);
        std::ofstream file(outPath, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(out.b.data()), std::streamsize(out.b.size()));
        if (!file) Fail("cannot write " + outPath.string());
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

}  // namespace setup
