#include "game/world_language_settings.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include "game/config_ui_draw.h"
#include "game/language_menu.h"
#include "game/typing_names.h"
#include "game/world_internal.h"

namespace game {
bool TypingSettingsSave(World::Impl& w);   // world_tod_menu.cpp

namespace {
constexpr uint32_t kRed = 0xFFFF2A2A, kWhite = 0xFFF2F2F2, kGrey = 0xFF9AA6C8;
constexpr size_t kMaxFilter = 24;   // code points
constexpr float kListTop = 124, kRowHeight = 24;

}  // namespace

// Size of lang/flags/NAME.png read from its PNG header, {0, 0} when there is no such picture.
std::pair<int, int> LanguageImageSize(const std::string& name) {
    std::ifstream in(std::filesystem::path(TypingLanguageDirectory()) / "flags" / (name + ".png"), std::ios::binary);
    unsigned char head[24];
    if (name.empty() || !in.read(reinterpret_cast<char*>(head), sizeof head) || head[12] != 'I' || head[13] != 'H') return {0, 0};
    const auto be = [&](int at) { return int(head[at] << 24 | head[at + 1] << 16 | head[at + 2] << 8 | head[at + 3]); };
    return {be(16), be(20)};
}

namespace {
void Refilter(World::Impl::Front::LanguageSettings& s) {
    s.shown = LanguageFilter(s.entries, s.filter);
    s.list.SetCount(int(s.shown.size()));
    s.list.cursor = 0; s.list.offset = 0;
    s.list.Reveal();
}
}  // namespace

void LanguageSettingsOpen(World::Impl& w) {
    auto& f = w.front;
    auto& s = f.langSettings;
    s = {};
    s.entries = LanguageEntries(TypingLanguagesInstalled());
    for (const auto& e : s.entries) s.nativeSize.push_back(e.code.empty() ? std::pair<int, int>{0, 0} : LanguageImageSize("native-" + e.code));
    s.list.visible = 11;
    Refilter(s);
    for (size_t i = 0; i < s.entries.size(); ++i)   // start on the language in use
        if (s.entries[i].code == TypingLanguageCode()) { s.list.cursor = int(i); s.list.Reveal(); }
    f.todScreen = TodScreen::kLanguageSettings; f.todScreenAge = 0;
    w.Sound(0x121A9);
}

bool LanguageSettingsFrame(World::Impl& w, uint32_t buttons) {
    auto& f = w.front;
    auto& s = f.langSettings;
    const bool up = buttons & 0x10, down = buttons & 0x20, confirm = buttons & 0xC, cancel = buttons & 2;
    // typed text: characters extend the filter, '\b' erases one, 1-4 are Home / End / Page Up / Page Down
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
        else { f.todScreen = TodScreen::kOptions; f.todSel = 7; w.Sound(0x500A9); return true; }
    } else if (confirm && !s.shown.empty()) {
        const auto& pick = s.entries[size_t(s.shown[size_t(s.list.cursor)])];
        TypingLanguageSet(pick.code);
        TypingSettingsSave(w);
        f.todScreen = TodScreen::kOptions; f.todSel = 7; w.Sound(0x121A9);   // the menus' selection sound (0x1316A9 is heard as the miss sound)
        return true;
    }

