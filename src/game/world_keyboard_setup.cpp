#include "game/world_keyboard_setup.h"
#include <algorithm>
#include "game/config_ui_draw.h"
#include "game/key_layout.h"
#include "game/language_menu.h"
#include "game/typing_names.h"
#include "game/world_internal.h"
#include "game/world_language_settings.h"
#include "game/key_hints.h"

namespace game {
namespace {
constexpr uint32_t kRed = 0xFFFF2A2A, kWhite = 0xFFF2F2F2, kGrey = 0xFF9AA6C8, kAmber = 0xFFF0C050;
constexpr size_t kMaxFilter = 24;   // code points
constexpr float kListTop = 124, kRowHeight = 24, kLeft = 34.f, kAdvance = 16.f;   // kAdvance: the menu font's advance at scale 1
constexpr int kCodeColumns = 8;      // the list's code column, in menu font cells

using Screen = World::Impl::Front::KeyboardSetupScreen;

bool Assigned(const Screen& s, int player) { return !s.view.keyboard[player].empty(); }

// The rows of the overview, top to bottom: player 1's keyboard, its layout (once a keyboard is assigned), player 2's.
struct Row { int player; bool layout; };
std::vector<Row> Rows(const Screen& s) {
    std::vector<Row> rows;
    for (int p = 0; p < 2; ++p) {
        rows.push_back({p, false});
        if (Assigned(s, p)) rows.push_back({p, true});
    }
    return rows;
}

KeyLayout AutoLayout(const Screen& s) { return KeyLayout(s.view.autoLayout); }

// The layout `player` uses: the chosen one, else the detected one.
KeyLayout LayoutOf(const Screen& s, int player) {
    KeyLayout chosen;
    return KeyLayoutFromCode(s.view.layout[player], &chosen) ? chosen : AutoLayout(s);
}
bool Chosen(const Screen& s, int player) { KeyLayout l; return KeyLayoutFromCode(s.view.layout[player], &l); }

// "Some keys won't work: ISO layout on an ANSI keyboard", empty when the layout's form is the one of the detected keyboard.
std::string FormNotice(const Screen& s, int player) {
    if (!Chosen(s, player) || !s.view.formKnown) return {};
    const KeyForm layout = KeyLayoutForm(LayoutOf(s, player)), keyboard = KeyLayoutForm(AutoLayout(s));
    if (layout == keyboard) return {};
    const std::string a = KeyFormName(keyboard);
    return std::string("Some keys won't work: ") + KeyFormName(layout) + " layout on " + (a == "ANSI" || a == "ISO" ? "an " : "a ") + a + " keyboard";
}

std::string Shorten(const std::string& text, size_t codePoints) {
    if (NameLength(text) <= codePoints) return text;
    std::string out = text;
    while (NameLength(out) > codePoints - 3) NamePop(out);
    return out + "...";
}

void Refilter(Screen& s) {
    std::string query = s.filter;
    std::replace(query.begin(), query.end(), '-', ' ');   // "in-tel" finds the words "in" and "tel"
    s.shown = LanguageFilter(s.entries, query);
    s.list.SetCount(int(s.shown.size()));
    s.list.cursor = 0; s.list.offset = 0;
    s.list.Reveal();
}

void OpenList(World::Impl& w, int player) {
    auto& s = w.front.kbSetup;
    s.listOpen = true; s.listPlayer = player; s.filter.clear(); s.typed.clear();
    s.entries.clear();
    const auto add = [&](const std::string& code, const std::string& name) {
        LanguageEntry e;
        e.code = code; e.english = name;
        e.label = (code.empty() ? "auto" : code) + " " + name;
        std::string folded = LanguageFold(e.label);
        std::replace(folded.begin(), folded.end(), '-', ' ');
        e.folded = folded;
        s.entries.push_back(std::move(e));
    };
    add("", std::string("Detect automatically (") + KeyLayoutCode(AutoLayout(s)) + ")");
    for (const auto& info : KeyLayoutInfos()) add(info.code, info.name);
    s.list = {};
    s.list.visible = 11;
    Refilter(s);
    const std::string& current = s.view.layout[player];   // start on the layout in use
    for (size_t i = 0; i < s.entries.size(); ++i)
        if (s.entries[i].code == current) { s.list.cursor = int(i); s.list.Reveal(); }
    w.Sound(0x121A9);
}

// The menu font has letters and digits only, no hyphen: that is a picture (lang/flags/menu-hyphen.png, tools/make_menu_hyphen.py), tinted like the text
// and with the black shadow the font's text gets (Text in world_tod_menu.cpp). Drawn 8 x 3 px at scale 1 in the middle of a 16 px cell, at x-height.
void MenuHyphen(World::Impl& w, float x, float y, float scale, uint32_t color) {
    const float width = 8.f * scale, height = 3.f * scale;
    const float px = x + (kAdvance * scale - width) * .5f, py = y + 14.f * scale - height * .5f;
    const float shadow = std::clamp(scale * 1.75f, 1.25f, 2.75f);
    w.hud.icons.push_back({"menu-hyphen", px + shadow, py + shadow, width, height, 0xE6000000u});
    w.hud.icons.push_back({"menu-hyphen", px, py, width, height, color});
}
// Letters, digits, spaces and hyphens in the menu font; anything else (parentheses, commas) is drawn in the sans text by the callers. Returns the width.
bool MenuFontText(const std::string& t) {
    return std::all_of(t.begin(), t.end(), [](unsigned char c) { return std::isalnum(c) || c == ' ' || c == '-'; });
}
float MenuCode(World::Impl& w, float x, float y, const std::string& text, float scale, uint32_t color) {
    float at = x;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == '-') { MenuHyphen(w, at, y, scale, color); at += kAdvance * scale; ++i; continue; }
        const size_t end = std::min(text.find('-', i), text.size());
        TodMenuText(w, at, y, text.substr(i, end - i), scale, color);
        at += kAdvance * scale * float(end - i);
        i = end;
    }
    return at - x;
}
void Label(World::Impl& w, float x, float y, const std::string& text, float scale, uint32_t color) {
    if (MenuFontText(text)) MenuCode(w, x, y, text, scale, color);
    else ui::Text(w, x, y + 17.f * scale, text, int(22 * scale), color, false);
}

