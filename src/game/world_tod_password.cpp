// TOD Password Entry (original: mode 0x10, handler Todus 0x4A16E0, validator 0x4A1E90, table 0x5E8940).
// Twelve fixed seven-letter passwords, compared case-sensitively; docs/tod-parity/password/PASSWORDS.md has the decode.
// The reward flags (the dword at 0xA3C948) and the profile bytes the passwords touch live in <save>.typing.unlocks.
#include "game/world_internal.h"
#include "game/world_nightshift.h"
#include "game/menu_text.h"
#include "game/world_modes.h"
#include "game/save_data.h"
#include "game/world_typing_drill_visuals.h"
#include "game/typing_vscpu_progress.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <string_view>

namespace game {
namespace {
constexpr std::array<std::string_view, 12> kPasswords = {
    "BBCDTBC", "DOAKSIM", "STKZJGH", "POQRTJC", "DEBTINU", "TORAMAN", "QCOYXXY", "VJSICDO", "DKRORCR", "SCOKXBN", "KIKMAHP", "TMTSINO"};
constexpr size_t kMaxLength = 7;   // the text edit control's maximum ([buf+3])
constexpr int kPaperFrames = 240, kPaperSkipAfter = 60;

// <save>.typing.unlocks: flags (u32 LE), then the item-collection bytes 0xA3C94C[14] and the progress bytes 0xA3C95F[5]
// that password KIKMAHP sets; the progress bytes are VS CPU's chapters won per opponent (vscpu::Progress, spec section 8).
struct Profile { uint32_t flags = 0; uint8_t collection[14] = {}, progress[5] = {}; };

std::string UnlocksPath(World::Impl& w) { return w.cfg.savePath.empty() ? std::string() : w.cfg.savePath + ".typing.unlocks"; }
std::string BossGradesFile(World::Impl& w) { return w.cfg.savePath.empty() ? std::string() : w.cfg.savePath + ".typing.bossgrades"; }

Profile LoadProfile(World::Impl& w) {
    Profile p;
    const std::string path = UnlocksPath(w);
    if (path.empty()) return p;
    std::ifstream f(path, std::ios::binary);
    unsigned char b[4 + 14 + 5];
    if (!f.read(reinterpret_cast<char*>(b), sizeof(b))) return p;
    p.flags = uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
    std::memcpy(p.collection, b + 4, 14);
    std::memcpy(p.progress, b + 18, 5);
    return p;
}
void SaveProfile(World::Impl& w, const Profile& p) {
    const std::string path = UnlocksPath(w);
    if (path.empty()) return;
    unsigned char b[4 + 14 + 5];
    for (int i = 0; i < 4; ++i) b[i] = uint8_t(p.flags >> (8 * i));
    std::memcpy(b + 4, p.collection, 14);
    std::memcpy(b + 18, p.progress, 5);
    std::ofstream(path, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(b), sizeof(b));
}

// The effects of the password with this table index (switch 0x4A1E58). Returns false for the three VS CPU passwords, whose
// flag (0x40) is only set when the paper has been shown.
void Apply(World::Impl& w, int index) {
    auto& f = w.front.password;
    Profile p = LoadProfile(w);
    const auto bossGrades = [&] {   // memset(0xA3A57C, 5, 12): ten boss grades in the port (STAFF ROLL entries keep their own)
        if (const std::string path = BossGradesFile(w); !path.empty()) {
            const char g[10] = {5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
            std::ofstream(path, std::ios::binary | std::ios::trunc).write(g, 10);
        }
    };
    const auto drillGrades = [&] {   // memset(0xA3A56E, 5, 14): every Drill exercise at the best grade
        w.typingDrill.controller.setProfilePath(w.cfg.savePath.empty() ? std::string{} : w.cfg.savePath + ".typing.drill");
        w.typingDrill.controller.grantBestGrades();
    };
    switch (index) {
    case 3: p.flags |= 0x04; break;
    case 4: p.flags |= 0x02; break;
    case 5: p.flags |= 0x01; break;
    case 6: drillGrades(); break;
    case 7: std::memset(p.progress, 0xFF, 5); break;
    case 8: p.flags |= 0x07; break;
    case 9: bossGrades(); break;
    case 10:
        drillGrades();
        bossGrades();
        std::memset(p.collection, 0x1F, 14);
        if (!w.cfg.portNetworkRoom && !w.cfg.savePath.empty()) {   // bytes 0..5 of 0xA3C94C are the chapter coins (0x4A0F60 sums them)
            w.typing.setProfilePath(w.cfg.savePath + ".typing.profile");
            w.typing.grantAllOriginalCoins();
        }
        std::memset(p.progress, 0xFF, 5);
        TodLessonProgressLoad(w);
        for (auto& lesson : w.front.lesson.progress) lesson = 10;
        TodLessonProgressSave(w);
        p.flags = 0x7F;
        break;
    case 11: p.flags |= 0x20; break;
    default: return;
    }
    f.flags = p.flags;
    SaveProfile(w, p);
}

// F10: "reset password unlocks" - what a password writes is set back to empty: the unlock file, the Boss grades and lesson
// counts, the Drill grades / clears and the chapter coins. Scores, rankings, Drill records and VS CPU progress are kept.
void ResetAll(World::Impl& w) {
    // The original has no reset at all; VS CPU progress (chapters won) is kept, and with it the VS CPU entry (flag 0x40),
    // otherwise the stars would be unreachable.
    Profile empty;
    std::memcpy(empty.progress, LoadProfile(w).progress, sizeof(empty.progress));
    for (uint8_t b : empty.progress) if (b) empty.flags = 0x40;
    SaveProfile(w, empty);
    auto& f = w.front.password;
    f.flags = empty.flags; f.flagsLoaded = true;
    w.typing.setPasswordUnlocks(uint8_t(f.flags));
    w.typing2.setPasswordUnlocks(uint8_t(f.flags));
    if (const std::string path = BossGradesFile(w); !path.empty()) {
        const char g[10] = {};
        std::ofstream(path, std::ios::binary | std::ios::trunc).write(g, 10);
    }
    if (w.modes) {
        for (auto& grade : w.modes->bossGrades) grade = 0;
        for (int i = 0; i < 10; ++i) w.modes->save.SetU8(SaveData::kBossGrades + static_cast<uint32_t>(i), 0);
    }
    w.typingDrill.controller.setProfilePath(w.cfg.savePath.empty() ? std::string{} : w.cfg.savePath + ".typing.drill");
    w.typingDrill.controller.resetGrades();
    TodLessonProgressLoad(w);
    for (auto& lesson : w.front.lesson.progress) lesson = 0;
    TodLessonProgressSave(w);
    if (!w.cfg.portNetworkRoom && !w.cfg.savePath.empty()) {
        w.typing.setProfilePath(w.cfg.savePath + ".typing.profile");
        w.typing.resetOriginalCoins();
    }
}

// The confirmation on the white paper: question text, Yes / No (the name dialog's art and cursor), No preselected.
void ResetDialog(World::Impl& w, int choice) {
    w.TodSprite(0xE27, 193, 178, 50.0f, 0);
    MenuTextScaled(w.exe, 207, 200, std::string("RESET PASSWORD UNLOCKS?"), 0, .6f, w.hudSprites);
    w.TodSprite(0xBCD, 289, 242, 40.0f, 0);   // YES
    w.TodSprite(0xBC9, 288, 268, 40.0f, 0);   // NO
    w.TodSprite(0xBCC, 258, choice == 0 ? 243.f : 270.f, 39.0f, 0);   // cursor
}

// One glyph of the field: the name font's glyph sprites (0xF74 + code - 32) as the drill's name field draws them,
// here in the original's grey-blue with the dark outline.
void FieldGlyph(World::Impl& w, char c, int index, float depth = 60.0f) {
    if (c < 32 || c > 126) return;
    constexpr float kFirstCenter = 245.0f, kPitch = 24.7f, kCell = 33.5f, kCenterY = 240.5f;   // the sprite position is the glyph's centre
    const int slot = c - 32;
    const float x = kFirstCenter + kPitch * float(index), y = kCenterY;
    const size_t before = w.hudSprites.size();
    w.TodSprite(0xF74 + slot, x, y, depth, 0x200A);
    if (w.hudSprites.size() == before) return;
    auto& draw = w.hudSprites.back();
    draw.sx = kCell / 512; draw.sy = kCell / 256;
    draw.atlas = true; draw.tinted = true;
    draw.tint[0] = .86f; draw.tint[1] = .87f; draw.tint[2] = .88f;
    draw.uv[0] = float((slot % 16) * 32) / 512;
    draw.uv[1] = float((slot / 16 + 1) * 32) / 256;
    draw.uv[2] = draw.uv[0] + 32.f / 512;
    draw.uv[3] = draw.uv[1] - 32.f / 256;
}
}  // namespace

vscpu::Progress TodVsCpuProgress(World::Impl& w) {
    vscpu::Progress out;
    std::memcpy(out.bits, LoadProfile(w).progress, sizeof(out.bits));
    return out;
}

bool TodVsCpuRecordWin(World::Impl& w, int opp, int chapter) {
    Profile p = LoadProfile(w);
    vscpu::Progress progress;
    std::memcpy(progress.bits, p.progress, sizeof(progress.bits));
    if (!progress.recordWin(opp, chapter)) return false;
    std::memcpy(p.progress, progress.bits, sizeof(progress.bits));
    SaveProfile(w, p);   // 0x403140: the original saves when the bit is new
    return true;
}

uint32_t TodRewardFlags(World::Impl& w) {
    auto& f = w.front.password;
    if (!f.flagsLoaded) { f.flagsLoaded = true; f.flags = LoadProfile(w).flags; }
    return f.flags;
}

void TodPasswordOpen(World::Impl& w) {
    auto& f = w.front.password;
    f.text.clear();
    f.pending.clear();
    f.sub = 0;
    f.frame = 0;
    TodRewardFlags(w);
    w.front.todScreen = TodScreen::kPassword;
    w.front.todSel = 0;
    w.front.todScreenAge = 0;
    w.Sound(0x121A9);
}

bool TodPasswordFrame(World::Impl& w, uint32_t buttons) {
    auto& f = w.front.password;
    const bool confirm = buttons & 0xC, cancel = buttons & 2;
    // the door: five strips, the title, "Password ?", "Press enter key"
    const auto door = [&] {
        for (int i = 0; i < 5; ++i) w.TodSprite(0x950 + i, float(i * 128), -15, 600.0f, 0);
        w.TodSprite(0x955, 62, 64, 100.0f, 0);
        w.TodSprite(0x958, 215, 193, 100.0f, 0);
        w.TodSprite(0x973, 191, 401, 100.0f, 0);
    };
    if (f.sub == 3) {   // F10: reset password unlocks?  Up/Down choose, Enter answers, Escape = No
        f.pending.clear();
        if (buttons & 0x50) { f.resetChoice = 0; w.Sound(0x3E16A9); }
        if (buttons & 0xA0) { f.resetChoice = 1; w.Sound(0x3E16A9); }
        if (cancel || (confirm && f.resetChoice == 1)) {
            f.sub = 0;
            w.Sound(0x500A9);
        } else if (confirm) {
            ResetAll(w);
            f.text.clear();
            f.sub = 0;
            w.Sound(0x21A9);
            w.front.todScreen = TodScreen::kNone;
            return true;
        }
        door();
        for (size_t i = 0; i < f.text.size(); ++i) FieldGlyph(w, f.text[i], int(i));
        ResetDialog(w, f.resetChoice);
        return true;
    }
    if (f.sub == 2) {   // "You can now play VS CPU MODE": the paper, 240 frames or any key after 60
        ++f.frame;
        if (f.frame == 5) w.TypingSound(0x10000025);
        door();
        w.TodSprite(0xE27, 193, 178, 50.0f, 0);
        w.TodSprite(0x956, 193, 178, 49.0f, 0);
        for (size_t i = 0; i < f.text.size(); ++i) FieldGlyph(w, f.text[i], int(i), 60.0f);   // the typed text sits behind the paper (larger depth = farther), like on the entry screen
        if (f.frame >= kPaperFrames || (f.frame > kPaperSkipAfter && (confirm || cancel))) {
            f.flags |= 0x40;
            Profile p = LoadProfile(w);
            p.flags |= 0x40;
            SaveProfile(w, p);
            w.front.todScreen = TodScreen::kNone;   // back to the menu
            w.Sound(0x500A9);
        }
        return true;
    }
    if (f.resetRequest) {
        f.resetRequest = false;
        f.pending.clear();
        f.sub = 3;
        f.resetChoice = 1;   // No
        w.Sound(0x536A9);
    }
    // typed characters (the host forwards them; Backspace as '\b')
    for (char c : f.pending) {
        if (c == '\b') { if (!f.text.empty()) f.text.pop_back(); }
        else if (f.text.size() < kMaxLength && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) f.text += c;
    }
    f.pending.clear();
    if (cancel) {
        w.Sound(0x100A0);
        w.Sound(0x500A9);
        w.front.todScreen = TodScreen::kNone;
        return true;
    }
    if (confirm) {
        int index = -1;
        for (size_t i = 0; i < kPasswords.size(); ++i)
            if (f.text == kPasswords[i]) index = int(i);
        if (index < 0) {
            w.Sound(0x5417A9);   // unknown password: stays on the screen
        } else if (index <= 2) {
            f.sub = 2;
            f.frame = 0;
        } else {
            Apply(w, index);
            w.Sound(0x21A9);
            w.front.todScreen = TodScreen::kNone;
            return true;
        }
    }
    door();
    for (size_t i = 0; i < f.text.size(); ++i) FieldGlyph(w, f.text[i], int(i));
    return true;
}

bool World::PasswordScreen() const { return impl_->front.todScreen == TodScreen::kPassword; }
void World::PasswordType(std::string_view text) { impl_->front.password.pending.append(text); }
void World::PasswordResetKey() { impl_->front.password.resetRequest = true; }
}  // namespace game
