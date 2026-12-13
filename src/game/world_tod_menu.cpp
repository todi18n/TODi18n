// game::World - the Typing of the Dead front end's menu glue: the original menu's drum entries (Arcade, Original,
// Tutorial, Drill, Boss, Rankings, Options, Password Entry, Network), the sub-screens of the front end (Mode Select, Sound
// settings, VS CPU start), the attract demo start and the typing settings file (<save>.typing.ini).

#include "game/tod_tables.h"
#include "game/world_tod_menu.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include "game/menu_text.h"
#include "game/typing_language.h"
#include "game/menu_audio.h"
#include "game/sound_table.h"
#include "game/world_modes.h"
#include "game/world_typing_drill_visuals.h"
#include "game/world_config_menu.h"
#include "game/world_language_settings.h"
#include "game/world_keyboard_setup.h"
#include "game/typing_sound_groups.h"

namespace game {
namespace {
void Panel(World::Impl& w,float l,float t,float r,float b,uint32_t color) { w.hud.menuPanels.push_back({l,t,r,b,color}); }
void Text(World::Impl& w,float x,float y,const std::string& s,float scale=0.72f,uint32_t color=0xFFEDE9DF) {
    w.hud.menuText.push_back({x,y,s,scale,color});
    const size_t first=w.hudSprites.size();
    MenuTextScaled(w.exe,x,y-12*scale,s,0,scale,w.hudSprites);
    for(size_t i=first;i<w.hudSprites.size();++i) {
        auto& d=w.hudSprites[i];
        d.flags|=0x700; d.depth=0.01f; d.tinted=true;
        d.tint[0]=((color>>16)&255)/255.f; d.tint[1]=((color>>8)&255)/255.f; d.tint[2]=(color&255)/255.f;
        d.alpha=((color>>24)&255)/255.f;
    }
    // Match the native font's black shadow when system fonts are unavailable.
    const size_t end=w.hudSprites.size();
    const float offset=std::clamp(scale*1.75f,1.25f,2.75f);
    for(size_t i=first;i<end;++i) {
        auto shadow=w.hudSprites[i];
        shadow.x+=offset;shadow.y+=offset;shadow.depth=.012f;
        shadow.tint[0]=shadow.tint[1]=shadow.tint[2]=0;
        shadow.alpha*=230.f/255.f;
        w.hudSprites.push_back(shadow);
    }
}
void LoadSprites(World::Impl& w,size_t first) {
    for(size_t i=first;i<w.hudSprites.size();++i) {
        if(w.hudSprites[i].id>=0xF74)continue;
        const auto file=w.exe.U32(tod::kSpriteFileTable+uint32_t(w.hudSprites[i].id)*4);
        if(file<w.texFiles.size()&&w.texFiles[file]!=4)w.ProcessRequest({0x54,file});
    }
}
bool TypingSettings(World::Impl& w, bool save) {
    if (w.cfg.savePath.empty()) return true;
    const std::filesystem::path path = w.cfg.savePath+".typing.ini";
    auto& o = w.cfg.typingOptions;
    if (save) {
        std::ofstream out(path);
        if (out) out << "difficulty=" << int(o.difficulty) << "\nlife=" << o.startingLives
                     << "\ncontinue=" << o.continues << "\nword_size=" << int(o.wordSize)
                     << "\nkeyboard=" << int(o.keyboard) << "\nblood_effects=" << int(o.bloodEffects) << "\nlanguage=" << TypingLanguageCode() << '\n';
        if (out) for (int g = 0; g < kTypingSoundGroups; ++g) out << kTypingSoundGroupKeys[g] << '=' << o.soundLevels[size_t(g)] << '\n';
        out.close();
        return bool(out);
    }
    std::ifstream in(path);
    std::string line;
    while (std::getline(in,line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        const auto key = line.substr(0,equal);
        if (key == "language") { TypingLanguageSet(line.substr(equal+1)); continue; }
        int value = -1;
        try { value = std::stoi(line.substr(equal+1)); } catch (...) { continue; }
        bool isSound = false;
        for (int g = 0; g < kTypingSoundGroups; ++g)
            if (key == kTypingSoundGroupKeys[g]) { o.soundLevels[size_t(g)] = std::clamp(value,0,10); isSound = true; }
        if (isSound) continue;
        if (key == "difficulty") o.difficulty = TypingDifficulty(std::clamp(value,0,4));
        else if (key == "life" && (value == 1 || value == 3 || value == 5)) o.startingLives = value;
        else if (key == "continue" && (value == -1 || value == 0 || value == 3 || value == 5 || value == 9)) o.continues = value<0?0:value;
        else if (key == "word_size") o.wordSize = value == 1 ? TypingWordSize::Large : TypingWordSize::Normal;
        else if (key == "keyboard") o.keyboard = value == 1 ? TypingKeyboard::UK : value == 2 ? TypingKeyboard::System : TypingKeyboard::US;
        else if (key == "blood_effects") o.bloodEffects = value != 0;
    }
    return true;
}

// A page of the front end that is drawn by the menu frame below: 12 = the Drill.
void TodPage(World::Impl& w,int page) {
    w.front.menuPage=page; w.front.menuRow=0;
    w.Sound(0x121A9);
}


void TodOpenDrill(World::Impl& w) {
    w.typingDrill.view=0; w.typingDrill.characters.clear();
    w.typingDrill.visualView=-1;
    w.typingDrill.visualSelected=w.typingDrill.visualPrevious=-1;
    TodPage(w,12);
}
// Arcade / Story Mode: the player-join path, credits and unlocks of the original mode handlers, with the saved rules.
void TodStartArcade(World::Impl& w) {
    auto& f=w.front;
    w.cfg.portTyping=true;
    w.ResetTyping();
    w.SoundStopAll();
    if (!w.typingPreviousOptions.valid) {
        auto& saved = w.typingPreviousOptions;
        saved.valid = true; saved.difficulty = w.cfg.difficulty; saved.lives = w.cfg.livesSetting;
        saved.creditSetting = w.cfg.creditSetting; saved.credits = w.cfg.credits; saved.freePlay = w.cfg.freePlay;
    }
    w.cfg.difficulty = int(w.cfg.typingOptions.difficulty);
    w.cfg.livesSetting = w.cfg.typingOptions.startingLives;
    w.cfg.creditSetting = w.cfg.typingOptions.continues==0?-1:w.cfg.typingOptions.continues;
    f.menuCursor=0;
    f.menuConfirmed=true; f.gameType=0;
    w.cfg.freePlay=w.cfg.creditSetting<0;
    w.cfg.credits=w.cfg.freePlay?0:w.cfg.creditSetting+1;
    w.Sound(0x121A9);
}

} // namespace

bool TypingSettingsSave(World::Impl& w) { return TypingSettings(w, true); }
void TypingSettingsLoadOnce(World::Impl& w) { if (!w.front.typingOptionsLoaded) { TypingSettings(w, false); w.front.typingOptionsLoaded = true; } }
void TodMenuText(World::Impl& w, float x, float y, const std::string& text, float scale, uint32_t color) { Text(w, x, y, text, scale, color); }

static void TodStartStory(World::Impl& w);
void TodVsCpuStart(World::Impl& w) {   // the opponent is chosen: the Chapter Select (cfg.vsCpuOpponent already set)
    w.front.todOriginalEntry = false;
    w.typing.resetChapterChoice();
    TodStartStory(w);
}
void TodMenuConfirm(World::Impl& w, int entry) {
    // Carousel order (drum index): Arcade, Original, Tutorial, Drill, Boss, Rankings, Options, Password Entry, Network.
    // Arcade starts the typing campaign at once with the saved rules; Drill, Rankings and Options use the existing pages.
    // Original, Tutorial, Boss, Password Entry and Network are not ported yet.
    switch (entry) {
    case 0:  // Arcade: the library scene starts with the saved rules; Mode Select (Training / Story) over it, then the Chapter Select
        if (!w.front.typingOptionsLoaded) { TypingSettings(w, false); w.front.typingOptionsLoaded = true; }
        w.front.todOriginalEntry = false;
        w.front.todSelectStart = true;
        w.front.todSelect = 1;
        w.front.todSel = 1;
        w.front.todScreenAge = 0;
        TodStartArcade(w);
        break;
    case 1: w.front.todOriginalEntry = true; TodStartStory(w); break;  // Original mode: straight to the Chapter Select (the AC/DC difference of the rules is not modelled)
    case 2:  // Tutorial mode: the lesson select (event mode 8)
        TodLessonSelectInit(w);
        w.front.todScreen = TodScreen::kLessonSelect; w.front.todSel = 0; w.front.todScreenAge = 0;
        w.Sound(0x121A9);
        break;
    case 3: TodOpenDrill(w); break;
    case 4:  // Boss mode: the boss select of the typing build (game type 3)
        if (!w.front.typingOptionsLoaded) { TypingSettings(w, false); w.front.typingOptionsLoaded = true; }
        w.SoundStopAll();
        w.cfg.difficulty = int(w.cfg.typingOptions.difficulty);
        w.cfg.livesSetting = w.cfg.typingOptions.startingLives;
        w.front.menuCursor = 3;
        ModesMenuConfirm(w, 3);
        w.cfg.portTyping = true;
        w.cfg.typingOriginal = true;
        w.ResetTyping();
        break;
    case 5: w.front.todScreen = TodScreen::kRankings; w.front.todSel = 0; w.Sound(0x121A9); break;  // Rankings
    case 6: w.front.todScreen = TodScreen::kOptions; w.front.todSel = 0; w.Sound(0x121A9); break;  // Options
    case 7: TodPasswordOpen(w); break;  // Password Entry
    case 10: TodVsCpuSelectOpen(w); break;  // VS CPU mode
    case 9:  // Configuration Mode
        if (!w.front.typingOptionsLoaded) { TypingSettings(w, false); w.front.typingOptionsLoaded = true; }
        ConfigMenuOpen(w);
        break;
    default: w.Sound(0x121A9); break;
    }
}

// Story Mode: the campaign with the saved rules (difficulty, life, continues); the Chapter Select opens on its first frame
static void TodStartStory(World::Impl& w) {
    if (!w.front.typingOptionsLoaded) { TypingSettings(w, false); w.front.typingOptionsLoaded = true; }
    w.front.todScreen = TodScreen::kNone;
    w.front.todSelectStart = true;
    w.typingStartChooser = true;
    TodStartArcade(w);
}

// The sub-screens of the TOD front end. Mode Select (Tod_e: sprites of typing_scr_tod_msel): two cards, the highlighted one has
// the teal frame, the Story card also the zombie hands; positions fitted against the original's screenshot.
// The blue cracked wall of the Rankings / Options screens (typing_scr_back2, 5 x 4 tiles of 128 x 128)
void TodBlueWall(World::Impl& w) {
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 5; ++col) w.TodSprite(0x8A + row * 5 + col, float(col * 128), float(row * 128), 600.0f, 0);
}

static bool TodScreenFrame2(World::Impl& w);
bool TodScreenFrame(World::Impl& w) {
    if (w.front.todScreen < TodScreen::kFirst || w.front.todScreen > TodScreen::kLast) return false;
    w.hud.menuPanels.clear();
    w.hud.menuText.clear();
    const size_t first = w.hudSprites.size();
    const bool shown = TodScreenFrame2(w);
    TodFinishSprites(w, first);
    return shown;
}
// The menu text drawn since `first` (menu font glyph sprites): their sprite files loaded, drawn as a front-end screen.
void TodFinishSprites(World::Impl& w, size_t first, bool frontEnd) {
    LoadSprites(w, first);
    if (!frontEnd) return;   // in a game the glyphs keep the HUD's flags and depth
    for (size_t i = first; i < w.hudSprites.size(); ++i)
        if (w.hudSprites[i].id < 0xF74) {
            w.hudSprites[i].flags &= ~0x700u;
            // what the original draws far behind (the speech box at depth 31, the tiles and frames at 150 / 200, the Rankings wall at 600) keeps its depth:
            // the select agent (z .9705) stands in front of the speech box and of the backdrop
            if (w.hudSprites[i].depth < 30.0f) w.hudSprites[i].depth = w.hudSprites[i].depth < 0.011f ? 20.0f : 21.0f;
        }
}
static bool TodScreenFrame2(World::Impl& w) {
    auto& f = w.front;
    if (f.todScreen < TodScreen::kFirst || f.todScreen > TodScreen::kLast) return false;
    const uint32_t buttons = (w.pressed & 0xFFF) | ((w.pressed >> 16) & 0xFFF);
    ++f.todScreenAge;
    const bool up = buttons & 0x10, down = buttons & 0x20, left = buttons & 0x40, right = buttons & 0x80;   // the host sends the Left key as 0x40 (lesson select: 0x40 = previous)
    const bool confirm = buttons & 0xC, cancel = buttons & 2;
    auto leave = [&] { f.todScreen = TodScreen::kNone; w.Sound(0x500A9); };
    constexpr uint32_t kRed = 0xFFFF2A2A, kWhite = 0xFFF2F2F2;
    if (f.todScreen == TodScreen::kVsCpuSelect) return TodVsCpuSelectFrame(w, buttons);                  // VS CPU mode
    if (f.todScreen == TodScreen::kConfigLanguage || f.todScreen == TodScreen::kConfigActions) return ConfigMenuFrame(w, buttons);   // Configuration Mode
    if (f.todScreen == TodScreen::kLanguageSettings) return LanguageSettingsFrame(w, buttons);                 // Options > Language settings
    if (f.todScreen == TodScreen::kKeyboardSetup) return KeyboardSetupFrame(w, buttons);                       // Options > Keyboard setup
    if (f.todScreen == TodScreen::kLessonSelect) {  // Tutorial lesson select
        const int r = TodLessonSelectFrame(w, buttons & 0x40, buttons & 0x80, confirm, cancel);  // 0x40 = previous, 0x80 = next (as in the Drill select)
        if (r == 1) {  // back to the main menu: like leaving the boss select (the mode's init, MenuFrame) the lesson music stops and the title voice plays
            f.todScreen = TodScreen::kNone;
            w.SoundStopAll();             // (this also cuts the back sound the lesson select just queued)
            w.Sound(0x500A9);
            w.Sound(0x20000131u | kTypingSoundFlag);
        }
        if (r == 2) {  // the lesson set's scene of lesevtbl (Todus 0x58BE18 = {1,3,9,5,7}), game type 2 -> event mode 8
            static constexpr int kScene[5] = {1, 3, 9, 5, 7};
            if (!f.typingOptionsLoaded) { TypingSettings(w, false); f.typingOptionsLoaded = true; }
            f.tutorialScene = kScene[std::clamp(f.lesson.cursor, 0, 4)];
            f.todScreen = TodScreen::kNone;
            w.SoundStopAll();
            f.menuCursor = 2;
            ModesMenuConfirm(w, 2);
            w.cfg.portTyping = true;
            w.cfg.typingOriginal = true;
            w.ResetTyping();
        }
        return true;
    }
    if (f.todScreen == TodScreen::kModeSelect) {  // Mode Select
        if (left || right) { f.todSel = 1 - f.todSel; w.Sound(0x3E16A9); }
        if (cancel) { leave(); return true; }
        if (confirm) {
            if (f.todSel == 1) { TodStartStory(w); return true; }
            w.Sound(0x121A9);  // Training Mode (the tutorial missions, event mode 6) is not ported yet
        }
        Panel(w, 0, 0, 640, 480, 0xFF0B0F0D);
        Panel(w, 0, 110, 640, 400, 0xFF121A17);
        w.TodSprite(0xDBD, 64, 49, 50.0f, 0);
        w.TodSprite(0xBD6, 192, 81, 50.0f, 0);  // "Press the enter key"
        w.TodSprite(0xDBE, 46, 151, 100.0f, 0, f.todSel == 0 ? 1.0f : 0.75f);
        w.TodSprite(0xDC0, 340, 151, 100.0f, 0, f.todSel == 1 ? 1.0f : 0.75f);
        w.TodSprite(0xDC2, f.todSel == 0 ? 46.0f : 340.0f, 150, 90.0f, 0);
        if (f.todSel == 1) w.TodSprite(0xDC1, 340, 151, 80.0f, 0);
        return true;
    }
    if (f.todScreen == TodScreen::kRankings) {  // Rankings: six lists and EXIT (Todus 0x4A0F00: state 1 = the list, 2..7 = a page)
        static const char* rows[] = {"Arcade Mode Ranking", "Original Mode Ranking", "AC Players Result Ranking",
                                     "AC Chapter Result Ranking", "Boss Mode Ranking", "Drill Mode Ranking", "EXIT"};
        if (f.rankPage) {   // the book pages draw the original's sprite atlas (typing reference) like the Drill's records
            const bool previousReference = w.typingReferenceActive, previousTyping = w.cfg.portTyping;
            w.typingReferenceActive = w.cfg.portTyping = true;
            if (w.modelLoaded.size() < 0x8000) w.modelLoaded.resize(0x8000);
            bool done = false;
            if (f.rankPage == 2 || f.rankPage == 3) {
                TypingScoreUiFrame(w, f.rankBook);
                done = f.rankBook.phase == TypingScoreUi::Done;
            } else if (f.rankPage == 7) {
                w.typingDrill.controller.setProfilePath(w.cfg.savePath.empty() ? std::string{} : w.cfg.savePath + ".typing.drill");
                done = TypingDrillRecordsFrame(w, buttons) == TypingDrillBookAction::Select;
            } else if (f.rankPage >= 4 && f.rankPage <= 6) {
                done = TypingRankingBookFrame(w, f.rankPage, buttons) == TypingDrillBookAction::Select;
            } else done = true;
            w.typingReferenceActive = previousReference;
            w.cfg.portTyping = previousTyping;
            w.pressed &= ~0xc000c;
            if (done) f.rankPage = 0;
            return true;
        }
        if (up) { f.todSel = (f.todSel + 6) % 7; w.Sound(0x3E16A9); }
        if (down) { f.todSel = (f.todSel + 1) % 7; w.Sound(0x3E16A9); }
        if (cancel) { leave(); return true; }
        if (confirm) {
            if (f.todSel == 6) { leave(); return true; }
            w.Sound(0x121A9);
            f.rankPage = f.todSel + 2;
            w.env.ResetBlocks();   // the book (Todus 0x4A75B6) resets both environment blocks: the front end's fog would black out the paper
            w.env.InitInterp();
            if (f.rankPage == 2 || f.rankPage == 3) StartTypingScoreBook(f.rankBook, f.rankPage == 3);
            else if (f.rankPage >= 4) w.typingDrill.bookUi.kind = -1;
            return true;
        }
        TodBlueWall(w);
        w.TodSprite(0xB60, 88, 17, 100.0f, 0);
        for (int i = 0; i < 6; ++i) Text(w, 146, 106.0f + 48.0f * float(i), rows[i], 1.0f, f.todSel == i ? kRed : kWhite);
        w.TodSprite(0xAB9, 256, 413, 100.0f, 0, f.todSel == 6 ? 1.0f : 0.8f);
        return true;
    }
    if (f.todScreen == TodScreen::kOptions) {  // Options
        static const char* rows[] = {"Difficulty", "Life", "Continue", "Word Size", "Sound Test Special Effects",
                                     "Sound Test Music", "Blood Effects", "Language settings", "Sound settings", "Keyboard setup", "Default"};
        auto& o = w.cfg.typingOptions;
        if (!f.typingOptionsLoaded) { TypingSettings(w, false); f.typingOptionsLoaded = true; }
        const auto unlocks = w.typing.originalProgress().unlocks();
        const auto lives = TypingLifeOptions((unlocks & 1) != 0);
        const auto continues = TypingContinueOptions((unlocks & 2) != 0, (unlocks & 32) != 0);
        auto cycle = [](const std::vector<int>& choices, int value, int step) {
            const auto at = std::find(choices.begin(), choices.end(), value);
            const int index = at == choices.end() ? 0 : int(at - choices.begin());
            return choices[(index + int(choices.size()) + step) % choices.size()];
        };
        if (up) { f.todSel = (f.todSel + 11) % 12; w.Sound(0x3E16A9); }
        if (down) { f.todSel = (f.todSel + 1) % 12; w.Sound(0x3E16A9); }
        if (cancel) { leave(); return true; }
        const int change = left ? -1 : (right || confirm) ? 1 : 0;
        if (change) {
            bool changed = true;
            switch (f.todSel) {
            case 0: o.difficulty = TypingDifficulty((int(o.difficulty) + 5 + change) % 5); break;
            case 1: o.startingLives = cycle(lives, o.startingLives, change); break;
            case 2: o.continues = cycle(continues, o.continues, change); break;
            case 3: o.wordSize = o.wordSize == TypingWordSize::Normal ? TypingWordSize::Large : TypingWordSize::Normal; break;
            case 6: o.bloodEffects = !o.bloodEffects; break;   // Blood Effects: the spawns of hit blood and pools check it (Spawn*Blood*)
            case 7: if (confirm) { LanguageSettingsOpen(w); return true; } changed = false; break;   // Language settings: its own screen
            case 8: if (confirm) { f.todScreen = TodScreen::kSoundSettings; f.todSel = 0; w.Sound(0x121A9); return true; } changed = false; break;   // Sound settings: its own list
            case 9:  // todi18n's row: the players' keyboards and layouts
                if (confirm) { KeyboardSetupOpen(w); return true; }
                changed = false;
                break;
            case 10:
                if (confirm) { o.difficulty = TypingDifficulty::Normal; o.startingLives = 3; o.continues = 3; o.wordSize = TypingWordSize::Normal; o.bloodEffects = true; }
                else changed = false;
                break;
            case 11: if (confirm) { leave(); return true; } changed = false; break;
            default: changed = false; break;
            }
            if (changed) { TypingSettings(w, true); w.Sound(0x3E16A9); }
        }
        static constexpr const char* difficulties[] = {"Very Easy", "Easy", "Normal", "Hard", "Very Hard"};
        const std::string values[] = {difficulties[std::clamp(int(o.difficulty), 0, 4)], std::to_string(o.startingLives),
            o.continues == 0 ? "Free" : std::to_string(o.continues), o.wordSize == TypingWordSize::Large ? "Large" : "Normal",
            "No   0", "No   0", o.bloodEffects ? "On" : "Off", "", "", "", ""};
        TodBlueWall(w);
        w.TodSprite(0xEC3, 216, 17, 100.0f, 0);
        for (int i = 0; i < 11; ++i) {
            const uint32_t color = f.todSel == i ? kRed : kWhite;
            const float y = 100.0f + 24.0f * float(i);
            Text(w, 34, y, rows[i], 1.0f, color);
            if (!values[i].empty()) Text(w, 608.0f - 18.0f * float(values[i].size()), y, values[i], 1.0f, color);
        }
        w.TodSprite(0xAB9, 256, 373, 100.0f, 0, f.todSel == 11 ? 1.0f : 0.8f);
        if (f.todSel == 11 && !w.hudSprites.empty()) { auto& d = w.hudSprites.back(); d.flags |= 0x2000; d.tinted = true; d.tint[0] = 1.f; d.tint[1] = d.tint[2] = .16f; }   // EXIT turns red when selected, like the rows
        return true;
    }
    if (f.todScreen == TodScreen::kSoundSettings) {  // Options > Sound settings (todi18n's list): one volume per group of sounds, off or 10..100 %, Left/Right by a step
        auto& o = w.cfg.typingOptions;
        if (!f.typingOptionsLoaded) { TypingSettings(w, false); f.typingOptionsLoaded = true; }
        constexpr int kRows = kTypingSoundGroups + 1;   // the groups, then EXIT
        if (up) { f.todSel = (f.todSel + kRows - 1) % kRows; w.Sound(0x3E16A9); }
        if (down) { f.todSel = (f.todSel + 1) % kRows; w.Sound(0x3E16A9); }
        if (cancel || (confirm && f.todSel == kTypingSoundGroups)) { f.todScreen = TodScreen::kOptions; f.todSel = 8; w.Sound(0x500A9); return true; }
        const int change = left ? -1 : right ? 1 : confirm ? 1 : 0;
        if (change && f.todSel < kTypingSoundGroups) {
            int& level = o.soundLevels[size_t(f.todSel)];
            const int next = (confirm && !right && level == 10) ? 0 : std::clamp(level + change, 0, 10);   // Enter wraps round, the arrows stop at the ends
            if (next != level) {
                level = next;
                TypingSettings(w, true);
                if (const uint32_t sample = TypingSoundGroupSample(f.todSel)) w.Sound(sample);   // hear the new level
            }
        }
        TodBlueWall(w);
        w.TodSprite(0xEC3, 216, 17, 100.0f, 0);
        for (int i = 0; i < kTypingSoundGroups; ++i) {
            const uint32_t color = f.todSel == i ? kRed : kWhite;
            const float y = 100.0f + 24.0f * float(i);
            Text(w, 34, y, kTypingSoundGroupLabels[i], 1.0f, color);
            const std::string value = o.soundLevels[size_t(i)] == 0 ? "off" : std::to_string(o.soundLevels[size_t(i)] * 10);
            Text(w, 608.0f - 18.0f * float(value.size()), y, value, 1.0f, color);
        }
        w.TodSprite(0xAB9, 256, 397, 100.0f, 0, f.todSel == kTypingSoundGroups ? 1.0f : 0.8f);
        if (f.todSel == kTypingSoundGroups && !w.hudSprites.empty()) { auto& d = w.hudSprites.back(); d.flags |= 0x2000; d.tinted = true; d.tint[0] = 1.f; d.tint[1] = d.tint[2] = .16f; }
        return true;
    }
    // 4: Password Entry (world_tod_password.cpp)
    return TodPasswordFrame(w, buttons);
}

// Mode Select over the running library scene: the stage's script is held (attackers), the HUD hidden, the targets cleared.
int TodModeSelectFrame(World::Impl& w) {
    auto& f = w.front;
    const uint32_t buttons = (w.pressed & 0xFFF) | ((w.pressed >> 16) & 0xFFF);
    w.typingResultsActive = true;
    w.attackers = 1;
    w.typing.syncTargets({});
    w.typingCharacters.clear();
    w.targets.clear();
    w.targetCopy.clear();
    w.hudSubtitles.clear();
    ++f.todScreenAge;
    // The original counts 12 s down (720 frames), draws the seconds as 3D digits (Todus 0x4948E0) once 10 or fewer are left,
    // and takes the highlighted card at 0 (Tod_e 0x493800: Training sets the chapter cursor 0x5C3C34 to 0, the chapter-select task
    // then starts mode 6 at 0x494531).
    DrawTypingSelectBackdrop(w);
    const int remaining = 720 - f.todScreenAge;
    if (remaining < 660) DrawTypingCounter(w, std::max(remaining, 0) / 60, false, .15f);
    if (f.todScreenAge > 20) {
        if (buttons & 0xC0) { f.todSel = 1 - f.todSel; w.Sound(0x3E16A9); }
        if (buttons & 2) return -1;
        if ((buttons & 0xC) || remaining <= 0) return f.todSel == 1 ? 1 : 2;  // Story -> Chapter Select, Training -> stage 6 (traevtbl)
    }
    // depths in front of the 3D hall (the cards stand before the easels)
    w.TodSprite(0xDBD, 64, 49, 0.10f, 0);
    w.TodSprite(0xBD6, 192, 81, 0.10f, 0);  // "Press the enter key"
    w.TodSprite(0xDBE, 46, 151, 0.20f, 0, f.todSel == 0 ? 1.0f : 0.75f);
    w.TodSprite(0xDC0, 340, 151, 0.20f, 0, f.todSel == 1 ? 1.0f : 0.75f);
    w.TodSprite(0xDC2, f.todSel == 0 ? 46.0f : 340.0f, 150, 0.18f, 0);
    if (f.todSel == 1) w.TodSprite(0xDC1, 340, 151, 0.16f, 0);
    return 0;
}

// The demo of the idle loop (the English PC demo table 0x59390C: stage 1 scene 4, stage 2 scene 28, stage 4 scene 5, 1536 frames each),
// started as World::StartTypingAttract does for the menu preview, inside the front-end world.
void TodDemoStart(World::Impl& w) {
    static constexpr int stages[] = {0, 1, 3}, scenes[] = {4, 28, 5};
    static constexpr uint32_t music[] = {0x10000001u, 0x10000000u, 0x10000010u};
    const int index = ((w.front.demoIndex % 3) + 3) % 3;
    std::string error;
    if (!w.typingReference.Available() || !w.LoadStageTable(stages[index], &error, 0, 1)) {
        w.front.modeRequest = 3;
        return;
    }
    WorldConfig c = w.cfg;
    c.eventMode = stages[index];
    c.scene = scenes[index];
    c.gameMode = 6;
    c.gameType = 0;
    c.portTyping = true;
    c.typingOriginal = false;
    c.playerState[0] = 0;
    c.playerState[1] = 9;
    c.freePlay = true;
    c.creditSetting = -1;
    c.livesSetting = 5;
    c.seedCounter = 0;
    c.demoIndex = index;
    c.startFrame = w.frame;
    c.firstSerial = w.ts.NextSerial();
    c.carry.valid = false;
    w.cfg.portTyping = true;
    w.cfg.typingOriginal = false;
    w.cfg.freePlay = true;
    w.front.gameType = 0;
    w.front.todDemo = true;
    w.front.todDemoFrames = 0;
    w.typingAttractDemo = index;
    w.FrontStartStage(c);
    w.rank = 7;
    w.rankTimerOn = false;
    w.Sound(music[index] | kTypingSoundFlag);
}
void LoadTypingMenuSettings(World::Impl& w) {
    if (!w.front.typingOptionsLoaded) {
        TypingSettings(w, false);
        // Shared Options can be the first Typing page opened after HOTD boot.
        // Load the same progression/unlocks that the Original popup uses.
        w.cfg.typingOriginal = true;
        w.ResetTyping();
        w.front.typingOptionsLoaded = true;
    }
}
bool SaveTypingMenuSettings(World::Impl& w) { return TypingSettings(w, true); }



// The Drill page of the front end (menuPage 12); called by the front end instead of the classic menu.
void TodMenuFrame(World::Impl& w) {
    auto& f=w.front;
    w.hud.menuPanels.clear();
    w.hud.menuText.clear();
    const size_t spriteStart=w.hudSprites.size();
    if(f.menuPage==12) {TypingDrillMenuFrame(w);LoadSprites(w,spriteStart);}
}

}  // namespace game
