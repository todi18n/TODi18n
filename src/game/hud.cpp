#include "game/hud.h"

#include <cstring>

#include "game/tod_tables.h"

namespace game {

namespace {

float F(uint32_t w) {
    float f;
    memcpy(&f, &w, 4);
    return f;
}

// Spr_DrawSimple 0x0041C6D0(id, x, y, depth, sx, sy, rot, flags): alpha 1, blend -1.
SpriteDef Simple(int id, float x, float y, float depth = 1.0f, float sx = 1.0f, float sy = 1.0f, uint32_t flags = 0) {
    SpriteDef d;
    d.id = id;
    d.x = x;
    d.y = y;
    d.depth = depth;
    d.sx = sx;
    d.sy = sy;
    d.rot = 0;
    d.alpha = 1.0f;
    d.blend = -1;
    d.flags = flags;
    return d;
}

const float kDepth098 = F(0x3F7AE148);  // 0.98 (digits / "x" of the compact HUD, skip prompt)

// Tod_e sprite ids (table 0x005BC050), found by texture content in scr_common.bin / scr_gameover.bin / scr_bunki.bin.
constexpr int kSprDigit0 = 105;        // 0..9
constexpr int kSprCountdown0 = 95;     // CONTINUE countdown digits 0..9
constexpr int kSprX = 117, kSprInfinity = 115;
constexpr int kSprBullet = 2839;
constexpr int kSprCreditWord = 580, kSprFreePlay = 927, kSprCoinText1 = 582, kSprCoinText2 = 581;
constexpr int kSprInsertCoin = 1581, kSprPressStart = 1582;
constexpr int kSprLifeP1 = 1579, kSprLifeP2 = 1580;
constexpr int kSprTorchP1 = 1846, kSprTorchP2 = 1854;  // 7 frames each
constexpr int kSprWait = 2395, kSprPauseP1 = 2393, kSprPauseP2 = 2394;
constexpr int kSprGameOver = 1195, kSprContinue = 578;

// The shared HUD definition (Tod_e copy of 0x005A4CE8: depth 0.9999, flags 5, alpha 1, blend -1).
SpriteDef HudDef(int id, float x, float y, float scale) {
    SpriteDef d;
    uint32_t depth = 0x3F7FF972;  // 0.9999
    memcpy(&d.depth, &depth, 4);
    d.rot = 0;
    d.alpha = 1.0f;
    d.blend = -1;
    d.flags = 5;
    d.id = id;
    d.x = x;
    d.y = y;
    d.sx = d.sy = scale;
    return d;
}

// 0x00577620: credit line origin per player.
const float kCreditX[2] = { 50.0f, 392.0f }, kCreditY = 412.0f;

// 0x004C4B10: credit message {dx, dy, scale, id} by CreditMessage().
struct CreditMsg { float dx, dy, scale; int id; };
const CreditMsg kCreditMsg[4] = {
    { 24, 0, F(0x3F59999A), kSprInsertCoin }, { 0, 0, F(0x3F59999A), kSprPressStart }, { 0, 0, F(0x3F59999A), 0 }, { -8, 0, F(0x3FB33333), 0 } };
const float kScale085 = F(0x3F59999A);

uint32_t CreditCount(const HudState& s, int p) {  // 0x00406780
    return s.perPlayerCredits == 0 ? s.player[0].credits : s.player[p].credits;
}

// 0x00406D60(arg) with the credit slot 0x005A4D28 (= p if per-player credits, else 0).
int CreditMessage(const HudState& s, int slot, int arg) {
    const int v = s.freePlay == 1 ? 2 : s.player[slot].coinState;
    switch (v) {
        case 0: return 0;
        case 1: return (arg != 0 && s.language == 1 && (s.blinkCounter & 0x40)) ? 2 : 1;
        case 2: return 3;
        default: return arg;
    }
}

// 0x00406920(int x, int y, p): "CREDIT" + count (two digits, tens only if non-zero) or "FREE PLAY".
void CreditCountSprites(const HudState& s, int x, int y, int p, std::vector<SpriteDef>& out) {
    const int n = static_cast<int>(CreditCount(s, p));
    const float fx = static_cast<float>(x), fy = static_cast<float>(y);
    if (s.freePlay == 1) {
        out.push_back(HudDef(kSprFreePlay, 34.0f + fx, 15.0f + fy, kScale085));  // 0x004C4A50
        return;
    }
    // 0x004C4A40 {32, 15, 0.85, 0x22E}; digits kSprDigit0 + d at +82 (0x004C4A60), then +12 (0x004C4A70).
    float cx = 32.0f + fx;
    const float cy = 15.0f + fy;
    out.push_back(HudDef(kSprCreditWord, cx, cy, kScale085));
    cx = 82.0f + cx;
    const int tens = (n / 10) % 10;
    if (tens != 0) out.push_back(HudDef(tens + kSprDigit0, cx, cy, kScale085));
    cx = 12.0f + cx;
    out.push_back(HudDef(n % 10 + kSprDigit0, cx, cy, kScale085));
}

// 0x004068A0(x, y, p): message + count.
void CreditLineSprites(const HudState& s, int slot, float x, float y, int p, std::vector<SpriteDef>& out) {
    const CreditMsg& m = kCreditMsg[CreditMessage(s, slot, 0)];
    if (m.id != 0) out.push_back(HudDef(m.id, x + m.dx, y + m.dy, m.scale));
    CreditCountSprites(s, static_cast<int>(x), static_cast<int>(y), p, out);
}

// 0x00406B10 / 0x00406C30(x, y, p): "n COIN(S)" digit + text 0x230 / 0x22F, then the count.
void CoinLineSprites(const HudState& s, int32_t coins, int textId, float x, float y, int p, std::vector<SpriteDef>& out) {
    const float dx = x + 0.0f, dy = y + 0.0f;  // 0x004C4B50 / 0x004C4B70
    out.push_back(HudDef(coins % 10 + kSprDigit0, dx, dy, kScale085));
    out.push_back(HudDef(textId, 16.0f + dx, 0.0f + dy, kScale085));  // 0x004C4B60 / 0x004C4B80
    CreditCountSprites(s, static_cast<int>(x), static_cast<int>(y), p, out);
}

}  // namespace

// --- Player HUD ---------------------------------------------------------------------------------------------

std::vector<SpriteDef> HudLives(const HudState& s, int p) {
    const HudPlayer& pl = s.player[p];
    std::vector<SpriteDef> out;
    out.reserve(8);  // icon + up to 5 lives or torch/x/digit; avoids a GCC 14 -Wstringop-overflow false positive
    const uint32_t c = s.torchCounter;
    if (s.letterbox == 2) {
        const bool left = p == 0;
        const int base = left ? kSprTorchP1 : kSprTorchP2;
        out.push_back(Simple(left ? kSprLifeP1 : kSprLifeP2, left ? 28.0f : 584.0f, 412.0f));
        if (s.weaponMode == 1 && pl.lives > 5) {  // torch, "x", digit
            out.push_back(Simple(static_cast<int>((c / 3) % 7) + base, left ? 60.0f : 524.0f, 412.0f));
            out.push_back(Simple(kSprX, left ? 84.0f : 548.0f, 412.0f, kDepth098));
            out.push_back(Simple(pl.lives + kSprDigit0, left ? 96.0f : 560.0f, 412.0f, kDepth098));
            return out;
        }
        for (int i = 0; i < pl.lives; ++i) {
            const int x = left ? 60 + 32 * i : 548 - 32 * i;
            out.push_back(Simple(static_cast<int>(((c + static_cast<uint32_t>(i) * 4) / 3) % 7) + base, static_cast<float>(x), 412.0f));
        }
    }  // (the HOTD2 blinking skip prompt 0x5B8 (letterbox 4) has no TOD counterpart)
    return out;
}

std::vector<SpriteDef> HudScore(const HudState& s, int p) {
    std::vector<SpriteDef> out;
    if (!s.showScores || s.gameMode != 6 || s.letterbox != 2 || s.canShoot == 0) return out;
    const HudPlayer& pl = s.player[p];
    if (pl.state != 5 || pl.lives <= 0) return out;

    const std::string digits = std::to_string(pl.score < 0 ? 0 : pl.score);
    // Keep the centre clear for boss health. Match the native credit glyph size;
    // right-anchor P2 so gaining another digit never pushes its score outside the safe screen margin.
    for (size_t i = 0; i < digits.size(); ++i) {
        const float x = p == 0 ? 24.0f + 12.0f * static_cast<float>(i)
                               : 616.0f - 12.0f * static_cast<float>(digits.size() - 1 - i);
        out.push_back(Simple(kSprDigit0 + digits[i] - '0', x, 8.0f, kDepth098, kScale085, kScale085, p == 0 ? 5 : 7));
    }
    return out;
}

std::vector<SpriteDef> HudPlayerTask(HudState& s, int p) {
    std::vector<SpriteDef> out;
    if (s.gameMode != 9 && s.gameMode != 5 && s.player[p].lives != 0) {
        const auto l = HudLives(s, p);
        out.insert(out.end(), l.begin(), l.end());
    }
    const auto score = HudScore(s, p);
    out.insert(out.end(), score.begin(), score.end());
    return out;
}

// --- Credits ------------------------------------------------------------------------------------------------

std::vector<SpriteDef> HudCreditLine(const HudState& s, int p) {
    std::vector<SpriteDef> out;
    if (s.gameMode == 6 && s.weaponMode >= 2 && s.weaponMode <= 3) return out;
    const int slot = s.perPlayerCredits != 0 ? p : 0;  // 0x005A4D28
    int kind;
    if (s.player[p].state == 4) kind = static_cast<uint32_t>(s.coinsToContinue) > 1 ? 2 : 0;
    else kind = static_cast<uint32_t>(s.coinsPerCredit) > 1 ? 1 : 0;
    if (s.freePlay == 1) kind = 0;
    const float x = kCreditX[p], y = kCreditY;
    const int phase3 = (s.blinkCounter >> 5) % 3, phase6 = (s.blinkCounter >> 5) % 6;
    switch (kind) {  // table 0x00577640
        case 0:      // 0x00406860: hidden 1 of 3 32-frame phases
            if (phase3 != 2) CreditLineSprites(s, slot, x, y, p, out);
            break;
        case 1:  // 0x00406AA0: phases 0-1 credit, 3-4 coin line, 2 / 5 nothing
        case 2:  // 0x00406BC0
            if (phase6 == 3 || phase6 == 4) {
                if (kind == 1) CoinLineSprites(s, s.coinsPerCredit, kSprCoinText1, x, y, p, out);
                else CoinLineSprites(s, s.coinsToContinue, kSprCoinText2, x, y, p, out);
            } else if (phase6 != 2 && phase6 != 5) {
                CreditLineSprites(s, slot, x, y, p, out);
            }
            break;
        default: break;
    }
    return out;
}

std::vector<SpriteDef> HudIdlePlayer(const HudState& s, int p) {
    if ((s.flags5900 & 2) && s.gameMode == 6 && s.player[p].state == 9) return HudCreditLine(s, p);
    return {};
}

// 0x00414690
std::vector<SpriteDef> HudWaitPlayer(const HudState& s, int p) {
    if (s.player[p].state != 10 || (s.flags5900 & 1) || !(s.torchCounter & 0x20)) return {};
    return { Simple(kSprWait, p ? 430.0f : 50.0f, 432.0f) };
}

// 0x0040E500 (paused)
std::vector<SpriteDef> HudPause(int pausePlayer) {
    return { Simple(pausePlayer ? kSprPauseP2 : kSprPauseP1, pausePlayer ? 480.0f : 160.0f, 240.0f, 0.6f, 1.0f, 1.0f, 0x70A) };
}

// 0x00416900 (from 0x00414420 / 0x004144C0)
std::vector<SpriteDef> HudOutPlayer(const HudState& s, int p) {
    if (s.player[p].state != 6 || s.gameMode == 7) return {};
    return { Simple(kSprGameOver, p ? 365.0f : 45.0f, 170.0f, 1.0f, 0.6f, 0.7f) };
}

// --- CONTINUE -------------------------------------------------------------------------------------------------

std::vector<SpriteDef> ContinueScreen(const HudState& s) {
    const int c = s.continueCount;
    const int digit = (c + ((c >> 31) & 0xFFF)) >> 12;  // cdq / and 0xFFF / sar 12
    return { Simple(kSprContinue, 128.0f, 200.0f), Simple(digit + kSprCountdown0, 482.0f, 188.0f) };
}

std::vector<SpriteDef> ContinuePlayer(int p, int32_t count) {
    const float x = p == 0 ? 48.0f : 368.0f;  // 0x00579F68
    const float sx = F(0x3F19999A), sy = F(0x3F4CCCCD);
    const int digit = (count + ((count >> 31) & 0xFFF)) >> 12;
    return { Simple(digit + kSprCountdown0, x + 212.0f, 160.0f, 1.0f, sx, sy, 0x700),  // 0x004ECB6C
             Simple(kSprContinue, x, 170.0f, 1.0f, sx, sy, 0x700) };
}

// --- Subtitles ----------------------------------------------------------------------------------------------

// Tod_e tables: groups 0x00593FD8 (16 B), voice line -> groups 0x005958F8 (3 s16), text records 0x00595EB0 (64 B),
// group -> records 0x0059BC70 (4 s16), glyph map 0x004DBCF8.
bool SubtitleTables::Load(const ExeImage& exe) {
    exe_ = &exe;
    groupCount = (tod::kSubtitleVoiceToGroup - tod::kSubtitleGroups) / 16;
    recordCount = (tod::kSubtitleGroupRecords - tod::kSubtitleRecords) / 64;
    return true;
}

int SubtitleTables::GroupForVoice(int voiceLine, int playersInGame, int gameMode) const {
    const int k = (gameMode == 10 || gameMode == 11) ? 0 : playersInGame;
    const int g = exe_->S16(tod::kSubtitleVoiceToGroup + (voiceLine * 3 + k) * 2);
    return g == 0 ? -1 : g;
}

int SubtitleTables::Duration(int group) const { return exe_->S16(tod::kSubtitleGroups + group * 16 + 2); }
int SubtitleTables::Record(int group, int line) const { return exe_->S16(tod::kSubtitleGroupRecords + (group * 4 + line) * 2); }
float SubtitleTables::RecordX(int record) const { return F(exe_->U32(tod::kSubtitleRecords + record * 64)); }
std::string SubtitleTables::RecordText(int record) const {
    char buf[60] = {};
    exe_->Read(tod::kSubtitleRecords + record * 64 + 4, buf, 58);
    return std::string(buf, strnlen(buf, 58));
}
int SubtitleTables::RecordThreshold(int record) const { return exe_->S16(tod::kSubtitleRecords + record * 64 + 0x3E); }
int16_t SubtitleTables::Glyph(int c) const { return exe_->S16(tod::kSubtitleGlyphMap + c * 2); }
int16_t SubtitleTables::ImageId(int group) const { return exe_->S16(tod::kSubtitleGroups + group * 16); }
float SubtitleTables::ImageX(int group) const { return F(exe_->U32(tod::kSubtitleGroups + group * 16 + 4)); }
float SubtitleTables::ImageY(int group) const { return F(exe_->U32(tod::kSubtitleGroups + group * 16 + 8)); }

std::vector<SpriteDef> TextLine(const SubtitleTables& t, float x0, float y, const std::string& text) {
    std::vector<SpriteDef> out;
    const float scale = F(0x3F333333);  // 0.7
    // x = 320 - len * 5.6 + x0 (0x004C49CC, 0x0055E19C), then +11.2 per character (0x0055E198).
    const int len = static_cast<int16_t>(text.size());
    float x = 320.0f - static_cast<float>(len) * F(0x40B33333);
    x = x + x0;
    for (char ch : text) {
        const int c = static_cast<signed char>(ch);
        if (c >= 'a' && c <= 'z') {
            float off;  // y offset below the capitals' line
            switch (c) {
                case 'a': case 'c': case 'e': case 'm': case 'n': case 'o': case 'r': case 's': case 'u': case 'v':
                case 'w': case 'x': case 'z': off = 3.0f; break;               // 0x004C49C0
                case 'b': case 'i': case 'l': off = 1.0f; break;               // 0x004C4380
                case 'f': case 'j': case 't': off = 2.0f; break;               // 0x004E30F0
                case 'g': off = 4.0f; break;                                   // 0x004C4CA0
                case 'p': case 'q': case 'y': off = 5.0f; break;               // 0x0055D2B4
                default: off = 0.0f; break;                                    // d h k (0x004C436C)
            }
            out.push_back(Simple(t.Glyph(c), x, off + y, 1.0f, scale, scale));
        } else if (c >= 'A' && c <= 'Z') {
            out.push_back(Simple(t.Glyph(c), x, y, 1.0f, scale, scale));
        } else if (c == '~') {
            out.push_back(Simple(1695, x, y, 1.0f, scale, scale));
        } else if (c >= 0) {
            const int16_t g = t.Glyph(c);
            if (g != 0) out.push_back(Simple(g, x, y, 1.0f, scale, scale));
        }
        x = x + F(0x41333333);  // 11.2 (0x0055E198)
    }
    return out;
}

bool Subtitle::Run(const SubtitleTables& t, int16_t language, bool paused, std::vector<SpriteDef>& out) {
    --countdown;
    if (countdown == 0 || paused) return false;
    if (language == 1) {
        if (t.ImageId(group) == 0) return false;
    } else if (static_cast<int16_t>(countdown) < t.RecordThreshold(t.Record(group, line))) {
        ++line;
    }
    const auto l = SubtitleSprites(t, group, line, language);
    out.insert(out.end(), l.begin(), l.end());
    return true;
}

std::vector<SpriteDef> SubtitleSprites(const SubtitleTables& t, int group, int line, int16_t language) {
    if (language == 1) {
        const int16_t id = t.ImageId(group);
        if (id == 0) return {};
        return { Simple(id, t.ImageX(group), t.ImageY(group), 1.0f, 1.0f, 1.0f, 7) };
    }
    const int r = t.Record(group, line);
    return TextLine(t, t.RecordX(r), 384.0f, t.RecordText(r));
}

}  // namespace game
