#include "game/world_config_menu.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include "game/config_ui_draw.h"
#include "game/language_menu.h"
#include "game/typing_catalogue.h"
#include "game/world_language_settings.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/world_internal.h"
#include "game/world_modes.h"
#include "game/world_typing_drill_visuals.h"
#include "game/key_hints.h"

namespace game {

namespace {
struct Lang { std::string code, name, flag; };   // code "" = the built-in English (UK)

// Same order as Options > Language settings (language_menu.h): English (UK), then by full English name; the names stay the short menu names.
std::vector<Lang> Languages() {
    const auto installed = TypingLanguagesInstalled();
    std::vector<Lang> out;
    for (const auto& entry : LanguageEntries(installed)) {
        const std::string code = entry.code.empty() ? "en-GB" : entry.code;
        const auto info = std::find_if(installed.begin(), installed.end(), [&](const auto& i) { return i.code == code; });
        out.push_back({entry.code, info != installed.end() ? info->menu : entry.english, code});
    }
    return out;
}

// flag: a picture in lang/flags (languages). icon: with it the item shows the record book (sprite 0xEAE) and that picture on top.
struct Item { std::string title, flag, caption, icon; float iconAlpha = 1.f; };

constexpr uint32_t kFrameTint = 0xFFFFFFFFu;
// The yellow selector and its arrows draw above everything else on the strip (flag icons, frames, glyph text): a depth in front of them all.
constexpr float kOnTop = .000001f;
// The strip's pictures (flags, their names, the action symbols) sit between the frames (depth 21 on the front-end screens) and the selector with its
// arrows (depth 20, TodFinishSprites): by default a picture draws over every sprite.
constexpr float kPictureDepth = 20.5f;
void Picture(World::Impl& w, const std::string& name, float x, float y, float width, float height, uint32_t color) {
    w.hud.icons.push_back({name, x, y, width, height, color, kPictureDepth});
}

// One frame of a film strip with `items`, state in f.cfgMenu (cursor, slide). Returns 0 stay, 1 back, 2 chosen.
int Strip(World::Impl& w, const std::vector<Item>& items, const char* heading, uint32_t buttons) {
    auto& c = w.front.cfgMenu;
    const int n = int(items.size());
    ++c.age;
    for (int i = 0; i < 20; ++i) w.TodSprite(0xE83 + i, float(i % 5) * 128, float(i / 5) * 128, 200, 0);
    ui::Title(w, 321, 72, heading, 41);
    if (n == 0) return 1;
    c.cursor = std::clamp(c.cursor, 0, n - 1);
    if (c.prev != c.cursor) {
        int d = c.cursor - c.prev;
        if (d > n / 2) d -= n; else if (d < -(n / 2)) d += n;
        c.scroll = d > 0 ? 210.f : -210.f;
        c.prev = c.cursor;
        c.fade = .2f;
    }
    if (c.scroll != 0) { c.scroll += c.scroll >= 0 ? -21.f : 21.f; c.fade += .08f; }
    for (int slot = -1; slot < 3; ++slot) {
        const int idx = ((c.cursor + slot - 1) % n + n) % n;
        const float base = float(slot * 210 - 210) + c.scroll + 216.f;
        if (n < 3 && slot != 1 && (slot == -1 || slot == 2 || idx == c.cursor)) continue;   // short lists: no repeats
        w.TodSprite(0xEA9, base, 90, 150, 0);
        float b;
        if (c.scroll == 0) b = slot == 1 ? 1.f : .2f;
        else if (slot == 1) b = c.fade;
        else b = slot == (c.scroll >= 0 ? 0 : 2) ? 1.2f - c.fade : .2f;
        b = std::clamp(b, 0.f, 1.f);
        const uint32_t grey = uint32_t(b * 255.f);
        const uint32_t tint = 0xFF000000u | (grey << 16) | (grey << 8) | grey;
        const Item& it = items[size_t(idx)];
        if (!it.flag.empty()) {
            Picture(w, it.flag, base + 26, 142, 156, 94, tint);
            // the language's own name over the flag: white with a black stroke (tools/make_native_names.py), shrunk to fit the flag
            static std::map<std::string, std::pair<int, int>> nameSizes;
            auto found = nameSizes.find(it.flag);
            if (found == nameSizes.end()) found = nameSizes.emplace(it.flag, LanguageImageSize("flagname-" + it.flag)).first;
            if (const auto [nw, nh] = found->second; nw > 0) {
                const float scale = std::min(.5f, 146.f / float(nw));
                const float iw = float(nw) * scale, ih = float(nh) * scale;
                Picture(w, "flagname-" + it.flag, base + 26 + (156.f - iw) * .5f, 142.f + (94.f - ih) * .5f, iw, ih, tint);
            }
        }
        else if (!it.icon.empty()) {   // the Drill select's book, the action's symbol on it (white, with a shadow)
            w.TodSprite(0xEAE, base - 24, 131, 100, 0x2000);
            if (!w.hudSprites.empty()) { auto& d = w.hudSprites.back(); d.tinted = true; d.tint[0] = d.tint[1] = d.tint[2] = b; }
            const uint32_t a = uint32_t(it.iconAlpha * 255.f);   // the symbol's opacity (37.5 %)
            Picture(w, it.icon, base + 62, 168, 72, 72, a << 24);
            Picture(w, it.icon, base + 59, 165, 72, 72, (tint & 0x00FFFFFFu) | (a << 24));
        }
        else ui::TextCentered(w, base + 105, 205, it.title, 24, 0xFF000000u | (uint32_t(b * 33) << 16) | (uint32_t(b * 255) << 8));
    }
    const Item& cur = items[size_t(c.cursor)];
    ui::StripSelectorName(w, cur.title);   // the item's name sits in the gap of the selector's top line, as in the Drill select
    const int tick = w.frame % 60;
    const float pulse = 1.f + .05f * std::sin(float(tick) * 6.2831853071795864769f / 60.f);
    w.TodSprite(0xEA8, 322, 194, kOnTop, 0x200A);
    if (!w.hudSprites.empty()) { auto& d = w.hudSprites.back(); d.sx = d.sy = pulse; d.tinted = true; d.tint[0] = d.tint[1] = 1.f; d.tint[2] = .2f; }
    if (tick < 45 && n > 1) {
        const float alpha = tick < 8 ? 1.f : float(45 - tick) / 45.f;
        w.TodSprite(0xEBA, 100, 136, kOnTop, 0, alpha);
        w.TodSprite(0xEBA, 542, 136, kOnTop, 0x17, alpha);
    }
    w.TodSprite(0xEBE, 144, 365, 31, 9);
    if (!cur.caption.empty()) {   // the speech bubble (x 191..624, y 303..414): italic text, centred in both directions
        ui::StripCaption(w, cur.caption);
    }
    if (!c.message.empty() && c.messageAge > 0) {   // status line under the bubble
        for (const auto& l : ui::PlanStripMessage(c.message)) ui::TextCentered(w, l.x, l.baseline, l.text, l.size, 0xFFFFD060u, l.bold);
        --c.messageAge;
        if (c.messageAge == 0) c.message.clear();
    }
    int result = 0;
    if (c.waiting) {   // a file dialog is open: only Escape (give up waiting) is read
        ui::TextCentered(w, 407, 438, (std::string("Waiting for the file dialog ... (") + kEscapeName + ": cancel)"), 18, 0xFFFFD060u, true);
        if (buttons & 2) { c.waiting = 0; c.message = "Cancelled"; c.messageAge = 120; }
    } else if (c.scroll == 0) {
        bool moved = false;
        if ((buttons & 0x40) && n > 1) { c.cursor = (c.cursor + n - 1) % n; moved = true; }
        else if ((buttons & 0x80) && n > 1) { c.cursor = (c.cursor + 1) % n; moved = true; }
        if (moved) { w.Sound(0xA9); c.moved = true; c.moveFrame = c.age; }
        else if (buttons & 0xC) { w.Sound(0x121A9); result = 2; }
        else if (buttons & 2) { w.Sound(0x100A0); w.Sound(0x500A9); result = 1; }
    }
    TodSelectAgent(w, c.moved ? c.age - c.moveFrame : c.age);
    return result;
}
}  // namespace

void ConfigMenuOpen(World::Impl& w) {
    auto& f = w.front;
    f.cfgMenu = {};
    f.cfgMenu.savedLanguage = std::string(TypingLanguageCode());
    // start on the game's current language
    const auto langs = Languages();
    for (size_t i = 0; i < langs.size(); ++i) if (langs[i].code == f.cfgMenu.savedLanguage) f.cfgMenu.cursor = f.cfgMenu.prev = int(i);
    f.todScreen = TodScreen::kConfigLanguage; f.todSel = 0; f.todScreenAge = 0;
    w.Sound(0x121A9);
}

void ConfigMenuReturnFromEditor(World::Impl& w) {
    auto& f = w.front;
    f.todScreen = TodScreen::kConfigActions;
    f.cfgMenu.cursor = f.cfgMenu.prev = 0;
    f.cfgMenu.age = 0; f.cfgMenu.moved = false; f.cfgMenu.scroll = 0;
    f.cfgMenu.launch = false;
}

bool ConfigMenuFrame(World::Impl& w, uint32_t buttons) {
    auto& f = w.front;
    auto& c = f.cfgMenu;
    const auto langs = Languages();
    if (f.todScreen == TodScreen::kConfigLanguage) {
        std::vector<Item> items;
        items.reserve(langs.size());
        for (const auto& l : langs) items.push_back({l.name, l.flag, "Edit, import or export the wordlists of " + l.name});
        const int r = Strip(w, items, "Config mode", buttons);
        if (r == 1) {   // leave: the game's own language comes back
            TypingLanguageSet(c.savedLanguage);
            f.todScreen = TodScreen::kNone;
        } else if (r == 2) {
            c.language = c.cursor;
            TypingLanguageSet(langs[size_t(c.language)].code);
            // the language's saved edits were unusable (moved aside by the loader): say so in the same status line import / export use
            c.message = DictionaryLoadProblem(langs[size_t(c.language)].code);
            c.messageAge = 600;
            f.todScreen = TodScreen::kConfigActions; c.cursor = c.prev = 0; c.age = 0; c.moved = false; c.scroll = 0;
        }
        return true;
    }
    // screen 8: the actions for the chosen language
    const Lang& lang = langs[size_t(std::clamp(c.language, 0, int(langs.size()) - 1))];
    // translation progress of the chosen language (lists the pack ships or the user translated); cached until a language or an edit changes
    static uint32_t progressFor = 0;
    static int progressPercent = 100;
    if (progressFor != TypingLanguageGeneration()) {
        progressFor = TypingLanguageGeneration();
        const auto all = DictOverallProgress();
        progressPercent = DictPercent(all.translatedBanks, all.banks);
    }
    const std::string translated = progressPercent < 100 ? " (" + std::to_string(progressPercent) + " % of the lists translated)" : std::string();
    std::vector<Item> items = {{"Edit", "", "Change the words of " + lang.name + translated, "icon-edit", .375f},
                               {"Import", "", "Load wordlists for " + lang.name + " from a todi18n-" + (lang.code.empty() ? std::string("en-GB") : lang.code) + ".json file", "icon-import", .375f},
                               {"Export", "", "Save the wordlists of " + lang.name + " as a file to share", "icon-export", .375f}};
    const int r = Strip(w, items, lang.name.c_str(), buttons);
    if (r == 1) { f.todScreen = TodScreen::kConfigLanguage; c.cursor = c.prev = c.language; c.age = 0; c.moved = false; c.scroll = 0; }
    else if (r == 2) {
        if (c.cursor == 0) {   // the editor runs in the tutorial's laptop scene (controller kind 6)
            c.launch = true;
            f.tutorialScene = 9;
            f.todScreen = TodScreen::kNone;
            w.SoundStopAll();
            f.menuCursor = 2;
            ModesMenuConfirm(w, 2);
            w.cfg.portTyping = true;
            w.cfg.typingOriginal = true;
            w.ResetTyping();
        } else {   // Import (1) / Export (2): ask the host for a file dialog; ConfigFileDialogResult finishes the job
            c.action = int(c.cursor);
            c.dialogKind = c.action == 1 ? 1 : 2;
            c.dialogLocation = DictionaryFileName();
            if (const char* dir = std::getenv("TOD_DIALOG_DIR")) c.dialogLocation = std::string(dir) + "/" + c.dialogLocation;   // test hook: start the dialog in that folder
            ++c.dialogSerial;
            c.waiting = 1;
            c.message.clear();
        }
    }
    return true;
}
}  // namespace game