    TodBlueWall(w);
    // the Options screen's look (as todi18n's Sound settings list): the menu's own font, red selected row, white others
    constexpr float kTitleScale = 1.25f, kRow = .85f, kLeft = 34.f, kAdvance = 16.f;   // the font's advance at scale 1 (menu_text.cpp MenuTextAdvance)
    const std::string title = "Language Settings";
    TodMenuText(w, 320.f - kAdvance * .5f * kTitleScale * float(title.size()), 52, title, kTitleScale, kWhite);
    const auto ascii = [](const std::string& t) { return std::all_of(t.begin(), t.end(), [](unsigned char c) { return c < 0x80; }); };
    {   // the filter line: "Filter" and what was typed (the menu font has no "_" or "/": the cursor and the count are sans text)
        const bool blink = (w.frame / 30) % 2 == 0;
        TodMenuText(w, kLeft, 92, "Filter", 1.f, kWhite);
        const float x = kLeft + kAdvance * 8.f;
        if (s.filter.empty()) TodMenuText(w, x, 92, "type a language", 1.f, kGrey);
        else if (ascii(s.filter)) {
            TodMenuText(w, x, 92, s.filter, 1.f, kWhite);
            if (blink) ui::Fill(w, x + kAdvance * float(s.filter.size()) + 2, 108, x + kAdvance * float(s.filter.size()) + 12, 111, kWhite);
        } else {
            ui::Text(w, x, 109, s.filter, 24, kWhite, false);
            if (blink) { const float cx = x + ui::TextWidth(s.filter, 24, false) + 2; ui::Fill(w, cx, 108, cx + 10, 111, kWhite); }
        }
        const std::string count = std::to_string(s.shown.size()) + "/" + std::to_string(s.entries.size());
        ui::Text(w, 612.f - ui::TextWidth(count, 20, false), 109, count, 20, kGrey, false);
    }
    if (s.shown.empty()) TodMenuText(w, 320.f - kAdvance * .5f * 19.f, 220, "No language matches", 1.f, kGrey);
    for (int row = 0; row < s.list.visible; ++row) {
        const int idx = s.list.offset + row;
        if (idx >= s.list.count) break;
        const auto& e = s.entries[size_t(s.shown[size_t(idx)])];
        const float y = kListTop + kRowHeight * float(row);
        const bool selected = idx == s.list.cursor, current = e.code == TypingLanguageCode();
        const uint32_t color = selected ? kRed : kWhite;
        if (current) ui::Fill(w, 14, y + 8, 22, y + 16, color);
        const auto [iw, ih] = s.nativeSize[size_t(s.shown[size_t(idx)])];
        const float baseline = y + 17.f * kRow, advance = kAdvance * kRow;
        // the plain name in the menu font; what the font cannot draw (parentheses, other scripts, accents) in sans text or a picture
        std::string head = e.english, tail;
        if (e.native.empty()) { if (const auto paren = head.find(" ("); paren != std::string::npos) { tail = head.substr(paren + 1); head.resize(paren); } }
        TodMenuText(w, kLeft, y, head, kRow, color);
        float x = kLeft + advance * float(head.size()) + 8;
        if (e.native.empty() && !tail.empty()) ui::Text(w, x, baseline, tail, 19, color, false);
        else if (!e.native.empty() && iw > 0) {   // "(" + the shaped own name + ")"
            ui::Text(w, x, baseline, "(", 19, color, false);
            x += ui::TextWidth("(", 19, false) + 1;
            w.hud.icons.push_back({"native-" + e.code, x, baseline - 22.f, float(iw) * .5f, float(ih) * .5f, color});
            x += float(iw) * .5f + 1;
            ui::Text(w, x, baseline, ")", 19, color, false);
        } else if (!e.native.empty()) ui::Text(w, x, baseline, "(" + e.native + ")", 19, color, false);
    }
    if (s.list.count > s.list.visible) {   // a thin bar at the right edge: where the window is
        const float track = kRowHeight * float(s.list.visible);
        const float thumb = std::max(12.f, track * float(s.list.visible) / float(s.list.count));
        const float y0 = kListTop + (track - thumb) * float(s.list.offset) / float(s.list.count - s.list.visible);
        ui::Fill(w, 622, kListTop, 625, kListTop + track, 0x60FFFFFFu);
        ui::Fill(w, 622, y0, 625, y0 + thumb, kWhite);
    }
    return true;
}

bool World::LanguageSettingsScreen() const { return impl_->front.todScreen == TodScreen::kLanguageSettings; }
void World::LanguageSettingsType(std::string_view utf8) {
    auto& typed = KeyboardLayoutListActive() ? impl_->front.kbSetup.typed : impl_->front.langSettings.typed;   // the layout list shares the host's text path
    if (typed.size() < 256) typed.append(utf8.substr(0, 256 - typed.size()));
}
}  // namespace game
