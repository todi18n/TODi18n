#include "game/world_typing_pause.h"

#include <algorithm>
#include <cctype>

#include "game/world_internal.h"
#include "game/world_language_settings.h"
#include "game/key_hints.h"

namespace game {
namespace {

constexpr uint32_t kTyped = 0xFFFFD84A, kRed = 0xFFFF2A2A, kWhite = 0xFFF2F2F2, kGrey = 0xFFB0B8D0;
constexpr float kAdvance = 16.f;      // the menu font's advance at scale 1 (menu_text.cpp MenuTextAdvance)
constexpr float kRowLeft = 34.f, kRowRight = 606.f;      // the Options screen's rows start here
constexpr float kRowTop = 192.f, kRowPitch = 28.f;   // the same rows on the pause screen and on the confirmation

void CentredText(World::Impl& w, float y, const std::string& text, float scale, uint32_t color) {
    TodMenuText(w, 320.f - kAdvance * scale * .5f * float(text.size()), y, text, scale, color);
}

// A row: the label in the menu font, then (when given) the key that does the same, flush right in the same colour. The menu font has no
// parentheses (the Options screen never needed any).
void Row(World::Impl& w, int index, bool selected, const std::string& label, const std::string& hint) {
    const int typed = w.typingPause.typed[index];
    const float y = kRowTop + kRowPitch * float(index);
    const uint32_t color = selected ? kRed : kWhite;
    TodMenuText(w, kRowLeft, y, label, 1.f, color);
    if (typed > 0) TodMenuText(w, kRowLeft, y, label.substr(0, size_t(typed)), 1.f, kTyped);   // what was typed so far, over the label
    if (!hint.empty()) TodMenuText(w, kRowRight - kAdvance * float(hint.size()), y, hint, 1.f, color);   // flush right, like the Options values
}

}  // namespace

std::string TypingActivityName(const World::Impl& w) {
    if (w.gameMode == 4 && w.front.menuPage == 12) return "Drill";
    if (w.cfg.eventMode == 8) return "Tutorial";
    switch (w.cfg.gameType) {
    case 1: return "Original Mode";
    case 2: return "Training";
    case 3: return "Boss Mode";
    default: return "Arcade";
    }
}

// The labels of the two rows of the screen shown: typing one selects it.
const char* RowLabel(bool confirm, int row) {
    static const char* const pause[2] = {"Resume", "Exit to main menu"};
    static const char* const ask[2] = {"Exit to main menu", "Cancel"};
    return (confirm ? ask : pause)[row];
}

void TypingPauseReset(World::Impl& w) {
    w.typingPause.typed[0] = w.typingPause.typed[1] = 0;
    w.typingPause.confirm = false;
    w.typingPause.sel = 0;
    w.typingPause.keys.clear();
}

void TypingPauseDraw(World::Impl& w, const std::string& activity, bool twoPlayers, int pausePlayer, float wallDepth) {
    const auto& p = w.typingPause;
    const size_t first = w.hudSprites.size();
    for (int row = 0; row < 4; ++row)   // the blue wall, as TodBlueWall
        for (int col = 0; col < 5; ++col) w.TodSprite(0x8A + row * 5 + col, float(col * 128), float(row * 128), wallDepth, 0);
    if (!p.confirm) {
        CentredText(w, 52, "Paused", 1.25f, kWhite);
        if (twoPlayers) CentredText(w, 100, pausePlayer == 1 ? "Paused by player 2" : "Paused by player 1", .72f, kGrey);
        Row(w, 0, p.sel == 0, RowLabel(false, 0), kEscapeName);
        Row(w, 1, p.sel == 1, RowLabel(false, 1), "F10");
    } else {
        CentredText(w, 52, "Exit to main menu?", 1.25f, kWhite);
        CentredText(w, 100, "Your current activity will be closed:", .72f, kGrey);
        CentredText(w, 126, activity, .85f, kWhite);
        CentredText(w, 154, "Nothing will be saved.", .72f, kGrey);
        Row(w, 0, p.sel == 0, RowLabel(true, 0), "");
        Row(w, 1, p.sel == 1, RowLabel(true, 1), kEscapeName);
    }
    TodFinishSprites(w, first, false);
}

TypingPauseResult TypingPauseInput(World::Impl& w) {
    auto& p = w.typingPause;
    TypingPauseResult result = TypingPauseResult::None;
    const auto keys = std::move(p.keys);
    p.keys.clear();
    for (int key : keys) {
        if (result != TypingPauseResult::None) break;
        if (key >= 32) {   // a typed character: the label of a row, typed out, selects it (space selects the row otherwise)
            const bool typing = p.typed[0] > 0 || p.typed[1] > 0;
            if (key == ' ' && !typing) key = World::kPauseConfirm;
            else {
                const int c = std::tolower(key);
                int hit = -1;
                for (int row = 0; row < 2; ++row) {
                    const std::string label = RowLabel(p.confirm, row);
                    int& n = p.typed[row];
                    if (n < int(label.size()) && std::tolower(static_cast<unsigned char>(label[size_t(n)])) == c) ++n;
                    else n = std::tolower(static_cast<unsigned char>(label[0])) == c ? 1 : 0;
                    if (n == int(label.size())) hit = row;
                }
                if (hit < 0) continue;
                p.typed[0] = p.typed[1] = 0;
                p.sel = hit;
                key = World::kPauseConfirm;
            }
        }
        if (key < 32 && key != World::kPauseConfirm) p.typed[0] = p.typed[1] = 0;
        if (!p.confirm) {
            if (key == World::kPauseUp || key == World::kPauseDown) { p.sel = 1 - p.sel; w.Sound(0x3E16A9); }
            // The sounds of the main menu (world_tod_menu.cpp): 0x3E16A9 for up / down, 0x121A9 for Enter, 0x500A9 for Esc (back).
            else if (key == World::kPauseEscape || (key == World::kPauseConfirm && p.sel == 0)) { w.Sound(key == World::kPauseConfirm ? 0x121A9 : 0x500A9); result = TypingPauseResult::Resume; }
            else if (key == World::kPauseF10 || (key == World::kPauseConfirm && p.sel == 1)) { p.confirm = true; p.sel = 1; p.typed[0] = p.typed[1] = 0; w.Sound(0x121A9); }   // the safe answer is preselected
        } else {
            if (key == World::kPauseUp || key == World::kPauseDown) { p.sel = 1 - p.sel; w.Sound(0x3E16A9); }
            else if (key == World::kPauseEscape || (key == World::kPauseConfirm && p.sel == 1)) { p.confirm = false; p.sel = 1; p.typed[0] = p.typed[1] = 0; w.Sound(key == World::kPauseConfirm ? 0x121A9 : 0x500A9); }
            else if (key == World::kPauseConfirm && p.sel == 0) { w.Sound(0x121A9); result = TypingPauseResult::Return; }
        }
    }
    if (result == TypingPauseResult::Resume) TypingPauseReset(w);
    if (result == TypingPauseResult::Return) { p.returnRequested = true; p.confirm = false; p.sel = 0; }
    return result;
}

TypingPauseResult TypingPauseFrame(World::Impl& w, const std::string& activity, bool twoPlayers, int pausePlayer) {
    const auto result = TypingPauseInput(w);
    if (result != TypingPauseResult::Resume) TypingPauseDraw(w, activity, twoPlayers, pausePlayer);
    return result;
}

void World::PortPauseKey(int key) {
    auto& p = impl_->typingPause;
    if (p.keys.size() < 16) p.keys.push_back(key);
}
bool World::PortPauseReturnRequested() {
    const bool requested = impl_->typingPause.returnRequested;
    impl_->typingPause.returnRequested = false;
    return requested;
}
bool World::PortTypingPaused() const {
    if (impl_->gameMode == 4 && impl_->front.menuPage == 12 && impl_->typingDrill.game) return impl_->typingDrill.game->Hud().paused;
    return impl_->cfg.portTyping && impl_->gameMode == 6 && impl_->paused;
}

}  // namespace game