bool ListFrame(World::Impl& w, uint32_t buttons) {
    auto& f = w.front;
    auto& s = f.kbSetup;
    const bool up = buttons & 0x10, down = buttons & 0x20, confirm = buttons & 0xC, cancel = buttons & 2;
    bool changed = false, cursorMoved = false;
    for (size_t at = 0, n; at < s.typed.size(); at += n) {
        char32_t cp;
        n = NameDecode(s.typed, at, cp);
        if (!n) { n = 1; continue; }
        if (cp == '\b') { if (!s.filter.empty()) { NamePop(s.filter); changed = true; } }
        else if (cp == 1) { s.list.Home(); cursorMoved = true; }
        else if (cp == 2) { s.list.End(); cursorMoved = true; }
        else if (cp == 3) cursorMoved |= s.list.Page(-1);
        else if (cp == 4) cursorMoved |= s.list.Page(1);
        else if (cp >= 32 && cp != 127 && NameLength(s.filter) < kMaxFilter && !(cp == ' ' && s.filter.empty())) { NameAppend(s.filter, cp); changed = true; }
    }
    s.typed.clear();
    if (changed) { Refilter(s); w.Sound(0x3E16A9); }
    if (up) cursorMoved |= s.list.Move(-1, true);
    if (down) cursorMoved |= s.list.Move(1, true);
    if (cursorMoved) w.Sound(0x3E16A9);
    if (cancel) {   // Esc clears the filter first, then leaves
        if (!s.filter.empty()) { s.filter.clear(); Refilter(s); w.Sound(0x500A9); }
        else { s.listOpen = false; w.Sound(0x500A9); return true; }
    } else if (confirm && !s.shown.empty()) {
        const auto& pick = s.entries[size_t(s.shown[size_t(s.list.cursor)])];
        s.requests.push_back({World::KeyboardSetupRequest::Kind::SetLayout, s.listPlayer, pick.code});
        s.view.layout[s.listPlayer] = pick.code;   // shown at once, the host's next view says the same
        s.listOpen = false;
        w.Sound(0x121A9);
        return true;
    }

    TodBlueWall(w);
    const std::string title = "Player " + std::to_string(s.listPlayer + 1) + " Keyboard Layout";
    TodMenuText(w, 320.f - kAdvance * .5f * float(title.size()), 52, title, 1.f, kWhite);
    {   // the filter line, as the language list's
        const bool blink = (w.frame / 30) % 2 == 0;
        TodMenuText(w, kLeft, 92, "Filter", 1.f, kWhite);
        const float x = kLeft + kAdvance * 8.f;
        if (s.filter.empty()) TodMenuText(w, x, 92, "type a layout or code", 1.f, kGrey);
        else {
            ui::Text(w, x, 109, s.filter, 24, kWhite, false);
            if (blink) { const float cx = x + ui::TextWidth(s.filter, 24, false) + 2; ui::Fill(w, cx, 108, cx + 10, 111, kWhite); }
        }
        const std::string count = std::to_string(s.shown.size()) + "/" + std::to_string(s.entries.size());
        ui::Text(w, 612.f - ui::TextWidth(count, 20, false), 109, count, 20, kGrey, false);
    }
    if (s.shown.empty()) TodMenuText(w, 320.f - kAdvance * .5f * 18.f, 220, "No layout matches", 1.f, kGrey);
    constexpr float kRow = .85f;
    for (int row = 0; row < s.list.visible; ++row) {
        const int idx = s.list.offset + row;
        if (idx >= s.list.count) break;
        const auto& e = s.entries[size_t(s.shown[size_t(idx)])];
        const float y = kListTop + kRowHeight * float(row);
        const uint32_t color = idx == s.list.cursor ? kRed : kWhite;
        if (e.code == s.view.layout[s.listPlayer]) ui::Fill(w, 14, y + 8, 22, y + 16, color);   // the layout in use
        if (e.code.empty()) Label(w, kLeft, y, "auto", kRow, color);
        else Label(w, kLeft, y, e.code, kRow, color);
        ui::Text(w, kLeft + kAdvance * kRow * float(kCodeColumns) + 8, y + 17.f * kRow, e.english, 19, color, false);
    }
    if (s.list.count > s.list.visible) {
        const float track = kRowHeight * float(s.list.visible);
        const float thumb = std::max(12.f, track * float(s.list.visible) / float(s.list.count));
        const float y0 = kListTop + (track - thumb) * float(s.list.offset) / float(s.list.count - s.list.visible);
        ui::Fill(w, 622, kListTop, 625, kListTop + track, 0x60FFFFFFu);
        ui::Fill(w, 622, y0, 625, y0 + thumb, kWhite);
    }
    return true;
}
}  // namespace