namespace game {
World::ConfigDialogRequest World::ConfigDialogPending() const {
    const auto& c = impl_->front.cfgMenu;
    return c.waiting ? ConfigDialogRequest{c.dialogSerial, c.dialogKind, c.dialogLocation} : ConfigDialogRequest{c.dialogSerial, 0, {}};
}

void World::ConfigFileDialogResult(int status, const std::string& path) {
    auto& c = impl_->front.cfgMenu;
    if (!c.waiting) return;   // the player gave up waiting
    c.waiting = 0;
    c.messageAge = 360;
    std::string file = path;
    std::string note;
    if (status == 1) { c.message = "Cancelled"; return; }
    if (status == 2) {   // no dialog on this system: a fixed place next to the save
        std::filesystem::path dir = std::filesystem::path(impl_->cfg.savePath).parent_path();
        if (dir.empty()) dir = ".";
        file = (dir / DictionaryFileName()).string();
        note = " (no file dialog here: " + file + ")";
    }
    if (c.action == 2) {   // export
        if (status == 0 && std::filesystem::path(file).extension().empty()) file += ".json";
        std::string problem;
        c.message = DictionaryExportFile(file, problem) ? "Saved " + std::filesystem::path(file).filename().string() + note : problem;
    } else {
        std::vector<std::string> problems;
        int banks = 0;
        if (DictionaryImportFile(file, problems, &banks)) {
            c.message = "Imported " + std::to_string(banks) + " wordlists" + note;
            for (const auto& p : problems) if (p.rfind("warning", 0) == 0) { c.message += " - " + p; break; }
        } else {
            for (const auto& p : problems) std::fprintf(stderr, "config import: %s\n", p.c_str());   // the screen shows the first only
            c.message = problems.empty() ? std::string("Import failed") : problems.front();
            if (problems.size() > 1) c.message += " (+" + std::to_string(problems.size() - 1) + " more)";
        }
    }
}
}  // namespace game
