// TOD main menu, Network entry: the NETWORK CONNECTION screen (original: menu scene 0x12, state machine Todus 0x477260 with the
// handlers 0x477350 menu, 0x477840 create, 0x4778a0 join, 0x477640 wait, 0x4771c0 IP text). Analysis: docs/tod-parity/menu/NETWORK.md.
//
// The screen is not made of the game's sprite files: the original loads four 8-bit bitmaps (tex/scr_etc000..003.bin) into DirectDraw
// surfaces and blits rectangles of a 27-record table (0x5B37D0). todi18n-setup cuts those rectangles into typing_network.bin, one
// texture each, as bank sprites 0xFD5 + record number (src/setup/mkbank.cpp PrepareNetworkScreen).
//
// The session itself belongs to the host program (World::SetNetwork, src/port/play/net_bridge.h): Create opens it, Join connects to the typed
// address, and when it is up the screen asks the host program to start the game (World::NetworkStartRequested). Without a session
// (tests, the world alone) hosting waits for a peer that never comes (PLEASE WAIT until Escape, then CANCEL!!) and joining ends in
// FAILED!! after the connecting screen has run, which is what the original shows when no host answers.
#include "game/config_ui_draw.h"
#include "game/typing_dictionary.h"
#include "game/world_internal.h"
#include "game/world_tod_menu.h"

#include <cstdlib>
#include <string>