void KeyboardSetupOpen(World::Impl& w) {
    auto& f = w.front;
    auto view = f.kbSetup.view;   // the host's last view stays until its next one
    f.kbSetup = {};
    f.kbSetup.view = std::move(view);
    f.todScreen = TodScreen::kKeyboardSetup; f.todScreenAge = 0;
    w.Sound(0x121A9);
}

bool KeyboardSetupFrame(World::Impl& w, uint32_t buttons) {
    auto& f = w.front;
    auto& s = f.kbSetup;
    if (s.listOpen) return ListFrame(w, buttons);
    const auto rows = Rows(s);
    s.sel = std::clamp(s.sel, 0, int(rows.size()) - 1);
    if (s.waiting < 0) {
        const bool up = buttons & 0x10, down = buttons & 0x20, confirm = buttons & 0xC, cancel = buttons & 2;
        if (up) { s.sel = (s.sel + int(rows.size()) - 1) % int(rows.size()); w.Sound(0x3E16A9); }
        if (down) { s.sel = (s.sel + 1) % int(rows.size()); w.Sound(0x3E16A9); }
        if (cancel) { f.todScreen = TodScreen::kOptions; f.todSel = 9; w.Sound(0x500A9); return true; }
        if (confirm) {
            const Row row = rows[size_t(s.sel)];
            if (row.layout) OpenList(w, row.player);
            else { s.waiting = row.player; s.requests.push_back({World::KeyboardSetupRequest::Kind::Assign, row.player, {}}); w.Sound(0x121A9); }
            if (s.listOpen) return ListFrame(w, 0);
        }
    }

    TodBlueWall(w);
    constexpr float kTitleScale = 1.25f;
    const std::string title = "Keyboard Setup";
    TodMenuText(w, 320.f - kAdvance * .5f * kTitleScale * float(title.size()), 52, title, kTitleScale, kWhite);
    float y = 100.f;
    for (int p = 0; p < 2; ++p) {
        const bool waiting = s.waiting == p;
        const bool selectedKeyboard = s.waiting < 0 && rows[size_t(s.sel)].player == p && !rows[size_t(s.sel)].layout;
        const uint32_t color = waiting || selectedKeyboard ? kRed : kWhite;
        TodMenuText(w, kLeft, y, "Player " + std::to_string(p + 1), .85f, color);
        const float x = kLeft + kAdvance * .85f * 10.f;
        if (waiting) ui::Text(w, x, y + 15.f, std::string("press Enter on its keyboard (") + kEscapeOrBackspace + ": cancel)", 19, kRed, false);
        else if (Assigned(s, p)) ui::Text(w, x, y + 15.f, Shorten(s.view.keyboard[p], 40), 19, color, false);
        else ui::Text(w, x, y + 15.f, "no keyboard assigned", 19, kGrey, false);
        y += 28.f;
        if (waiting && !s.view.note.empty()) { ui::Text(w, x, y + 4.f, s.view.note, 18, kAmber, false); y += 28.f; }
        if (Assigned(s, p)) {
            const bool selected = s.waiting < 0 && rows[size_t(s.sel)].player == p && rows[size_t(s.sel)].layout;
            const uint32_t c = selected ? kRed : kWhite;
            TodMenuText(w, kLeft + 26.f, y, "Keyboard layout", .72f, c);
            const float vx = kLeft + 26.f + kAdvance * .72f * 16.f;
            const float codeWidth = MenuCode(w, vx, y, KeyLayoutCode(LayoutOf(s, p)), .72f, c);   // the code in the menu font, the remark in sans text
            ui::Text(w, vx + codeWidth + 6.f, y + 13.f, Chosen(s, p) ? "(chosen)" : "(auto-detected)", 19, c, false);
                y += 26.f;
            if (const std::string notice = FormNotice(s, p); !notice.empty()) { ui::Text(w, kLeft + 26.f, y + 4.f, notice, 18, kAmber, false); y += 24.f; }
        }
        y += 14.f;
    }
    ui::Text(w, kLeft, 392.f, s.waiting >= 0 ? std::string(kEscapeOrBackspace) + ": cancel" : std::string("Enter: change    Del: forget keyboard / automatic layout    ") + kEscapeOrBackspace + ": back", 17, kGrey, false);
    return true;
}

bool World::KeyboardSetupScreen() const { return impl_->front.todScreen == TodScreen::kKeyboardSetup; }
bool World::KeyboardSetupWaiting() const { return KeyboardSetupScreen() && impl_->front.kbSetup.waiting >= 0; }
int World::KeyboardSetupWaitingPlayer() const { return KeyboardSetupWaiting() ? impl_->front.kbSetup.waiting : -1; }
bool World::KeyboardLayoutListActive() const { return KeyboardSetupScreen() && impl_->front.kbSetup.listOpen; }
void World::SetKeyboardSetupView(const KeyboardSetupView& v) { impl_->front.kbSetup.view = v; }
void World::KeyboardSetupWaitEnded() { impl_->front.kbSetup.waiting = -1; }
void World::KeyboardSetupDelete() {
    auto& s = impl_->front.kbSetup;
    if (!KeyboardSetupScreen() || s.waiting >= 0 || s.listOpen) return;
    const auto rows = Rows(s);
    const Row row = rows[size_t(std::clamp(s.sel, 0, int(rows.size()) - 1))];
    if (row.layout) s.requests.push_back({KeyboardSetupRequest::Kind::SetLayout, row.player, {}});
    else if (Assigned(s, row.player)) s.requests.push_back({KeyboardSetupRequest::Kind::ForgetKeyboard, row.player, {}});
    else return;
    impl_->Sound(0x500A9);
}
bool World::TakeKeyboardSetupRequest(KeyboardSetupRequest* request) {
    auto& q = impl_->front.kbSetup.requests;
    if (q.empty()) return false;
    *request = std::move(q.front());
    q.erase(q.begin());
    return true;
}
}  // namespace game