namespace game {
namespace {
constexpr int kSpriteBase = 0xFD5;   // bank sprite of network record 0
// records of the original's table
constexpr int kTitle = 0, kCreate = 1, kJoin = 2, kExit = 3, kCreateSel = 4, kJoinSel = 5, kExitSel = 6, kPleaseWait = 7, kFailed = 8,
              kInputIp = 9, kCancel = 10, kBackground = 13, kStrip = 14, kDigit0 = 15, kDot = 25, kUnderline = 26;
// the original's state numbers
constexpr int kMenu = 1, kInput = 4, kConnecting = 5, kWait = 6, kStarting = 7, kReview = 8, kFailedState = 9, kCancelState = 10, kSearching = 11;
constexpr size_t kMaxIp = 15;                 // "255.255.255.255": the edit control refuses a character from the 16th on (0x477250)
constexpr int kConnectFrames = 90;            // without a session: how long the connecting screen runs before FAILED!!
constexpr int kSoundMove = 0x3E16A9, kSoundConfirm = 0x3416A9, kSoundBack = 0x500A9;

void Sprite(World::Impl& w, int record, float x, float y, float depth) { w.TodSprite(kSpriteBase + record, x, y, depth, 0); }

// 0x4771C0: a sprite per character, 21 px apart, digits and '.' only
void IpText(World::Impl& w, float x, float y, const std::string& text) {
    for (char c : text) {
        if ((c >= '0' && c <= '9') || c == '.') Sprite(w, c == '.' ? kDot : kDigit0 + (c - '0'), x, y, 40.0f);
        x += 21.0f;
    }
}

// A session that has come up: the host program starts the game, the screen keeps PLEASE WAIT until it replaces the world.
void Connected(World::Impl& w) {
    w.netStartRequested = true;
    w.front.network.state = kStarting;
    w.front.network.age = 0;
}
}  // namespace

bool TodNetworkOpen(World::Impl& w) {
    if (!w.typingReference.Available() || !w.typingReference.SourceSprite(kSpriteBase + kUnderline)) return false;   // a bank from before the screen
    auto& n = w.front.network;
    n = {};
    w.front.todScreen = TodScreen::kNetwork;
    w.front.todSel = 0;
    w.front.todScreenAge = 0;
    w.Sound(kSoundConfirm);
    return true;
}

bool TodNetworkFrame(World::Impl& w, uint32_t buttons) {
    auto& n = w.front.network;
    ++n.age;
    // 0x476860: every frame after the init the two background sprites and the title, then the state's own drawing
    Sprite(w, kBackground, 0, 0, 200.0f);
    Sprite(w, kStrip, 512, 0, 200.0f);
    Sprite(w, kTitle, 64, 32, 100.0f);
    const bool up = buttons & 0x10, down = buttons & 0x20, confirm = buttons & 0xC, cancel = buttons & 2;
    const bool anyKey = (buttons & 0xFFF) != 0 || n.anyKey;
    n.anyKey = false;
    auto leave = [&] { w.front.todScreen = TodScreen::kNone; };   // 0x476500: back to the main menu
    auto go = [&](int state) { n.state = state; n.age = 0; };
    switch (n.state) {
    case kMenu: {   // 0x477350
        static constexpr int kPlain[3] = {kJoin, kCreate, kExit}, kSelected[3] = {kJoinSel, kCreateSel, kExitSel};
        static constexpr float kPos[3][2] = {{176, 112}, {176, 160}, {272, 416}};   // destination rectangles of the table
        for (int i = 0; i < 3; ++i) Sprite(w, i == n.cursor ? kSelected[i] : kPlain[i], kPos[i][0], kPos[i][1], 50.0f);
        if (up && n.cursor > 0) { w.Sound(kSoundMove); --n.cursor; }
        else if (down && n.cursor < 2) { w.Sound(kSoundMove); ++n.cursor; }
        if (cancel) { w.Sound(kSoundBack); leave(); }
        else if (confirm) {
            const int item = n.cursor;
            n.cursor = 0;
            if (item == 2) { w.Sound(kSoundBack); leave(); }
            else if (item == 1 && w.net) {   // Create Session: open it with this machine's rules (0x476e30)
                TypingSettingsLoadOnce(w);
                const auto& o = w.cfg.typingOptions;
                WorldNetSettings mine;
                mine.difficulty = int(o.difficulty);
                mine.lives = o.startingLives;
                mine.continues = o.continues;
                mine.wordSize = o.wordSize == TypingWordSize::Large ? 1 : 0;
                if (w.net->Host(mine)) { w.Sound(kSoundConfirm); go(kWait); }
                else { w.Sound(kSoundBack); go(kFailedState); }
            }
            else {
                w.Sound(kSoundConfirm); n.ip.clear(); n.pending.clear();
                // Join Session looks for a host on the local network first; the typed address is the fallback (and the way without a session)
                if (item == 0 && w.net && !w.net->NeedsAddress()) {
                    if (w.net->Join("")) go(kConnecting); else { w.Sound(kSoundBack); go(kFailedState); }
                } else
                go(item == 0 ? (w.net && w.net->Search() ? kSearching : kInput) : kWait);
            }
        }
        break;
    }
    case kInput: {  // 0x476e90 phase 1: INPUT IP ADDRESS, the typed text over an underline
        for (char c : n.pending) {
            if (c == '\b') { if (!n.ip.empty()) n.ip.pop_back(); }
            else if (((c >= '0' && c <= '9') || c == '.') && n.ip.size() < kMaxIp) n.ip += c;
        }
        n.pending.clear();
        Sprite(w, kInputIp, 160, 192, 50.0f);
        Sprite(w, kUnderline, 170, 264, 45.0f);
        IpText(w, 170, 224, n.ip);
        if (confirm) {
            if (n.ip.empty()) w.Sound(kSoundBack);
            else if (w.net && !w.net->Join(n.ip)) { w.Sound(kSoundBack); go(kFailedState); }   // not an address
            else { w.Sound(kSoundConfirm); go(kConnecting); }
        } else if (cancel) { w.Sound(kSoundBack); n.cursor = 0; go(kMenu); }
        break;
    }
    case kSearching: {   // (todi18n) PLEASE WAIT while the local network is asked for hosts
        Sprite(w, kPleaseWait, 160, 192, 50.0f);
        if (cancel) { w.net->SearchCancel(); w.Sound(kSoundBack); n.cursor = 0; go(kMenu); break; }
        std::vector<std::string> hosts;
        if (!w.net->SearchPoll(hosts)) break;
        if (hosts.size() == 1) {   // exactly one: connect at once
            if (w.net->Join(hosts[0])) { w.Sound(kSoundConfirm); go(kConnecting); }
            else { w.Sound(kSoundBack); go(kFailedState); }
        } else {   // none: type the address; several: the first one is offered, the player may type another
            if (!hosts.empty()) n.ip = hosts[0].substr(0, hosts[0].find(':'));
            go(kInput);
        }
        break;
    }
    case kConnecting:   // 0x476e90 phase 2: PLEASE WAIT while the host answers, then the join or FAILED!!
        Sprite(w, kPleaseWait, 160, 192, 50.0f);
        if (!w.net) { if (n.age >= kConnectFrames) go(kFailedState); break; }
        if (cancel) { w.net->Cancel(); w.Sound(kSoundBack); go(kCancelState); break; }
        switch (w.net->Poll()) {
        case WorldNetwork::State::Ready: Connected(w); break;
        case WorldNetwork::State::Review: go(kReview); n.cursor = 0; break;
        case WorldNetwork::State::Failed: w.Sound(kSoundBack); go(kFailedState); break;
        default: break;
        }
        break;
    case kReview: {   // (todi18n) the host's word lists would replace the player's own for this game: ask first
        auto& c = w.front.cfgMenu;
        ui::Fill(w, 40, 80, 600, 425, 0xE0101018u);
        ui::TextCentered(w, 320, 100, "THE HOST'S WORD LISTS", 26, 0xFFFFD060u);
        ui::TextCentered(w, 320, 140, "This game is played with the word lists of the host.", 15, 0xFFEDE9DFu, false);
        ui::TextCentered(w, 320, 162, "They replace your own for this game only.", 15, 0xFFEDE9DFu, false);
        ui::TextCentered(w, 320, 184, "Your own word lists are not changed and come back afterwards.", 15, 0xFFEDE9DFu, false);
        ui::TextCentered(w, 320, 206, "Export them first if you want a copy.", 15, 0xFFEDE9DFu, false);
        static const char* const kItems[3] = {"Play with the host's word lists", "Export my word lists", "Cancel"};
        for (int i = 0; i < 3; ++i) ui::TextCentered(w, 320, 270.f + 40.f * float(i), kItems[i], 22, i == n.cursor ? 0xFFFFD060u : 0xFFB8B4AAu);
        if (!c.message.empty()) ui::TextCentered(w, 320, 390, c.message, 15, 0xFF9CE89Cu, false);
        if (c.waiting) { ui::TextCentered(w, 320, 370, "Choose where to save...", 15, 0xFFEDE9DFu, false); break; }   // the file dialog has the keyboard
        if (w.net) switch (w.net->Poll()) {   // the host may have left meanwhile
            case WorldNetwork::State::Failed: w.Sound(kSoundBack); go(kFailedState); return true;
            default: break;
        }
        if (up && n.cursor > 0) { w.Sound(kSoundMove); --n.cursor; }
        else if (down && n.cursor < 2) { w.Sound(kSoundMove); ++n.cursor; }
        if (cancel || (confirm && n.cursor == 2)) { if (w.net) w.net->Cancel(); w.Sound(kSoundBack); go(kCancelState); }
        else if (confirm && n.cursor == 0) { if (w.net && w.net->Accept()) { w.Sound(kSoundConfirm); Connected(w); } else { w.Sound(kSoundBack); go(kFailedState); } }
        else if (confirm) {   // export the player's own edits of this language: the same file dialog as Configuration Mode's Export
            c.action = 2;
            c.dialogKind = 2;
            c.dialogLocation = DictionaryFileName();
            if (const char* dir = std::getenv("TOD_DIALOG_DIR")) c.dialogLocation = std::string(dir) + "/" + c.dialogLocation;
            ++c.dialogSerial;
            c.waiting = 1;
            c.message.clear();
            c.messageAge = 1 << 20;
            w.Sound(kSoundConfirm);
        }
        break;
    }
    case kWait:     // 0x476c30: PLEASE WAIT! for the other player; Escape cancels
        Sprite(w, kPleaseWait, 160, 192, 50.0f);
        if (cancel) { if (w.net) w.net->Cancel(); w.Sound(kSoundBack); go(kCancelState); break; }
        if (!w.net) break;
        switch (w.net->Poll()) {
        case WorldNetwork::State::Ready: Connected(w); break;
        case WorldNetwork::State::Failed: w.Sound(kSoundBack); go(kFailedState); break;
        default: break;
        }
        break;
    case kStarting: // the host program replaces the world on its next frame
        Sprite(w, kPleaseWait, 160, 192, 50.0f);
        break;
    case kFailedState:   // 0x476680 / 0x476830: any key leaves the network menu
        Sprite(w, kFailed, 160, 192, 50.0f);
        if (anyKey) leave();
        break;
    case kCancelState:
        Sprite(w, kCancel, 160, 192, 50.0f);
        if (anyKey) leave();
        break;
    }
    return true;
}

namespace {
constexpr int kNetMessageFrames = 800;   // the original draws a failure message this long
}

void World::Impl::DrawNetworkMessage() {
    if (netMessageFrames <= 0) return;
    --netMessageFrames;
    // FUN_00477ea0 (US): TextOutA at (0 or 0x1b8, 0x1c8) on the back buffer, transparent background, white, the DC's default font
    ui::Text(*this, netMessageRight ? 440.f : 0.f, 456.f + 13.f, netMessage, 16, 0xFFFFFFFFu);
}

void World::ShowNetworkMessage(const std::string& text, bool right) { impl_->netMessage = text; impl_->netMessageRight = right; impl_->netMessageFrames = kNetMessageFrames; }
void World::SetNetwork(WorldNetwork* network) { impl_->net = network; }
bool World::NetworkStartRequested() const { return impl_->netStartRequested; }
bool World::NetworkGameLeft() const { return impl_->netGameLeft; }
void World::EndNetwork() { impl_->cfg.portNetwork = false; impl_->netGameLeft = false; }
bool World::NetworkTextScreen() const { return impl_->front.todScreen == TodScreen::kNetwork && impl_->front.network.state == kInput; }
bool World::NetworkAnyKeyScreen() const {
    return impl_->front.todScreen == TodScreen::kNetwork && (impl_->front.network.state == kFailedState || impl_->front.network.state == kCancelState);
}
void World::NetworkAnyKey() { impl_->front.network.anyKey = true; }
void World::NetworkType(std::string_view text) { impl_->front.network.pending.append(text); }
}  // namespace game
