// play.exe <game dir> [--audio] [--width W --height H] [--script file --screenshot out.png --frame F]
//          [--renderer d3d11|sdlgpu] [--audio-backend sdl|xaudio2]
//          [--blood red|green|blue|purple]
//
// The game from boot on the native world runtime (World::Boot, the old frontend note (removed)): boot logos, title, attract
// loop, START -> mode select -> game (game mode 6, the old gameplay note (removed)) -> game over -> title. --direct starts a game
// at once instead (the old behaviour: a new game after each game over; --serial / --seed / --credits apply to it).
//   input   - the gun sources of the platform layer (src/port/platform): touch (tap = shot, outside the image / second
//             finger / long press = reload) and controllers. Converted like the hook does for
//             the original (game::MakeWorldInput: 640x480 game pixels, off-screen / reload = off-screen shot) and fed
//             with World::SetInput before every World::Step;
//   render  - the world's draws (Scene::BuildFromWorld: skinning, culling, pass-1 list) + the gameplay HUD
//             (game/hud.*, from World::Hud) through ModelRenderer::DrawGame (GPU backend: D3D11 or SDL_GPU),
//             lighting / fog from scenes/st1_play.scene;
//   sound   - todi18n.exe enables sound by default; play.exe accepts --audio for SDL3 audio (or XAudio2).
// Headless check: --script replays an input script in the hook's format (<boot frame> <player> <x> <y> <buttons>,
// frames counted from boot like the capture's F numbers = world frame) and --screenshot saves --frame.
// Esc pauses/resumes or backs out of menus; quit through the window close button or the mode select's EXIT.
// The trigger also works as start for an inactive player (title, demos, mode select: confirm).
// Keyboard: Up / Down move the cursor, Enter confirms or starts an inactive player. A second device joins as P2
// with its first trigger pull; start (middle button) while playing pauses.
// Physical two-device behaviour is NOT verified (pending a person with two devices).

#include "game/tod_tables.h"
#include "game/glyph_mip.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// WASM-PORT.md section 4: the browser drives the loop (emscripten_set_main_loop_arg, once per animation frame). These only keep the
// page's stats=1 counters (presented frames, CPU time per frame).
EM_JS(void, WasmFrameBegin, (), { Module.resumeAt = performance.now(); });
EM_JS(void, WasmFramePresented, (), { if (Module.resumeAt) Module.busyMs = (Module.busyMs || 0) + (performance.now() - Module.resumeAt); Module.presented = (Module.presented || 0) + 1; });
#endif
#ifdef __ANDROID__
#include <SDL3/SDL_main.h>   // main becomes SDL_main, which SDLActivity calls from libmain.so (android/)
#include <SDL3/SDL_system.h>
#include <android/log.h>
#include "android_data.h"
#include <pthread.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <ctime>
#include <cctype>
#include <chrono>
#include <tuple>
#include <cmath>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>  // MessageBoxA (no game folder found)
#else
#include <unistd.h>  // getpid
#endif

#include "game/exe_image.h"
#include "game/install_config.h"
#include "tools/ctl_server.h"
#include "tools/led_sink.h"
#include "game/hud.h"
#include "game/menu_text.h"
#include "game/save_data.h"
#include "game/sound_driver.h"
#include "game/sound_table.h"
#include "game/world.h"
#include "game/world_digest.h"
#include "port/play/net_bridge.h"
#include "game/world_config_io.h"
#include "game/world_sound.h"
#include "platform/fixed_clock.h"
#include "platform/present_clock.h"
#include "port/text/typing_shaper.h"
#include "game/typing_sound_groups.h"
#include "port/play/display_viewport.h"
#include "port/play/attraction_audio.h"
#include "port/play/keyboard.h"
#include "port/play/score_display_code.h"
#include "port/play/menu_panels.h"
#include "port/play/menu_logo.h"
#include "port/play/settings.h"
#include "port/play/keyboard_setup.h"
#include "port/play/scroll_hint.h"
#include "render/hud_composition.h"
#include "render/output_resolution.h"
#include "render/ui_font.h"
#include "render/key_label_font.h"
#include "assets/asset_override.h"
#include "game/stage.h"
#include "game/typing_language.h"
#include "game/typing_dictionary.h"
#include "render/png_read.h"
#include "game/key_layout.h"
#include "game/typing_names.h"
#include "platform/platform.h"
#include "render/asset_store.h"
#include "render/model_renderer.h"
#include "render/texture_mips.h"
#include "render/prefetch_plan.h"
#include "scene/scene.h"

namespace {
// Strength (percent) of the panels of the front-end pages drawn with menu panels (Rankings, Drill, Extras).
constexpr int kMenuPanelOpacity = 65;

// TOD_KEY_LAYOUT=language (development/tests): the keyboard layout follows the in-game language, in the tutorial's key art and in the
// drill's input (the keys are then read by position and typed as that language's layout would), not the attached keyboard.
bool KeyLayoutByLanguage() {
    static const bool on = [] { const char* v = std::getenv("TOD_KEY_LAYOUT"); return v && std::string_view(v) == "language"; }();
    return on;
}

// The character a typing-mode key press stands for. US / UK read the physical key position (as the original game
// did); SYSTEM uses what the OS layout produces, except the numpad, which has no layout dependence.
// Latin-script keyboards whose letters sit elsewhere than on a US one (German Z / Y, AZERTY A / Q ...): the game's English words are typed on them.
bool LatinLayout(int layout) {
    using L = game::KeyLayout;
    for (const L l : {L::DE, L::FR, L::IT, L::ES, L::LATAM, L::PT, L::PTBR, L::RO, L::TR, L::NG_YORUBA, L::JIS}) if (int(l) == layout) return true;
    return false;
}

// `layout`: the KeyLayout of the player's keyboard (the one chosen in Keyboard setup, else the one detected; 0 = US).
char TypingCharacterFor(const platform::Event& ev, game::TypingKeyboard keyboard, bool positional = false, bool isoKey = false, int layout = 0) {
    // The TOD tutorial teaches key positions (the original's tables are indexed by the US character of a position): whatever the OS
    // layout is, the key in the place of the US "[" counts as "[". The laptop on screen carries the layout's own labels (key_layout.h).
    if (positional && isoKey && ev.scanCode == 100) return char(game::kIsoKeyChar);  // the extra ISO key (left of Z) is a key of its own in the lessons
    if (positional) return game::TypingKeyCharacter(ev.scanCode, ev.shift, game::TypingKeyboard::US);
    if (game::TypingLanguageActive()) {
        // A language with letters of its own is typed on the OS layout through SDL's text input (dead keys compose
        // there): only the numpad is read from the keys.
        return ev.scanCode >= 84 && ev.scanCode <= 99 ? game::TypingKeyCharacter(ev.scanCode, ev.shift, game::TypingKeyboard::US) : char(0);
    }
    if (keyboard == game::TypingKeyboard::US && LatinLayout(layout) && !(ev.scanCode >= 84 && ev.scanCode <= 99)) {
        // The default keyboard setting reads US positions, but a player with a German (or French ...) keyboard types the letters on their caps: the key
        // is typed as that layout's keycap says. Characters the English words do not use (umlauts, accents) type nothing.
        const unsigned char plain = (unsigned char)game::TypingKeyCharacter(ev.scanCode, false, game::TypingKeyboard::US);
        const unsigned char shifted = (unsigned char)game::TypingKeyCharacter(ev.scanCode, true, game::TypingKeyboard::US);
        const unsigned char shiftedTyped = plain >= 'a' && plain <= 'z' ? (unsigned char)(plain - 32) : shifted;
        uint32_t cp = game::KeyTypedFor(game::KeyLayout(layout), plain, shiftedTyped, ev.shift);
        if (ev.altGr) return game::KeyAltGrAsciiFor(game::KeyLayout(layout), ev.scanCode, ev.shift);   // @ # \\ { } [ ] | ~ ^ ` ... where the layout keeps them on AltGr
        if (ev.scanCode == 100 && layout != int(game::KeyLayout::JIS) && layout != int(game::KeyLayout::RO)) cp = ev.shift ? '>' : '<';   // the ISO key left of Z
        if (cp >= 'A' && cp <= 'Z') return char(cp + 32);
        return cp >= 32 && cp < 127 ? char(cp) : char(0);
    }
    if (keyboard != game::TypingKeyboard::System) return game::TypingKeyCharacter(ev.scanCode, ev.shift, keyboard);
    if (ev.scanCode >= 84 && ev.scanCode <= 99) return game::TypingKeyCharacter(ev.scanCode, ev.shift, game::TypingKeyboard::US);
    return ev.layoutChar;
}

// Keyboard for P1's pad bits (0x009C9028): Up 0x10 / Down 0x20 / Left 0x40 / Right 0x80 (mode select, the boss /
// lesson / item selects, name entry), Enter = start 0x8, Space = confirm 0x4, Backspace = reload / back 0x2 (the
// selects' back mask 0x00589170, the rankings' exit)
uint32_t g_keys = 0;
char32_t g_suppressText = 0;  // a key already typed this letter: its text event is skipped
char32_t g_deadAccent = 0;  // a dead key's accent waiting for its letter
bool g_editorKeyByPosition = false;  // the last key press was typed by position in Configuration Mode's editor: its text event is dropped
bool g_textRepeat = false;  // the last key press was an auto-repeat or a numpad key: its text event is ignored
uint32_t KeyBit(platform::Key k) {
    switch (k) {
        case platform::Key::Up:
            return 0x10u;
        case platform::Key::Down:
            return 0x20u;
        case platform::Key::Left:
            return 0x40u;
        case platform::Key::Right:
            return 0x80u;
        case platform::Key::Enter:
            return 0x8u;
        case platform::Key::Escape:
            return play::kEscapeKey;
        case platform::Key::Space:
            return 0x4u;
        case platform::Key::Backspace:
            return 0x2u;
        case platform::Key::G:
            return 0x800u;
        case platform::Key::H:
            return play::kPreviewKey;
        default:
            return 0u;
    }
}

// Public releases advance by one tenth: 1.0, 1.1, ... 1.9, 2.0.
const char* const kReleaseVersion = "0.1";
#if INTPTR_MAX == INT64_MAX
const char* const kBuildName = "2026 11 10 A";
#else
const char* const kBuildName = "2026 11 10 NS32 A";
#endif

float HaltonJitter(uint64_t index, int base) {
    float value = 0, fraction = 1.f / base;
    for (; index; index /= base, fraction /= base) value += fraction * float(index % base);
    return value - .5f;
}
// One line of a --script file: "frame player aimX aimY buttons" (the aim columns are ignored, there is no gun).
struct ScriptLine {
    int frame, player;
    uint8_t buttons;
};

// The script's button bits (1 trigger, 2 reload, 4 start; d-pad 8 up, 16 down, 32 left, 64 right) as device buttons.
uint32_t ScriptDeviceBits(uint8_t b) {
    uint32_t r = 0;
    if (b & 1) r |= 4;
    if (b & 2) r |= 2;
    if (b & 4) r |= 8;
    if (b & 8) r |= 0x10;
    if (b & 16) r |= 0x20;
    if (b & 32) r |= 0x40;
    if (b & 64) r |= 0x80;
    return r;
}

std::vector<ScriptLine> LoadScript(const std::string& path) {
    std::vector<ScriptLine> out;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        ScriptLine s{};
        unsigned b = 0;
        float aimX = 0, aimY = 0;
        if (ss >> s.frame >> s.player >> aimX >> aimY >> b) {
            s.buttons = static_cast<uint8_t>(b);
            out.push_back(s);
        }
    }
    return out;
}

// World::Hud -> game::HudState (the HUD layouts read the original's globals; see game/hud.h for each field).
game::HudState MakeHudState(const game::World& world, int modeAge, uint32_t blink, bool freePlay,
                           bool showScores = false) {
    const auto& h = world.Hud();
    game::HudState s;
    s.gameMode = h.gameMode;
    s.showScores = showScores;
    s.letterbox = static_cast<int8_t>(h.letterbox);
    s.canShoot = h.canShoot ? 1 : 0;
    s.torchCounter = h.frameCounter;
    s.blinkCounter = static_cast<int32_t>(blink);  // 0x005A4D44: held while paused (hud_test: credit lines exact)
    s.bootFrames = static_cast<uint32_t>(modeAge);
    s.flags5900 = h.flags5900;
    // credit line (0x00406CE0): free play, or the shared credits 0x009C8E60 and the coin state 0x00407060 sets: 0 none,
    // 1 fewer than a start costs (0x009C8E78), 2 enough ("PRESS START")
    s.freePlay = freePlay ? 1 : 0;
    s.continueCount = h.continueShown;  // as the CONTINUE screen task drew it this frame (-1: not drawn)
    for (int p = 0; p < 2; ++p) {
        const auto& w = h.player[p];
        auto& d = s.player[p];
        d.state = static_cast<int16_t>(w.state);
        d.lives = static_cast<int16_t>(w.lives);
        d.score = w.score;
        d.credits = static_cast<uint32_t>(h.credits);
        d.coinState = freePlay ? 2 : h.credits == 0 ? 0 : 2;  // (a start costs 0x009C8E78 = 1: state 1 never shows)
    }
    return s;
}

std::vector<game::SpriteDef> HudSprites(game::HudState& s, const game::WorldHud& h) {
    std::vector<game::SpriteDef> out;
    if (h.paused) return out;  // Game_UpdatePause 0x0040E500 skips Game_UpdateMode: no task runs
    auto add = [&](const std::vector<game::SpriteDef>& v) { out.insert(out.end(), v.begin(), v.end()); };
    for (int p = 0; p < 2; ++p) {
        const int state = s.player[p].state;
        if (state == 5)
            add(game::HudPlayerTask(s, p));
        else if (state == 9 && !(h.gameMode == 6 && (h.flags5900 & 0x18) == 0x18))
            add(game::HudIdlePlayer(s, p));
        else if (state == 4)
            add(game::HudCreditLine(s, p));
        else if (state == 10)
            add(game::HudWaitPlayer(s, p));
        else if (state == 6)
            add(game::HudOutPlayer(s, p));
    }
    // CONTINUE screen 0x00460530: only on the frames that task ran (mode-6 sub-state 4). 0x009A2BB8 keeps its value
    // after a continue, so gating on the countdown left "CONTINUE? n" on screen for the rest of the game.
    if (s.continueCount >= 0) add(game::ContinueScreen(s));
    // per-player CONTINUE (0x00414280 -> 0x00416880 / 0x004168C0, retained layer 2: drawn at the end of the frame,
    // head insertion: the later player task's sprites first)
    for (int p = 1; p >= 0; --p)
        if (h.player[p].continueShown >= 0) add(game::ContinuePlayer(p, h.player[p].continueShown));
    return out;
}

// The world's own 2D in game mode 7 / pause (the old twoplayer note (removed)): route map tiles, "GAME OVER" sprite effects
// (0x00499F00: rot 0, blend -1, flags 0xA), and "PAUSE" (0x0040E500: 0x8E7 / 0x8E8 at (160 / 480, 240), depth 0.6,
// flags 0x70A). The pause overlay model 0x93E (alpha 0.5) is not drawn.
game::SubtitleTables g_subtitles;            // loaded in main
std::vector<game::SpriteDef> g_cardSprites;  // the stage title card of the last game frame

// The stage title card (actor 0x60): one ChapterCard::Run() per game frame the world's card task ran
void StepTitleCard(const game::WorldHud& h) {
    static game::ChapterCard card;
    static uint32_t serial = 0;
    g_cardSprites.clear();
    if (h.titleSerial == 0) return;
    if (h.titleSerial != serial) card = game::ChapterCard::Start(h.titleChapter);
    serial = h.titleSerial;
    g_cardSprites = card.Run(0);
}

std::vector<game::SpriteDef> WorldSprites(const game::WorldHud& h, bool includeTitleCard = true) {
    std::vector<game::SpriteDef> out;
    if (includeTitleCard) out.insert(out.end(), g_cardSprites.begin(), g_cardSprites.end());
    for (const auto& l : h.subtitles) {  // voice-line subtitles (task 0x00435AA0, glyphs 0x00436850)
        const auto v = game::SubtitleSprites(g_subtitles, l.group, l.line, 0);
        out.insert(out.end(), v.begin(), v.end());
    }
    for (const auto& e : h.effects) {
        game::SpriteDef d;
        d.id = e.sprite;
        d.x = e.x;
        d.y = e.y;
        d.depth = 1.0f;
        d.sx = e.sx;
        d.sy = e.sy;
        d.alpha = e.alpha;
        d.blend = -1;
        d.flags = 0xA;
        out.push_back(d);
    }
    out.insert(out.end(), h.sprites.begin(), h.sprites.end());  // boss bar / name card / stage-clear screen
    if (h.paused && !h.typingPauseScreen) {  // (not drawn while play.exe's pause menu is up: that frame is the menu alone)
        const auto label = game::HudPause(h.pausePlayer);
        out.insert(out.end(), label.begin(), label.end());
    }
    return out;
}

}  // namespace

// Without a game directory argument (e.g. started by double-click): the project folder is found by walking up from
// the executable to a directory with game\Tod_e.exe; it becomes the working directory (scenes\ are relative to it).
std::string FindGameDir(const char* argv0) {
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(argv0, ec).parent_path();
    for (int up = 0; up < 8 && !p.empty(); ++up, p = p.parent_path()) {
        if (std::filesystem::exists(p / "game" / "Tod_e.exe", ec)) {
            std::filesystem::current_path(p, ec);
            return "game";
        }
        if (p == p.parent_path()) break;
    }
    return {};
}

#ifdef __ANDROID__
static std::filesystem::path g_androidHome;   // the app's external files dir: game/, lang/ and scenes/ are pushed there (docs/ANDROID-PORT.md)
// stdout / stderr go to logcat (tag "todi18n"): Android discards them otherwise.
static void* AndroidLogPump(void* arg) {
    const int fd = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    char buf[1024];
    std::string line;
    for (ssize_t n; (n = read(fd, buf, sizeof buf)) > 0;) {
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] == '\n') { __android_log_write(ANDROID_LOG_INFO, "todi18n", line.c_str()); line.clear(); }
            else line += buf[i];
        }
    }
    return nullptr;
}
static void AndroidRedirectLog() {
    int fds[2];
    if (pipe(fds) != 0) return;
    setvbuf(stderr, nullptr, _IOLBF, 0);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    pthread_t t;
    if (pthread_create(&t, nullptr, AndroidLogPump, reinterpret_cast<void*>(static_cast<intptr_t>(fds[0]))) == 0) pthread_detach(t);
}
#endif

// The folder of the running executable (the installer puts todi18n.ini, lang\ and scenes\ there).
static std::filesystem::path ExecutableDir(const char* argv0) {
    std::error_code ec;
#ifdef __ANDROID__
    if (!g_androidHome.empty()) return g_androidHome;   // there is no executable file; the process is app_process
#endif
#ifdef _WIN32
    wchar_t buf[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buf, 32768);
    if (n > 0 && n < 32768) return std::filesystem::path(buf).parent_path();
#elif defined(__linux__)
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);   // argv[0] is a bare name when started through PATH
    if (!ec && !self.empty()) return self.parent_path();
#endif
    return std::filesystem::absolute(argv0, ec).parent_path();
}

// Optional numeric argument of a front-end shortcut (--drill / --arcade / --boss [N]). Returns 0 when no number follows (the shortcut opens
// its selection), 1 with `value` set when a whole number follows, -1 when something number-like follows that is not a whole number.
static int ShortcutNumber(int argc, char** argv, int i, long& value) {
    if (i + 1 >= argc) return 0;
    const char* t = argv[i + 1];
    const bool numeric = (t[0] >= '0' && t[0] <= '9') || (t[0] == '-' && t[1] >= '0' && t[1] <= '9');
    if (!numeric) return 0;
    char* end = nullptr;
    value = strtol(t, &end, 10);
    return *end == 0 ? 1 : -1;
}


// ---- determinism harness (docs/NETWORK-DETERMINISM.md): the lock-step network layer needs the simulation to be a function of
// the inputs alone. TOD_INPUT_LOG=file records every SetInput call; TOD_INPUT_REPLAY=file feeds a recording back instead of the
// live input; TOD_STATE_LOG=file writes a digest of the world after every step, so two runs (or two machines) can be diffed.
namespace detharness {
struct Recorded { int player = 0; game::WorldInput in; };
static std::string Hex(const std::string& text) {
    static const char* d = "0123456789abcdef";
    std::string out;
    for (unsigned char c : text) { out += d[c >> 4]; out += d[c & 15]; }
    return out.empty() ? "-" : out;
}
static std::string Unhex(const std::string& hex) {
    std::string out;
    if (hex == "-") return out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) out += char(std::stoi(hex.substr(i, 2), nullptr, 16));
    return out;
}
// frame, mode, rand state, per-player state / lives / score, then three hashes: the task list, the draw list with every matrix bit, the HUD sprites
static void WriteState(FILE* f, const game::World& world) {
    const auto& hud = world.Hud();
    const game::WorldDigestParts p = game::WorldDigestOf(world);
    fprintf(f, "%d m%d r%08x p0 %d/%d/%d p1 %d/%d/%d t%016llx d%016llx s%016llx\n", world.Frame(), world.GameMode(), world.RandState(),
            hud.player[0].state, hud.player[0].lives, hud.player[0].score, hud.player[1].state, hud.player[1].lives, hud.player[1].score,
            (unsigned long long)p.tasks, (unsigned long long)p.draws, (unsigned long long)p.sprites);
}
}  // namespace detharness

int main(int argc, char** argv) {
#ifdef __ANDROID__
    AndroidRedirectLog();
#endif
    fprintf(stderr, "todi18n %s (build %s)\n", kReleaseVersion, kBuildName);
#ifdef __ANDROID__
    {   // Android: game data in the external files dir (adb push), saves and settings in the internal storage, found through the .deb's per-user ini
        const char* ext = SDL_GetAndroidExternalStoragePath();
        const char* internal = SDL_GetAndroidInternalStoragePath();
        if (ext && internal) {
            std::error_code ec;
            const std::filesystem::path in(internal);
            setenv("XDG_CONFIG_HOME", (in / "config").c_str(), 1);
            setenv("XDG_DATA_HOME", (in / "data").c_str(), 1);
            g_androidHome = ext;
            // Android keeps a US layout whatever the keyboard is (no system layout can be set on a TV box), so the keys are read by position and
            // typed as the language's layout would (German ö, ä, ü, ß ...), the mode the development variable TOD_KEY_LAYOUT=language gives.
            setenv("TOD_KEY_LAYOUT", "language", 0);
            std::filesystem::create_directories(in / "config" / "todi18n", ec);
            game::InstallConfig c;
            if (!AndroidPrepareData(g_androidHome, in, c)) return 1;   // finds the game (USB stick, shared storage or adb push), prepares the bank
            game::WriteInstallConfig(in / "config" / "todi18n" / "todi18n.ini", c);
            fprintf(stderr, "Android: files %s, user data %s\n", ext, c.user.c_str());
        }
    }
    // Determinism harness (docs/NETWORK-DETERMINISM.md): a launch from the home screen has neither a command line nor an environment, so
    // <files dir>/tod-det.txt, when it exists, supplies them: NAME=VALUE lines are set in the environment, the other lines are the options.
    static std::vector<std::string> detOptions;
    static std::vector<char*> detArgv;
    if (const char* ext = SDL_GetAndroidExternalStoragePath()) {
        std::ifstream f(std::filesystem::path(ext) / "tod-det.txt");
        for (std::string line; std::getline(f, line);) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty()) continue;
            if (line.rfind("--", 0) == 0) {
                std::istringstream words(line);
                for (std::string w; words >> w;) detOptions.push_back(w);
            } else if (const auto eq = line.find('='); eq != std::string::npos) setenv(line.substr(0, eq).c_str(), line.c_str() + eq + 1, 1);
        }
        if (!detOptions.empty()) {
            detArgv.push_back(argv[0]);
            for (auto& o : detOptions) detArgv.push_back(o.data());
            argv = detArgv.data();
            argc = int(detArgv.size());
            fprintf(stderr, "Android: tod-det.txt, %d options\n", argc - 1);
        }
    }
#endif
#ifdef TOD_ONLY_LANGUAGE
    game::TypingLanguageRestrict(TOD_ONLY_LANGUAGE);   // single-language build: nothing else is offered or loaded
    fprintf(stderr, "Single-language build: %s only\n", TOD_ONLY_LANGUAGE);
#endif
#if defined(_WIN32) && defined(PLAY_GUI)
    // todi18n.exe (GUI subsystem): no console of its own. Started from a terminal, print there unless the output is
    // already redirected (a file or pipe handed over by the caller).
    if (GetFileType(GetStdHandle(STD_ERROR_HANDLE)) == FILE_TYPE_UNKNOWN && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
#endif
    std::string dir;
    int firstOpt = 2;
#ifdef PLAY_GUI
    bool audio = true;  // Player launches keep sound enabled with custom game paths and options.
#else
    bool audio = false;  // Command-line tools opt in with --audio, apart from normal no-path launches below.
#endif
    // Installed layout: todi18n.ini beside the executable names the original game folder, the folder with the bank and the voice
    // lines, and the user's data folder (src/game/install_config.h). lang\ and scenes\ are found relative to the executable.
    // Linux (.deb): the per-user ini (~/.config/todi18n, written by `todi18n-setup setup`) comes first, the shared files are in the executable's folder.
    game::InstallConfig install;
    if (const std::filesystem::path userIni = game::UserConfigFile(); !userIni.empty()) install = game::LoadInstallConfig(userIni);
    if (!install.found) install = game::LoadInstallConfig(ExecutableDir(argv[0]) / "todi18n.ini");
    const bool installed = install.found && !install.game.empty();
    if (installed) {
        std::error_code ec;
        std::filesystem::current_path(ExecutableDir(argv[0]), ec);
        if (!install.user.empty()) std::filesystem::create_directories(game::InstallPath(install.user), ec);
    }
    const auto userFile = [&](const char* name) {
        return install.user.empty() ? std::string(name) : (game::InstallPath(install.user) / name).string();
    };
    if (argc < 2 || argv[1][0] == '-') {
        dir = installed ? install.game : FindGameDir(argv[0]);
        firstOpt = 1;
        audio = audio || argc < 2;
        if (dir.empty()) {
            fprintf(stderr,
                    "usage: play <game dir> [--audio] [--width W --height H] [--script file --screenshot out.png --frame F] [--typing-home] %s\n"
                    "(no game folder found next to or above the executable)\n",
                    platform::CommonUsage());
#ifdef _WIN32
            MessageBoxA(nullptr, "Cannot find the game folder (game\\Tod_e.exe) above the executable.\nStart it as: todi18n <game dir>",
                        "todi18n", MB_OK | MB_ICONERROR);
#endif
            return 2;
        }
    } else {
        dir = argv[1];
    }
    int width = 960, height = 720, shotFrame = -1, runFrames = 0, shotEvery = 0, shotFrom = 0, shotPhase = 0;
    int captureRenderWidth = 0, captureRenderHeight = 0;
    bool captureRenderSizeGiven = false;
    uint32_t seed = 902;
    uint32_t firstSerial = 0x10000;  // the play captures: 65551 (history-dependent)
    int credits = -1;                // -1: free play; else that many credits (the play captures: 5)
    bool direct = false;             // --direct: start a game at once (no boot / title / mode select)
    bool typingMode = false;
    bool bossStart = false;        // --boss (with --typing): boss mode (game type 3, boss select scene 0x10) instead of the arcade game
    bool optionsStart = false;     // --options (with --tod-front): open the TOD menu's Options page at once
    bool vsCpuSelectStart = false;   // --vscpu-select: open VS CPU mode's opponent select at once (needs the password flag 0x40)
    bool rankingsStart = false;    // --rankings (with --tod-front): open the TOD menu's Rankings list at once
    bool passwordStart = false;    // --password (with --tod-front): open the TOD menu's Password Entry at once
    bool networkStart = false;     // --network (with --tod-front): open the TOD menu's Network screen at once
    bool netHost = false;          // --net-host: open a session at once (no menu) and start the network game when the other player joins
    std::string netJoin;           // --net-join ADDRESS: join that host at once
    int netPort = 2300;            // --net-port N: the host's TCP / UDP port
    bool lessonsStart = false;     // --lessons (with --tod-front): open the TOD menu's Tutorial lesson select at once
    bool configStart = false;      // --config (with --tod-front): open the TOD menu's Configuration Mode at once
    int arcadeChapter = -1;        // --arcade N: jump straight into arcade chapter N (1..6)
    int vsCpuOpponent = -1;        // --vscpu N (1..5): an Arcade chapter against the computer opponent N (--arcade M picks the chapter)
    bool trainingStart = false;    // --training: the Mode Select confirms Training Mode
    bool arcadeStart = false;      // --arcade: skip the Mode Select (Story) and the title / menu
    bool originalStart = false;    // --original [N]: the menu's Original entry (F-key boxes, coins) instead of Arcade; N as for --arcade
    int bossEntry = -1;            // --boss N: jump straight into boss select entry N (1..10)
    int drillExercise = -1;        // --drill N: jump straight into Drill exercise N (1..13)
    bool drillStart = false;       // --drill (with --tod-front): open the TOD menu's Drill page at once
    int tutorialLesson = 0;        // --tutorial [N] (with --typing): TOD Tutorial lesson N (1..5, default 1), event mode 8 lesevtbl
    bool fullscreenArg = false;    // --fullscreen: start in (borderless) fullscreen for this run, whatever the saved display setting says
    bool todFront = false;         // --tod-front: the original Typing of the Dead title and menu
    bool typingHomeStart = false;  // --typing-home: the front end starts on the Typing of the Dead menu
    std::string configPath;          // --config: a mid-game stage start (WorldConfig + carry from world_test --save-config)
    std::string settingsOverride;    // explicit isolated settings file, also usable by screenshot comparisons
    std::string typingReferenceOverride; // a direct shortcut can select the isolated test data without a shell launcher
    if (installed && !std::getenv("TOD_TYPING_REFERENCE"))   // installed: the bank sits in the data folder, not in the game folder
        typingReferenceOverride = (game::InstallPath(install.data) / "typing_reference.bank").string();
    std::string scriptPath, screenshot, scenePath = "scenes/st1_play.scene", savePath = userFile("todi18n_save.bin");
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> savePatch;
    bool trace = false;  // --trace: one line per game mode / sub-state change and the world's notes (headless checks)
    port::BloodColor bloodOverride = port::BloodColor::Red;
    bool bloodOverrideGiven = false;
    bool noHud = false;        // --no-hud: 3D only (clean screenshots)
    bool pace = false;         // --pace: a headless run steps at 60 Hz instead of as fast as it can
    platform::CommonOptions common;
    for (int i = firstOpt; i < argc; ++i) {
        const std::string a = argv[i];
        if (platform::ParseCommonArg(argc, argv, i, &common)) continue;
        if (a == "--audio")
            audio = true;
        else if (a == "--width" && i + 1 < argc)
            width = atoi(argv[++i]);
        else if (a == "--height" && i + 1 < argc)
            height = atoi(argv[++i]);
        else if (a == "--render-width" && i + 1 < argc) {
            captureRenderWidth = atoi(argv[++i]);
            captureRenderSizeGiven = true;
        } else if (a == "--render-height" && i + 1 < argc) {
            captureRenderHeight = atoi(argv[++i]);
            captureRenderSizeGiven = true;
        }
        else if (a == "--script" && i + 1 < argc)
            scriptPath = argv[++i];
        else if (a == "--screenshot" && i + 1 < argc)
            screenshot = argv[++i];
        else if (a == "--frame" && i + 1 < argc)
            shotFrame = atoi(argv[++i]);
        else if (a == "--every" && i + 1 < argc)
            shotEvery = atoi(argv[++i]);  // with a %d in --screenshot: every N frames up to --frame
        else if (a == "--every-from" && i + 1 < argc)
            shotFrom = atoi(argv[++i]);  // --every: no shots before frame F
        else if (a == "--every-phase" && i + 1 < argc)
            shotPhase = atoi(argv[++i]);  // --every: frames with frame % N == P
        else if (a == "--scene" && i + 1 < argc)
            scenePath = argv[++i];
        else if (a == "--seed" && i + 1 < argc)
            seed = static_cast<uint32_t>(atoi(argv[++i]));
        else if (a == "--run-frames" && i + 1 < argc)
            runFrames = atoi(argv[++i]);  // interactive smoke test: quit after N game frames
        else if (a == "--serial" && i + 1 < argc)
            firstSerial = static_cast<uint32_t>(atoi(argv[++i]));
        else if (a == "--credits" && i + 1 < argc)
            credits = atoi(argv[++i]);
        else if (a == "--direct")
            direct = true;
        else if (a == "--typing") {
            typingMode = true;
            direct = true;
        }
        else if (a == "--vscpu-select")
            vsCpuSelectStart = true;
        else if (a == "--rankings")
            rankingsStart = true;
        else if (a == "--password")
            passwordStart = true;
        else if (a == "--network")
            networkStart = true;
        else if (a == "--net-host")
            netHost = true;
        else if (a == "--net-join" && i + 1 < argc)
            netJoin = argv[++i];
        else if (a == "--net-port" && i + 1 < argc)
            netPort = atoi(argv[++i]);
        else if (a == "--options")
            optionsStart = true;
        else if (a == "--config")
            configStart = true;
        else if (a == "--lessons")
            lessonsStart = true;
        else if (a == "--drill") {  // --drill: the Drill selection; --drill N (1..13): that exercise at once
            drillStart = true;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 13) { drillExercise = int(n) - 1; ++i; }
            else if (r != 0) { fprintf(stderr, "--drill N: N must be a whole number 1..13 (1-3 Speed, 4-6 Reflex, 7-9 Accuracy, 10-12 Special Keys, 13 Final Exam)\n"); return 2; }
        }
        else if (a == "--boss") {  // --boss: the boss select; --boss N (1..10): that entry at once (1 Judgment ... 10 boss rush)
            bossStart = true;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 10) { bossEntry = int(n) - 1; ++i; }
            else if (r != 0) { fprintf(stderr, "--boss N: N must be a whole number 1..10 (the select's carousel order, 10 = boss rush)\n"); return 2; }
        }
        else if (a == "--vscpu") {  // --vscpu N (1..5): Arcade with the VS CPU opponent N as player 2 (test shortcut; the real entry is the drum)
            arcadeStart = true;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 5) { vsCpuOpponent = int(n) - 1; ++i; }
            else { fprintf(stderr, "--vscpu N: N must be a whole number 1..5 (1 = A CITIZEN)\n"); return 2; }
        }
        else if (a == "--arcade") {  // --arcade: the Chapter Select (Mode Select skipped); --arcade N (1..6): that chapter at once
            arcadeStart = true;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 6) { arcadeChapter = int(n) - 1; ++i; }
            else if (r != 0) { fprintf(stderr, "--arcade N: N must be a whole number 1..6\n"); return 2; }
        }
        else if (a == "--training") {  // --training: Arcade -> Mode Select -> Training Mode (stage 6, traevtbl) at once
            arcadeStart = trainingStart = true;
        }
        else if (a == "--original") {  // --original: the Original mode's Chapter Select; --original N (1..6): that chapter at once
            arcadeStart = originalStart = true;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 6) { arcadeChapter = int(n) - 1; ++i; }
            else if (r != 0) { fprintf(stderr, "--original N: N must be a whole number 1..6\n"); return 2; }
        }
        else if (a == "--tutorial") {
            tutorialLesson = 1;
            long n = 0;
            const int r = ShortcutNumber(argc, argv, i, n);
            if (r == 1 && n >= 1 && n <= 5) { tutorialLesson = int(n); ++i; }
            else if (r != 0) { fprintf(stderr, "--tutorial N: N must be a whole number 1..5\n"); return 2; }
        }
        else if (a == "--fullscreen")
            fullscreenArg = true;
        else if (a == "--tod-front")
            todFront = typingHomeStart = true;
        else if (a == "--typing-home")
            typingHomeStart = true;
        else if (a == "--config" && i + 1 < argc)
            configPath = argv[++i];  // world_test --save-config: start at that stage
        else if (a == "--settings" && i + 1 < argc)
            settingsOverride = argv[++i];
        else if (a == "--typing-reference" && i + 1 < argc)
            typingReferenceOverride = argv[++i];
        else if (a == "--save" && i + 1 < argc)
            savePath = argv[++i];  // the port's own save file (headless: none unless given)
        else if (a == "--trace")
            trace = true;
        else if (a == "--blood") {
            if (i + 1 >= argc || !port::ParseBloodColor(argv[++i], bloodOverride)) {
                fprintf(stderr, "--blood must be red, green, blue or purple\n");
                return 1;
            }
            bloodOverrideGiven = true;
        } else if (a == "--no-hud")
            noHud = true;  // screenshots: the 3D scene only (no HUD / world 2D / bitmap screens)
        else if (a == "--pace")
            pace = true;
        else if (a == "--save-patch" && i + 1 < argc) {  // <va>:<hex>[,...] into the loaded save block (tests, as frontend_test)
            for (std::string s = argv[++i]; !s.empty();) {
                const size_t c = s.find(','), colon = s.find(':');
                const std::string one = s.substr(0, c);
                if (colon != std::string::npos && colon < one.size()) {
                    std::vector<uint8_t> b;
                    const std::string hex = one.substr(colon + 1);
                    for (size_t k = 0; k + 1 < hex.size(); k += 2)
                        b.push_back(static_cast<uint8_t>(std::stoul(hex.substr(k, 2), nullptr, 16)));
                    savePatch.emplace_back(static_cast<uint32_t>(std::stoul(one.substr(0, colon), nullptr, 16)), b);
                }
                s = c == std::string::npos ? std::string() : s.substr(c + 1);
            }
        }
    }
    // Diagnostic captures can hold output size fixed while varying the actual
    // scene target. Ordinary screenshot and interactive sizing stays unchanged.
    if (captureRenderSizeGiven && (screenshot.empty() || !port::ValidHudOutputSize(captureRenderWidth, captureRenderHeight))) {
        std::fprintf(stderr, "--render-width and --render-height require a screenshot and a valid paired render size\n");
        return 2;
    }
    // The port's settings (volumes, display). --width / --height / --renderer on
    // the command line win for this run. Interactive runs only: headless screenshots keep the defaults (1x, no filter,
    // the --width x --height target as before).
    play::Settings volumes;
    const std::string settingsPath = settingsOverride.empty() ? userFile("todi18n_settings.ini") : settingsOverride;
    bool sizeGiven = false;
    for (int k = firstOpt; k < argc; ++k) sizeGiven = sizeGiven || std::string(argv[k]) == "--width" || std::string(argv[k]) == "--height";
    if (screenshot.empty() || !settingsOverride.empty()) volumes.Load(settingsPath);
    if (fullscreenArg) volumes.display.fullscreen = true;
    bool rendererGiven = false;
    for (int k = firstOpt; k < argc; ++k) rendererGiven |= std::string(argv[k]) == "--renderer";
    const bool explicitRuntimeRenderer = rendererGiven;
    if (screenshot.empty() && !sizeGiven) {  // the window opens at 2x
        width = 640 * volumes.display.windowScale;
        height = 480 * volumes.display.windowScale;
    }
    static port::AssetStore assets;
    static port::ModelRenderer renderer;
    port::SceneDef def;
    port::Scene scene;
    std::string err;
    if (!assets.Open(dir, &err)) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (bloodOverrideGiven) volumes.display.bloodColor = bloodOverride;
    assets.SetBloodColor(volumes.display.bloodColor);
    if (!def.Load(scenePath, &err) || !scene.Init(assets, def, &err)) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (!typingReferenceOverride.empty()) {
#ifdef _WIN32
        const int referenceEnvironmentResult = _putenv_s("TOD_TYPING_REFERENCE",typingReferenceOverride.c_str());
#else
        const int referenceEnvironmentResult = setenv("TOD_TYPING_REFERENCE",typingReferenceOverride.c_str(),1);
#endif
        if (referenceEnvironmentResult != 0) {
            std::fprintf(stderr,"Cannot select the prepared Typing data\n");
            return 1;
        }
    }
    const std::filesystem::path dataDir = installed ? game::InstallPath(install.data) : std::filesystem::path(dir);   // bank and voice lines
    game::TypingVoiceSetDirectory(installed && !install.voice.empty() ? install.voice : (dataDir / "voice").string());  // generated translated voice lines live in the game folder
    const char* typingReferenceSetting = std::getenv("TOD_TYPING_REFERENCE");
    const auto typingReferencePath = typingReferenceSetting && *typingReferenceSetting
        ? std::filesystem::path(typingReferenceSetting) : dataDir/"typing_reference.bank";
    if (std::filesystem::exists(typingReferencePath) && !assets.LoadTypingReference(typingReferencePath.string(), &err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    g_subtitles.Load(assets.Exe());
    if (screenshot.empty()) {
        // The front end's textures decode during the boot logos (10 s of idle): the title flythrough's
        // section objects (Tod_e title object table 0x591000: 4-byte records {s16 model, s16 flag}; the title's list
        // {1, 2, 3, 0x22, 0x2E} is built in code, see TodTitleInit), the title and menu sprite files.
        const game::ExeImage& exe = assets.Exe();
        for (const int o : {1, 2, 3, 0x22, 0x2E}) {
            const int modelId = exe.S16(game::tod::kTitleObjectTable + static_cast<uint32_t>(o * 4));
            uint16_t file = 0;
            if (modelId > 0 && exe.Read(game::tod::kModelToPolfile + static_cast<uint32_t>(modelId) * 2, &file, 2))
                assets.PrefetchPolFile(assets.PolFileName(static_cast<uint32_t>(file)));
        }
        for (const char* f : {"scr_title.bin", "scr_etc_1.bin", "scr_common.bin", "scr_opt_moji05.bin", "common.bin"})
            assets.PrefetchTexFile(f);
    }
    game::WorldConfig loaded;  // --config: read first (the World loads that stage's table)
    if (!configPath.empty() && !game::LoadWorldConfig(configPath, &loaded, &err)) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    game::World world;
    play::NetBridge net(static_cast<uint16_t>(netPort));
    std::string netPauseKeys;   // network game: pause screen keys pressed here, sent with the next frame's input
    const bool netCli = netHost || !netJoin.empty();   // --net-host / --net-join: the session starts with the program
    bool netGame = false;                              // the next startGame() boots a network game
    int netEndedSlot = -1;                             // the session broke off but the game goes on locally: the slot of this machine's player (every keyboard types for it), else -1
    game::WorldNetSettings netRules;
    if (!world.Load(dir, configPath.empty() ? 0 : loaded.eventMode, &err)) {
        fprintf(stderr, "world: %s\n", err.c_str());
        return 1;
    }
    world.SetNetwork(&net);
    game::WorldConfig cfg;
    cfg.eventMode = 0;  // st1evtbl.bin
    cfg.scene = 0;      // 0x009A2BC0 at the start of a game (play captures)
    cfg.gameMode = 6;
    cfg.playerState[0] = 0;  // P1 pressed start
    cfg.playerState[1] = 9;
    // 0x009A32A0 (frames since boot; any value gives a valid game). Defaults = the play captures (game start at boot
    // frame 901, seed counter 902), so --script replays match them; --seed overrides.
    cfg.seedCounter = seed;
    cfg.firstSerial = firstSerial;
    if (credits >= 0) {
        cfg.freePlay = false;
        cfg.credits = credits;
    }
    cfg.startFrame = 901;
    cfg.gameOver = true;        // run the game-over screen and route map (mode 7) to the title, then restart
    if (!configPath.empty()) {  // frames, seed, serial, players and carry as the capture's stage start (direct start)
        cfg = loaded;
        cfg.gameOver = true;
        direct = true;
    }
    const std::vector<ScriptLine> script = scriptPath.empty() ? std::vector<ScriptLine>() : LoadScript(scriptPath);
    if (!typingMode && !direct) todFront = typingHomeStart = true;  // the TOD build opens with the original title and menu
    if (netCli) { direct = false; todFront = typingHomeStart = true; }
    const bool bossMenu = bossStart && todFront;  // with the TOD front end --boss goes through its menu; otherwise the old direct start (below)
    if (drillStart || configStart || lessonsStart || passwordStart || networkStart || rankingsStart || vsCpuSelectStart || optionsStart || arcadeStart || bossMenu) { direct = false; todFront = typingHomeStart = true; }  // --drill starts in the front end, not in a stage
    cfg.portTyping = typingMode;
    if (bossStart && !bossMenu) { cfg.gameType = 3; cfg.scene = 0x10; }

    if (tutorialLesson > 0) {  // the lesson select's confirm (world_tod_menu.cpp): game type 2, lesevtbl scene {1,3,9,5,7}[lesson - 1]
        static constexpr int kTutorialScene[5] = {1, 3, 9, 5, 7};
        cfg.gameType = 2;
        cfg.eventMode = 8;
        cfg.scene = kTutorialScene[tutorialLesson - 1];
        cfg.typingOriginal = true;
    }
    if (const char* dbg = std::getenv("TOD_START")) {  // debug: "gameType:scene" (hex scene), e.g. 0:11
        int gt = 0, sc = 0;
        if (std::sscanf(dbg, "%d:%x", &gt, &sc) == 2) { cfg.gameType = gt; cfg.scene = sc; }
    }
    if (typingMode) {
        cfg.portFeatures = true;
        if (configPath.empty()) {
            cfg.difficulty = int(cfg.typingOptions.difficulty);
            cfg.livesSetting = cfg.typingOptions.startingLives;
            if (credits < 0) {
                cfg.creditSetting = cfg.typingOptions.continues;
                cfg.freePlay = cfg.typingOptions.continues < 0;
                cfg.credits = cfg.freePlay ? 0 : cfg.typingOptions.continues;
            }
        }
    }
    size_t scriptPos = 0;
    // Test-only keyboard edges through the same menu/input path as real keys (frame, held key bits).
    std::vector<std::pair<int, uint32_t>> keyScript;
    size_t keyScriptPos = 0;
    if (const char* path = getenv("TOD_PLAY_KEYS")) {
        std::ifstream f(path);
        int frame;
        uint32_t bits;
        while (f >> frame >> bits) keyScript.emplace_back(frame, bits);
    }
    FILE* inputLog = getenv("TOD_INPUT_LOG") ? fopen(getenv("TOD_INPUT_LOG"), "w") : nullptr;
    FILE* stateLog = getenv("TOD_STATE_LOG") ? fopen(getenv("TOD_STATE_LOG"), "w") : nullptr;
    std::map<int, std::vector<detharness::Recorded>> inputReplay;   // frame -> the SetInput calls made before that Step
    const bool replaying = getenv("TOD_INPUT_REPLAY") != nullptr;
    if (replaying) {
        std::ifstream f(getenv("TOD_INPUT_REPLAY"));
        int frame, player, cancel, items, mods;
        uint32_t held, pressed;
        std::string text;
        while (f >> frame >> player >> held >> pressed >> cancel >> items >> mods >> text) {
            detharness::Recorded r;
            r.player = player; r.in.held = held; r.in.pressed = pressed; r.in.typingCancel = cancel != 0;
            r.in.typingItems = uint8_t(items); r.in.typingMods = uint8_t(mods); r.in.typingText = detharness::Unhex(text);
            inputReplay[frame].push_back(r);
        }
    }
    uint32_t blink = 0;
    uint8_t scriptButtons[2] = {};
    bool scriptJoined[2] = {};
    // Script input of frame fr (as world_test / the hook's ApplyScript): every line up to fr applies; several lines in
    // one frame OR their button edges.
    game::WorldInput in[2];
    auto netMe = [&](int p) { return p == 0 && net.Playing() ? net.Slot() : p; };   // the world slot a local keyboard input belongs to
    std::string typingKeys[2];
    uint8_t shiftMods = 0, sentShiftMods = 0;  // physical Shift state for the tutorial's Shift pages
    std::array<uint8_t, 32> heldKeys = {};     // every physical key held (bit = USB usage), for the tutorial laptop's key lights
    bool typingCancel[2] = {};
    uint8_t typingItems[2] = {};
    uint32_t typingKeyboardIds[2] = {};
    bool typingKeyboardSetThisSession[2] = {};   // Keyboard setup assigned this player a keyboard (also when two identical models cannot be saved by name)
    uint32_t typingButtons[2] = {};
    uint8_t typingShift[2] = {};
    auto scriptFrame = [&](int fr) {
        uint8_t pressedNow[2] = {};
        while (scriptPos < script.size() && script[scriptPos].frame <= fr) {
            const ScriptLine& s = script[scriptPos++];
            pressedNow[s.player] |= static_cast<uint8_t>(s.buttons & ~scriptButtons[s.player]);
            scriptButtons[s.player] = static_cast<uint8_t>(s.buttons);
            scriptJoined[s.player] = true;
        }
        for (int q = 0; q < 2; ++q)
            if (scriptJoined[q]) {
                in[q] = game::WorldInput{};
                in[q].held = ScriptDeviceBits(scriptButtons[q]);
                in[q].pressed = ScriptDeviceBits(static_cast<uint8_t>(scriptButtons[q] & ~(scriptButtons[q] & ~pressedNow[q])));
            }
    };
    auto startGame = [&] {
        scriptPos = 0;
        if (!script.empty()) {  // the Stage_Start frame reads input too
            scriptFrame(direct ? cfg.startFrame : 0);
            for (int q = 0; q < 2; ++q) world.SetInput(q, in[q]);
        }
        if (direct && !netGame) {   // a network game always boots the Arcade entry below, also under --typing (which implies --direct): a single-player stage here would not be the host's game
            if (typingMode) {
                // Keep the native front end available after the campaign ends
                // or the pause menu returns to the title.
                cfg.savePath = savePath;
                game::DictionarySetUserPrefix(savePath);   // the user's word-list edits (Configuration Mode), loaded with each language
                game::DictionaryInstallHook();
                port::InstallTypingShaper();   // words edited in glyph languages are shaped at run time
                game::TypingLanguageLoadSetting(savePath + ".typing.ini");
                game::TypingSoundLevelsLoad(savePath + ".typing.ini", cfg.typingOptions.soundLevels);   // Options > Sound settings
                game::DictionaryLoadUser(game::TypingLanguageCode());   // English has no hook call when the settings name no language
                // --tod-front / --typing-home: leaving the direct start (e.g. a --tutorial lesson's Return) goes to the TOD front end
                cfg.portStartTypingHome = typingHomeStart;
                cfg.portTodFront = todFront;
                world.Boot(cfg);
            }
            cfg.portStageResults = screenshot.empty() || getenv("TOD_PLAY_MENU") || getenv("TOD_STAGE_RESULTS");
            return world.StartStage(cfg, &err);
        }
        game::WorldConfig boot;  // World::Boot: frame 0; playable menus load saved rules, native captures use explicit defaults.
        boot.creditSetting = credits >= 0 ? credits - 1 : -1;
        boot.startFrame = 0;
        boot.gameOver = true;
        boot.portStartTypingHome = typingHomeStart;
        boot.portTodFront = todFront;
        boot.portDrillExercise = drillExercise;
        boot.portArcadeChapter = arcadeChapter;
        boot.vsCpuOpponent = vsCpuOpponent;
        boot.portTrainingStart = trainingStart;
        boot.portSkipModeSelect = arcadeStart && !getenv("TOD_SHOW_MODE_SELECT");  // TOD_SHOW_MODE_SELECT=1: --arcade keeps the Mode Select (test)
        boot.portBossEntry = bossEntry;
        if (arcadeStart) boot.portTodMenuEntry = originalStart ? 1 : 0;  // carousel index of Arcade / Original
        if (bossMenu) boot.portTodMenuEntry = 4;    // Boss
        if (drillStart) boot.portTodMenuEntry = 3;  // carousel index of Drill
        if (vsCpuSelectStart) boot.portTodMenuEntry = 10;   // VS CPU mode
        if (rankingsStart) boot.portTodMenuEntry = 5;  // Rankings
        if (passwordStart) boot.portTodMenuEntry = 7;  // Password Entry
        if (networkStart) boot.portTodMenuEntry = 8;   // Network
        if (optionsStart) boot.portTodMenuEntry = 6;   // Options
        if (lessonsStart) boot.portTodMenuEntry = 2;  // Tutorial mode: the lesson select
        if (configStart) boot.portTodMenuEntry = 9;  // Configuration Mode
        if (netGame) {   // a network game: the Arcade entry's Chapter Select with the host's rules, the same on both machines whatever this one saved
            boot.portNetwork = true;
            boot.netSettings = netRules;
            boot.portTodMenuEntry = 0;   // Mode Select and Chapter Select as in the original (only --arcade, the test shortcut, skips the Mode Select)
        }
        boot.portStageResults = getenv("TOD_STAGE_RESULTS") != nullptr;  // capture the page with original-menu replay inputs
        if (screenshot.empty() || netGame ||
            (getenv("TOD_PLAY_MENU") && !getenv("TOD_PLAY_MENU_NATIVE_BOOT"))) {  // native boot for matched replay captures
            boot.portFeatures = true;  // back button on the item select
            boot.portStageResults = true;
        }
        // Playable sessions use the saved gameplay rules from the first run after launch.
        // Native replay captures keep their explicit WorldConfig settings.
        boot.applySaveSettings = boot.portFeatures && !netGame;
        // the port's own save (rankings, grades, items, options); the original's files are only read when it is absent
        bool saveGiven = false;
        for (int k = firstOpt; k < argc; ++k) saveGiven = saveGiven || std::string(argv[k]) == "--save";
        if (screenshot.empty() || saveGiven) boot.savePath = savePath;
        boot.savePatch = savePatch;
        if (typingMode || todFront) {  // the front end's user word-list edits (Configuration Mode), loaded with each language
            game::DictionarySetUserPrefix(savePath);
            game::DictionaryInstallHook();
        }
        port::InstallTypingShaper();
        world.Boot(boot);
        if (typingMode || todFront) game::DictionaryLoadUser(game::TypingLanguageCode());   // English: no hook call when the settings name no language
        return true;
    };
    // Platform: window + gun source (none for headless screenshots), GPU device (swap chain or off-screen target).
    const bool headless = !screenshot.empty();
    platform::Platform plat;
    platform::Options po;
#ifdef __EMSCRIPTEN__
    po.title = "todi18n";  // the browser tab title; the version means little there
#else
    po.title = std::string("todi18n") + " - " + kReleaseVersion;
#endif
    po.width = width;
    po.height = height;
    po.window = !headless;
    po.hidden = true;  // apply saved fullscreen before SDL exposes the initial decorated window
    po.interactive = true;
    po.gles = common.renderer == platform::Renderer::Gles2;
    po.autoRenderer = !explicitRuntimeRenderer && !headless;  // no --renderer: D3D11 on Windows, else SDL_GPU or GLES2 by what works here
    if (!plat.Init(po, &err)) {
        fprintf(stderr, "platform: %s\n", err.c_str());
        return 1;
    }
    if (po.autoRenderer) common.renderer = plat.SelectedRenderer();
    // The frame is rendered at the internal resolution (Render Scale x 640x480; headless: the --width x --height target) and
    // presented into the window's 4:3 image rectangle. The window opens at 2x (or --width / --height); --fullscreen and F11 /
    // Alt+Enter switch to the borderless desktop.
    if (!headless && volumes.display.fullscreen && !plat.SetFullscreen(true)) {
        volumes.display.fullscreen = false;
        fprintf(stderr, "Fullscreen is unavailable; using a window\n");
    }
    // Showing applies SDL's pending fullscreen state without exposing the windowed frame. Do this before sizing
    // the renderer: hidden windows still report their windowed dimensions and SDL_GPU cannot acquire their swap chain.
    if (!plat.ShowWindow(&err)) {
        fprintf(stderr, "platform: %s\n", err.c_str());
        return 1;
    }
    int initialWindowW = width, initialWindowH = height;
    if (!headless) plat.ClientSize(&initialWindowW, &initialWindowH);
    float viewportAspect = play::DisplayViewportAspect(volumes.display.viewport, initialWindowW, initialWindowH);
    const auto initialImage =
        play::DisplayImageRect(initialWindowW, initialWindowH, viewportAspect, volumes.display.stretch, volumes.display.integerScale);
    const int authoredH = headless ? (captureRenderSizeGiven ? captureRenderHeight : height) : 480 * volumes.display.renderScale;
    const int authoredW = headless ? (captureRenderSizeGiven ? captureRenderWidth : width)
                                  : static_cast<int>(std::lround(authoredH * viewportAspect));
    const auto initialSize = port::ChooseOutputResolution(static_cast<port::OutputResolution>(volumes.display.resolutionMode), authoredW,
                                                          authoredH, initialImage.w, initialImage.h);
    const int renderH = initialSize.height, renderW = initialSize.width;
    std::string displayNotice;
    auto gpu = plat.CreateGpu(common.renderer, renderW, renderH, false, 0, &err);
    if (!gpu || !renderer.Init(gpu.get(), &err)) {
        fprintf(stderr, "renderer %s: %s\n", platform::Name(common.renderer), err.c_str());
        if (po.autoRenderer) fprintf(stderr, "(chosen automatically; --renderer d3d11|sdlgpu|gles2 forces another one)\n");
        return 1;
    }
    if (headless) {
        volumes.display.graphics.syncInterval = 0;
        volumes.display.graphics.allowTearing = false;
        volumes.display.graphics.lowLatency = false;
    }
    const auto compatible = play::SupportedGraphicsOptions(volumes.display.graphics, gpu->GetGraphicsCapabilities());
    if (compatible != volumes.display.graphics)
        displayNotice = "Some saved options are unavailable on this renderer. Your preferences have been kept.";
    // World is loaded but has not booted yet; its HUD cannot identify a
    // --typing start until startGame() below.
    if (!gpu->ConfigureGraphics(compatible, &err)) {
        displayNotice = err;
        fprintf(stderr, "Graphics settings: %s; previous settings retained\n", err.c_str());
    }
    volumes.display.graphics = play::PreserveGraphicsPreferences(volumes.display.graphics, gpu->EffectiveGraphics(), gpu->GetGraphicsCapabilities());
    auto warmGraphics = [&] {
        if (!gpu->GetGraphicsCapabilities().pipelineWarmup) return;
        port::GraphicsWarmupStats stats;
        std::string warmError;
        if (!gpu->WarmupGraphics(&stats, &warmError)) {
            displayNotice = "Graphics warmup: " + warmError;
            return;
        }
        if (trace)
            std::printf("Graphics warmup: %u pipelines, %u states, %u samplers created in %.2f CPU ms\n", stats.pipelinesCreated,
                        stats.stateObjectsCreated, stats.samplersCreated, stats.cpuMilliseconds);
    };
    warmGraphics();
    scene.SetViewportAspect(viewportAspect);
    // Not initialised on purpose: with the Windows-only GDI font (Impact) available, the front menus swapped the game's own menu font
    // for it and the in-game screens (pause) drew it on top of the sprite text. Every platform draws the original menu font.
    port::UiFont uiFont;
    port::KeyLabelFont keyLabelFont;
    {   // rasterize the label font now: building it at the first label drew the tutorial laptop's opening to a halt on the Pi
        std::vector<port::ModelRenderer::SpriteDraw> warm;
        keyLabelFont.Append({{0.f, 0.f, 15.f, 'A', 0, 0.f, 0.f, 0}}, warm);
    }
    play::DisplaySettings appliedDisplay = volumes.display;
    port::RenderSize lastBaseSize{renderW, renderH};
    auto desiredRenderSize = [&](float aspect) {
        int ww = width, wh = height;
        if (!headless) gpu->WindowSizePixels(&ww, &wh);
        const auto image = play::DisplayImageRect(ww, wh, aspect, volumes.display.stretch, volumes.display.integerScale);
        const int ah = headless ? (captureRenderSizeGiven ? captureRenderHeight : height) : 480 * volumes.display.renderScale;
        const int aw = headless ? (captureRenderSizeGiven ? captureRenderWidth : width) : static_cast<int>(std::lround(ah * aspect));
        return port::ChooseOutputResolution(static_cast<port::OutputResolution>(volumes.display.resolutionMode), aw, ah, image.w, image.h);
    };
    auto resizeRender = [&](port::RenderSize size) {
        return (size.width == gpu->TargetWidth() && size.height == gpu->TargetHeight()) || gpu->ResizeTarget(size.width, size.height);
    };
    auto applyDisplay = [&] {  // after a fullscreen toggle or a window change: window size / internal resolution
        play::DisplaySettings& d = volumes.display;
        displayNotice.clear();
        if (headless) {
            appliedDisplay = d;
            return;
        }
        if (d.fullscreen != appliedDisplay.fullscreen) {
            if (!plat.SetFullscreen(d.fullscreen)) {
                d.fullscreen = appliedDisplay.fullscreen;
                plat.SetFullscreen(d.fullscreen);
                displayNotice = "Fullscreen change failed; previous mode retained.";
            }
            if (!d.fullscreen) plat.SetWindowSize(width, height);
        }
        int ww, wh;
        plat.ClientSize(&ww, &wh);
        const float requestedAspect = play::DisplayViewportAspect(d.viewport, ww, wh);
        const auto requestedSize = desiredRenderSize(requestedAspect);
        if (requestedSize != lastBaseSize || requestedAspect != viewportAspect) {
            if (resizeRender(requestedSize)) {
                viewportAspect = requestedAspect;
                scene.SetViewportAspect(viewportAspect);
                lastBaseSize = requestedSize;
            } else if (displayNotice.empty()) {
                displayNotice = "Resolution unavailable; previous size retained.";
            }
        }
        appliedDisplay = d;
    };
    auto presentMapping = [&] {  // every presented frame: the image rectangle of the current window size
        int ww, wh;
        if (!gpu->WindowSizePixels(&ww, &wh)) return;
        const input::ImageRect r = play::DisplayImageRect(ww, wh, viewportAspect, volumes.display.stretch, volumes.display.integerScale);
        port::PresentParams pp;
        pp.x = r.x;
        pp.y = r.y;
        pp.w = r.w;
        pp.h = r.h;
        pp.crt = volumes.display.crt;
        gpu->SetPresent(pp);
    };
    if (!headless)
        presentMapping();
    else {
        port::PresentParams present;
        present.w = width;
        present.h = height;
        present.crt = volumes.display.crt;
        gpu->SetPresent(present);
    }

    game::ExeImage sndExe;
    game::SoundTable sndTable;
    std::unique_ptr<port::AudioOutput> sndBackend;
    std::unique_ptr<game::SoundDriver> sndDriver;
    if (audio && !headless && sndExe.Load(dir + "/Tod_e.exe") && sndTable.Load(sndExe))
        sndBackend = plat.CreateAudio(common.audio, dir, &err);
    if (sndBackend) sndDriver = std::make_unique<game::SoundDriver>(*sndBackend);
    if (audio && !headless && !sndDriver) fprintf(stderr, "audio: %s\n", err.empty() ? "cannot read the sound tables" : err.c_str());
    sndTable.SetTypingReference(assets.PreparedTypingReference());
    if (sndBackend) sndBackend->SetTypingReference(assets.PreparedTypingReference());

    // The menu scenery has its own sound channels: gameplay and Extras commands must never stop or replace them.
    std::unique_ptr<port::AudioOutput> attractionBackend;
    std::unique_ptr<game::SoundDriver> attractionDriver;
    if (sndDriver) {
        attractionBackend = plat.CreateAudio(common.audio, dir, &err);
        if (attractionBackend) attractionDriver = std::make_unique<game::SoundDriver>(*attractionBackend);
        else fprintf(stderr, "attraction audio: %s\n", err.c_str());
    }

    // The port's settings (src/port/play/settings.h; not in the original): volumes per category. They live next to the
    // port's save file (the working directory). Interactive runs only.
    auto applyVolumes = [&] {
        if (sndDriver) sndDriver->SetVolumes(play::GameAudioVolumes(volumes.master, volumes.music, volumes.sfx));
        if (attractionDriver) attractionDriver->SetVolumes(play::AttractionAudioVolumes(volumes.master, volumes.attraction));
    };
    applyVolumes();
    uint32_t menuPrevKeys = 0;
    play::ScoreDisplayCode scoreDisplay;
    int scoreNoticeUntil = -1;
    if (!headless) std::printf("renderer: %s\n", gpu->Name());
    play::AttractPreview attract;
    play::AttractionAudio attractionAudio;
    play::KeyboardSetup keyboardSetup;  // Options > Keyboard setup (the screen is the world's, World::KeyboardSetupScreen)
    bool active = true;  // focus gates local input and the system cursor, never the game clock or audio

    const float clear[4] = {0, 0, 0, 1};
    if (!startGame()) {
        fprintf(stderr, "world: %s\n", err.c_str());
        return 1;
    }
    int modeAge = 0;
    // Network play: the session is up (the Network screen asked, or --net-host / --net-join connected): replace the world by a fresh one booted
    // into the network game, so both machines start from the same state, and begin the lock-step exchange.
    auto startNetworkGame = [&]() -> bool {
        netRules = net.Rules();
        netGame = true;
        netEndedSlot = -1;
        world.~World();
        new (&world) game::World();
        if (!world.Load(dir, configPath.empty() ? 0 : loaded.eventMode, &err) || !startGame()) {
            fprintf(stderr, "network game: %s\n", err.c_str());
            netGame = false;
            net.End();
            return false;
        }
        netGame = false;
        world.SetNetwork(&net);
        net.Begin();
        for (int p = 0; p < 2; ++p) { in[p] = game::WorldInput{}; typingKeys[p].clear(); typingButtons[p] = 0; typingCancel[p] = false; typingItems[p] = 0; }
        modeAge = 0;
        printf("network game started: slot %d, difficulty %d, lives %d, continues %d, word size %d, language '%s'\n", net.Slot(), netRules.difficulty,
               netRules.lives, netRules.continues, netRules.wordSize, net.Language().c_str());
        fflush(stdout);
        return true;
    };
    if (netCli) {
        game::WorldNetSettings mine;   // the host's rules: the saved ones when the program loads them, else the defaults
        mine.difficulty = int(cfg.typingOptions.difficulty);
        mine.lives = cfg.typingOptions.startingLives;
        mine.continues = cfg.typingOptions.continues;
        mine.wordSize = cfg.typingOptions.wordSize == game::TypingWordSize::Large ? 1 : 0;
        if (netHost ? !net.Host(mine) : !net.Join(netJoin)) {
            fprintf(stderr, "network: cannot %s\n", netHost ? "open a session" : "join");
            return 1;
        }
    }
    // Fixed 60 Hz game clock (the original runs one game frame per 1/60 s); rendering follows the display.
    platform::FixedClock clock;
    platform::PresentClock presentClock;
    clock.Reset(plat.Seconds());
    const double runStart = plat.Seconds();
    long long gameFrames = 0, presented = 0;
    uint64_t temporalFrameId = 0;
    double lastRenderSeconds = 0;
    int lastRenderWorldFrame = -1;
    std::vector<game::World::SoundEvent> sounds;
    bool quit = false;   // window closed or the mode select's EXIT (World::QuitRequested)
    bool resultsPresented = false;
    double resultsPresentedAt = 0;
    // The keyboard the laptop scene draws: in Configuration Mode's editor that of the language being edited (its keys are read by position,
    // key_layout.h), elsewhere the attached keyboard's (or the language's with TOD_KEY_LAYOUT=language).
    const auto laptopLayout = [&]() -> int {
        if (world.PortConfigEditorActive()) return int(game::EditorKeyboardLayout(game::TypingLanguageCode()));
        // The layout player 1 chose in Keyboard setup (player 2 has no tutorial) wins over the detected one.
        if (game::KeyLayout chosen; game::KeyLayoutFromCode(volumes.typingLayout[0], &chosen)) return int(chosen);
        const game::KeyLayout byLanguage = game::KeyLayoutForLanguage(game::TypingLanguageCode());
        // A language written in its own script shows its layout whatever the system layout is; the Latin-script ones follow the system's.
        return KeyLayoutByLanguage() || game::KeyLayoutIsScript(byLanguage) ? int(byLanguage) : plat.KeyboardLayoutFamily();
    };
    // What the setup screen calls "auto-detected": the layout of the attached keyboards, whatever was chosen.
    const auto detectedLayout = [&]() -> int { return plat.KeyboardLayoutFamily(); };
    std::deque<platform::Event> ctlEvents;  // key events made by the test control socket (ctl.py key), read like keyboard events

    // Test control socket (TOD_CTL=path, POSIX): state / type / press / shot, see tools/ctl_server.h and tools/pi/ctl.py.
#ifndef _WIN32
    port::CtlServer ctl;
    if (const char* ctlPath = getenv("TOD_CTL"); ctlPath && !headless && !ctl.Open(ctlPath))
        fprintf(stderr, "TOD_CTL: cannot listen on %s\n", ctlPath);
#endif
    // Key lights while typing (not the tutorial): the word the Keychron's player (player 1 unless the Keyboard setup assigned the Keychron to
    // player 2) is aiming at, if longer than 5 characters, shows its next two keys on the real keyboard: the next key blinks (full level,
    // then off), the one after it stays lit. {false, ...}: no typing round runs, the keyboard shows its own colours; {true, {}}: all white.
    const auto GameplayLitKeys = [&]() -> std::pair<bool, std::vector<std::pair<int, float>>> {
        std::pair<bool, std::vector<std::pair<int, float>>> out{false, {}};
        int player = 0;
        if (!volumes.typingKeyboard[0].empty() && !volumes.typingKeyboard[1].empty()) {
            // The Keyboard setup is done: the lights follow the player whose assigned keyboard is the Keychron (by its OS name);
            // without the setup the keyboards cannot be told apart and everything is player 1's.
            const auto isKeychron = [&](int p) {
                std::string n = volumes.typingKeyboard[p];
                for (char& c : n) c = char(tolower((unsigned char)c));
                return n.find("keychron") != std::string::npos;
            };
            if (isKeychron(0) != isKeychron(1)) player = isKeychron(0) ? 0 : 1;  // neither (or both): the Keychron is not told apart, player 1
        }
        const bool round = world.PortTypingActive() && world.Hud().player[player].state == 5 && !world.Hud().paused;
        const bool drill = player == 0 && world.PortTypingDrillActive();
        if (!round && !drill) return out;
        out.first = true;
        std::string text;
        size_t progress = 0;
        if (round) {
            const game::PortTypingPrompt* pick = nullptr;
            const auto prompts = world.PortTypingPrompts(player);
            int open = 0;
            for (const auto& p : prompts) {
                if (p.waiting || p.progress >= p.text.size()) continue;
                ++open;
                if (p.selected) pick = &p;
            }
            if (!pick && open == 1)  // one word on screen: it is the aim; with several, the first typed character tells
                for (const auto& p : prompts) if (!p.waiting && p.progress < p.text.size()) pick = &p;
            if (pick) { text = pick->text; progress = pick->progress; }
        }
        if (text.empty() && drill) {
            const auto d = world.PortTypingDrillPrompt();
            text = d.first;
            progress = d.second;
        }
        if (text.size() <= 5) return out;
        // The key that types a character on the attached keyboard (the laptop's layout): found by position through the layout.
        // {key index, Shift key index or -1}: a character that needs Shift and is not a letter (letters ignore case) also lights the Shift key
        // of the other hand (51 left, 52 right).
        static std::map<std::pair<int, unsigned char>, std::pair<int, int>> cache;
        const int layout = laptopLayout();
        const auto keyFor = [&](unsigned char c) -> std::pair<int, int> {
            const auto hit = cache.find({layout, c});
            if (hit != cache.end()) return hit->second;
            std::pair<int, int> found{-1, -1};
            for (uint16_t sc = 4; sc < 100 && found.first < 0; ++sc) {
                const unsigned char plain = (unsigned char)game::TypingKeyCharacter(sc, false, game::TypingKeyboard::US);
                const unsigned char shifted = (unsigned char)game::TypingKeyCharacter(sc, true, game::TypingKeyboard::US);
                if (plain <= 0x20) continue;
                const unsigned char shiftedTyped = plain >= 'a' && plain <= 'z' ? (unsigned char)(plain - 32) : shifted;
                for (const bool shift : {false, true}) {
                    if (game::KeyTypedFor(game::KeyLayout(layout), plain, shiftedTyped, shift) != c) continue;
                    found.first = game::World::KeyIndexForChar(plain);
                    if (shift && !isalpha(c)) found.second = strchr("`12345qwertasdfgzxcvb", plain) ? 52 : 51;
                    break;
                }
            }
            return cache[{layout, c}] = found;
        };
        int shown = 0, shiftKey = -1;
        float shiftLevel = 0;
        const bool on = std::fmod(plat.Seconds(), .6) < .3;  // blink of the next key
        for (size_t i = progress; i < text.size() && shown < 2; ++i) {
            if (text[i] == ' ') continue;
            const auto [key, shiftIndex] = keyFor((unsigned char)text[i]);
            const float level = shown == 1 || on ? 1.f : 0.f;
            if (key >= 0) out.second.push_back({key, level});
            if (key >= 0 && shiftIndex >= 0) {  // Shift glows with the key it belongs to (solid if either of the two shows it solid)
                shiftKey = shiftIndex;
                shiftLevel = std::max(shiftLevel, level);
            }
            ++shown;
        }
        if (shiftKey >= 0) out.second.push_back({shiftKey, shiftLevel});
        return out;
    };
    port::LedSink leds;  // TOD_LEDS=path: the glowing tutorial keys for a real keyboard, see tools/led_sink.h
    if (const char* ledPath = getenv("TOD_LEDS"); ledPath && !headless && !leds.Open(ledPath))
        fprintf(stderr, "TOD_LEDS: cannot listen on %s\n", ledPath);
    if (!headless && !getenv("TOD_LEDS")) leds.OpenKeyboard();  // a Keychron C3 Pro 8K on this machine lights up by itself
    int ctlNextKeyFrame = 0;   // the test control socket schedules its keys no earlier than this frame (POSIX only, but reset on any network start)
#ifndef _WIN32
    std::string ctlShotPath, ctlShotResult = "none";
    std::string ctlSeqDir; int ctlSeqLeft = 0, ctlSeqIndex = 0;  // `shotseq DIR N`: the next N presented frames, one PNG each
    auto ctlJson = [](const std::string& t) {
        std::string o = "\"";
        for (unsigned char c : t) {
            if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
            else if (c < 32) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
            else o += char(c);
        }
        return o + "\"";
    };
    // Prompt text is cells, not UTF-8: a byte with bit 7 set is a plain ASCII character a Latin language took the cell of (French digits) - sent as \u00XX.
    auto ctlCells = [&](const std::string& t) {
        std::string o = "\"";
        for (unsigned char c : t) {
            if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
            else if (c < 32 || c >= 128) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
            else o += char(c);
        }
        return o + "\"";
    };
    auto ctlHandle = [&](const std::string& line) -> std::string {
        const size_t sp = line.find(' ');
        const std::string cmd = line.substr(0, sp), arg = sp == std::string::npos ? "" : line.substr(sp + 1);
        const int fr = world.Frame();
        if (cmd == "state") {
            const auto& hud = world.Hud();
            char b[512];
            snprintf(b, sizeof(b), "{\"frame\":%d,\"mode\":%d,\"sub\":%d,\"paused\":%d,\"stage\":%d,\"section\":%d,\"tick\":%d,\"pickup\":%d,\"item\":%d,\"nsPage\":%d,\"typing\":%d,\"report\":%d,\"drill\":%d,\"results\":%d,\"resShown\":%d,\"chapter\":%d,\"shot\":",
                     fr, world.GameMode(), hud.subState, hud.paused ? 1 : 0, hud.stage, hud.section, hud.railTick, hud.pickupSerial, hud.pickupItem, hud.menuPage, world.PortTypingActive() ? 1 : 0,
                     world.PortTypingReportActive() ? 1 : 0, world.PortTypingDrillActive() ? 1 : 0, hud.stageResults.active ? 1 : 0,
                     hud.stageResults.shown ? 1 : 0, hud.stageResults.chapter);
            std::string o = b + ctlJson(ctlShotResult);
            snprintf(b, sizeof(b), ",\"stall\":{\"script\":\"%X\",\"running\":%d,\"lives\":[%d,%d],\"players\":%d,\"shake\":%d,\"live\":%d,\"attackers\":%d,\"a0e8\":%d,\"settled\":%d,\"aimedOnce\":%d,\"camState\":%d,\"camStyle\":%d,\"camMode\":%d,\"ticksRemaining\":%d,\"slots\":%d}",
                     hud.dbgScript, hud.dbgRunning, hud.dbgLives[0], hud.dbgLives[1], hud.dbgPlayers, hud.dbgShake, hud.dbgLiveEnemies, hud.dbgAttackers,
                     hud.dbgCountA0E8, hud.dbgSettled, hud.dbgAimedOnce, hud.dbgCamState, hud.dbgCamStyle, hud.dbgCamMode, hud.dbgTicksRemaining, hud.dbgSlotMask);
            o += b;
            o += ",\"civ\":" + ctlJson(hud.dbgCiv);
            o += ",\"prompts\":[";
            bool first = true;
            for (const auto& p : world.PortTypingPrompts(0)) {
                snprintf(b, sizeof(b), "%s{\"text\":", first ? "" : ",");
                o += b + ctlCells(p.text);
                snprintf(b, sizeof(b), ",\"progress\":%zu,\"selected\":%d,\"boss\":%d,\"waiting\":%d,\"civilian\":%d,\"quiz\":%d,\"right\":%d,\"x\":%.0f,\"y\":%.0f}", p.progress,
                         p.selected ? 1 : 0, p.boss ? 1 : 0, p.waiting ? 1 : 0, p.civilian ? 1 : 0, p.quizAnswer ? 1 : 0, p.quizCorrect ? 1 : 0, p.x, p.y);
                o += b;
                first = false;
            }
            if (const auto drillPrompt = world.PortTypingDrillPrompt(); !drillPrompt.first.empty()) {   // the Drill scene's current word
                snprintf(b, sizeof(b), "%s{\"text\":", first ? "" : ",");
                o += b + ctlCells(drillPrompt.first);
                snprintf(b, sizeof(b), ",\"progress\":%zu,\"selected\":1,\"boss\":0,\"waiting\":0,\"x\":0,\"y\":0}", drillPrompt.second);
                o += b;
                first = false;
            }
            const auto st = world.PortTypingStats(0);
            snprintf(b, sizeof(b), "],\"stats\":{\"correct\":%llu,\"errors\":%llu,\"words\":%llu,\"points\":%llu},\"question\":",
                     (unsigned long long)st.correctCharacters, (unsigned long long)st.errors, (unsigned long long)st.completedWords,
                     (unsigned long long)st.points);
            o += b + ctlJson(world.PortTypingQuestion());
            // two players: the players' states and what player 2 sees of each word
            snprintf(b, sizeof(b), ",\"players\":[%d,%d],\"p2\":[", world.Hud().player[0].state, world.Hud().player[1].state);
            o += b;
            first = true;
            for (const auto& p : world.PortTypingPrompts(1)) {
                snprintf(b, sizeof(b), "%s{\"text\":", first ? "" : ",");
                o += b + ctlJson(p.text);
                snprintf(b, sizeof(b), ",\"progress\":%zu,\"selected\":%d}", p.progress, p.selected ? 1 : 0);
                o += b;
                first = false;
            }
            return o + "]}";
        }
        if (cmd == "type2") {  // characters typed on player 2's keyboard
            typingKeys[1] += arg;
            return "ok";
        }
        if (cmd == "enter2") {  // Enter on player 2's keyboard: joins an idle player 2, otherwise the in-play confirm
            typingButtons[1] |= world.Hud().player[1].state == 5 ? 4u : 8u;
            return "ok";
        }
        if (cmd == "type") {  // characters through the keyboard's typing queue (player 1)
            typingKeys[0] += arg;
            return "ok";
        }
        if (cmd == "key") {  // key SCANCODE [shift] [altgr]: a physical key press (USB usage) with its text event as the OS layout would give it
            unsigned code = 0;
            char mods[32] = {};
            sscanf(arg.c_str(), "%u %31s", &code, mods);
            platform::Event down;
            down.type = platform::Event::Type::KeyDown;
            down.scanCode = uint16_t(code);
            down.shift = strstr(mods, "shift") != nullptr;
            down.alt = strstr(mods, "altgr") != nullptr;
            const bool onlyUp = strstr(mods, "up") != nullptr, onlyDown = strstr(mods, "down") != nullptr;  // key CODE down / up: a held key (Shift pages)
            if (!onlyUp) ctlEvents.push_back(down);
            down.type = platform::Event::Type::KeyUp;
            if (!onlyDown) ctlEvents.push_back(down);
            return "ok";
        }
        if (cmd == "ostext") {  // ostext TEXT: a text event as an OS layout / input method delivers it (after a key press)
            platform::Event text;
            text.type = platform::Event::Type::Text;
            text.text = arg;
            ctlEvents.push_back(text);
            return "ok";
        }
        if (cmd == "press") {  // press NAME [frames]: a menu key held for a few game frames, same path as the keyboard
            char name[32] = {};
            int frames = 3;
            sscanf(arg.c_str(), "%31s %d", name, &frames);
            static const std::pair<const char*, uint32_t> keys[] = {{"up", 0x10u}, {"down", 0x20u}, {"left", 0x40u}, {"right", 0x80u},
                {"enter", 0x8u}, {"escape", play::kEscapeKey}, {"space", 0x4u}, {"backspace", 0x2u}};
            for (const auto& k : keys)
                if (std::string(name) == k.first) {
                    const int at = std::max(fr + 1, ctlNextKeyFrame);
                    keyScript.emplace_back(at, k.second);
                    keyScript.emplace_back(at + std::max(1, frames), 0u);
                    ctlNextKeyFrame = at + std::max(1, frames) + 2;
                    return "ok";
                }
            return "error unknown key";
        }
        if (cmd == "shotseq") {  // shotseq DIR N: N consecutive presented frames to DIR/NNNN.png (flicker hunts)
            char dir[512] = {};
            int n = 0;
            sscanf(arg.c_str(), "%511s %d", dir, &n);
            ctlSeqDir = dir; ctlSeqLeft = n; ctlSeqIndex = 0;
            return "ok";
        }
        if (cmd == "shot") {
            ctlShotPath = arg;
            ctlShotResult = "pending";
            gpu->RequestFrameCapture();
            return "ok";
        }
        return "error unknown command";
    };
#endif
    // Waiting for the next try: a short sleep natively, nothing in the browser (the next animation frame is the wait).
    auto Idle = [&](int ms) {
#ifndef __EMSCRIPTEN__
        plat.Delay(ms);
#else
        (void)ms;
#endif
    };
    // One pass of the main loop: -1 = go on with the next frame, otherwise the exit code of the program.
    // Native builds call it in a loop; the browser build hands it to requestAnimationFrame.
    auto iterate = [&]() -> int {
#ifdef __EMSCRIPTEN__
        WasmFrameBegin();
#endif
        int steps = 1;
        if (!headless) {
            const bool typingGameplay = play::TypingGameplayKeyboard(world.PortTypingActive(),world.PortTypingReportActive(),
                                                                      world.Hud().subState,world.Hud().stageResults.shown) && !world.PortSelectScreenActive();
            const bool typingInput = (world.PortTypingActive() || world.PortTypingReportActive()) && !world.Hud().paused && !world.Hud().stageResults.active;
            const bool drillInput = world.PortTypingDrillActive();
            {   // Configuration Mode's import / export: the game asks, the host shows the system's file dialog and answers
                static int dialogStarted = 0;
                const auto request = world.ConfigDialogPending();
                if (request.kind != 0 && request.serial != dialogStarted) {
                    dialogStarted = request.serial;
                    if (const char* autoDir = std::getenv("TOD_DIALOG_AUTO")) {   // test hook: answer the dialog with <dir>/<file name> (Open: cancelled when the file is missing)
                        const std::string file = std::string(autoDir) + "/" + std::filesystem::path(request.location).filename().string();
                        std::error_code ec;
                        world.ConfigFileDialogResult(request.kind == 1 && !std::filesystem::exists(file, ec) ? 1 : 0, file);
                    } else if (!plat.StartFileDialog(request.kind == 1 ? platform::Platform::FileDialogKind::Open : platform::Platform::FileDialogKind::Save, request.location))
                        world.ConfigFileDialogResult(2, {});
                }
                int status = 0;
                std::string chosen;
                if (plat.PollFileDialog(&status, &chosen)) world.ConfigFileDialogResult(status, chosen);
            }
            // No text input in the position-based lessons: they ignore text events, and an input method (ibus / XIM on a real X session) takes
            // dead keys such as the German ´ for itself, so the lesson never sees the key.
            plat.SetTextInput(active && (world.LanguageSettingsScreen() || world.KeyboardLayoutListActive() || ((typingInput || drillInput) && world.PortTypingNameActive()) || ((typingInput || drillInput) && game::TypingLanguageActive() && !(world.PortTutorialActive() && !world.PortTutorialFreeWords()))));
            {   // Options > "Keyboard setup": tell the world what to show, and do what the screen asked for
                game::World::KeyboardSetupView view;
                for (int p = 0; p < 2; ++p) {
                    const bool set = typingKeyboardSetThisSession[p] || !volumes.typingKeyboard[p].empty();
                    view.keyboard[p] = !set ? std::string() : typingKeyboardIds[p] ? plat.KeyboardName(typingKeyboardIds[p]) : volumes.typingKeyboard[p];
                    if (set && view.keyboard[p].empty()) view.keyboard[p] = "keyboard";
                    view.layout[p] = volumes.typingLayout[p];
                }
                view.autoLayout = detectedLayout();
#ifdef __ANDROID__
                view.formKnown = false;   // Android reports a US layout whatever keyboard is attached: the ISO / ANSI remark would be wrong
#endif
                view.note = keyboardSetup.Note();
                world.SetKeyboardSetupView(view);
                const auto commit = [&](const auto& change) {
                    auto saved = volumes;
                    change(saved);
                    if (saved != volumes && saved.Save(settingsPath)) volumes = std::move(saved);
                };
                for (game::World::KeyboardSetupRequest request; world.TakeKeyboardSetupRequest(&request);) {
                    using Kind = game::World::KeyboardSetupRequest::Kind;
                    const int p = request.player;
                    if (request.kind == Kind::Assign) keyboardSetup.Open(p, typingKeyboardSetThisSession[1 - p] || !volumes.typingKeyboard[1 - p].empty() ? typingKeyboardIds[1 - p] : 0);
                    else if (request.kind == Kind::ForgetKeyboard) {
                        commit([&](play::Settings& st) { st.typingKeyboard[p].clear(); });
                        typingKeyboardIds[p] = 0;
                        typingKeyboardSetThisSession[p] = false;
                    } else {
                        game::KeyLayout known;
                        const std::string code = game::KeyLayoutFromCode(request.code, &known) ? request.code : std::string();
                        commit([&](play::Settings& st) { st.typingLayout[p] = code; });
                    }
                }
            }
            for (platform::Event ev; !ctlEvents.empty() ? (ev = ctlEvents.front(), ctlEvents.pop_front(), true) : plat.PollEvent(&ev);) {
                using T = platform::Event::Type;
                if ((ev.type == T::KeyDown || ev.type == T::KeyUp) && (ev.scanCode == 225 || ev.scanCode == 229)) {  // SDL left / right Shift
                    const uint8_t bit = ev.scanCode == 225 ? 0x02 : 0x20;
                    if (ev.type == T::KeyDown) shiftMods |= bit; else shiftMods &= uint8_t(~bit);
                }
                if ((ev.type == T::KeyDown || ev.type == T::KeyUp) && ev.scanCode < 256) {
                    if (ev.type == T::KeyDown) heldKeys[ev.scanCode >> 3] |= uint8_t(1u << (ev.scanCode & 7));
                    else heldKeys[ev.scanCode >> 3] &= uint8_t(~(1u << (ev.scanCode & 7)));
                }
                if (ev.type == T::KeyDown && !ev.repeat && active &&
                    (ev.key == platform::Key::F11 || (ev.key == platform::Key::Enter && ev.alt))) {  // F11 / Alt+Enter: window <-> fullscreen
                    volumes.display.fullscreen = !plat.IsFullscreen();
                    applyDisplay();
                    if (plat.IsFullscreen() != volumes.display.fullscreen) volumes.display.fullscreen = plat.IsFullscreen();
                    continue;
                }
                if (world.KeyboardSetupWaiting() && (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                    // Options > "Keyboard setup", waiting for a player's keyboard: every key belongs to the screen until it ends.
                    g_keys &= ~KeyBit(ev.key);
                    if (ev.type == T::KeyDown && !ev.repeat && active) {
                        const auto result = keyboardSetup.Press(ev.keyboardId, plat.KeyboardName(ev.keyboardId),
                                                                ev.key == platform::Key::Enter,
                                                                ev.key == platform::Key::Escape || ev.key == platform::Key::Backspace);   // Android's input method swallows Esc
                        if (result == play::KeyboardSetup::Result::Done) {
                            const int p = keyboardSetup.Player();
                            typingKeyboardIds[p] = keyboardSetup.Id();
                            typingKeyboardSetThisSession[p] = true;
                            auto saved = volumes;
                            // Two identical models share one OS name: then the choice only holds for this session.
                            saved.typingKeyboard[p] = keyboardSetup.Name() != volumes.typingKeyboard[1 - p] ? keyboardSetup.Name() : std::string();
                            if (saved != volumes && saved.Save(settingsPath)) volumes = std::move(saved);
                            world.KeyboardSetupWaitEnded();
                        } else if (result == play::KeyboardSetup::Result::Cancelled) {
                            world.KeyboardSetupWaitEnded();
                        }
                    }
                    continue;
                }
                if (world.KeyboardSetupScreen() && ev.type == T::KeyDown && !ev.repeat && active && ev.scanCode == 76 && !world.KeyboardLayoutListActive())
                    world.KeyboardSetupDelete();   // Delete: forget the row's keyboard, or its layout back to automatic
                if (world.LanguageSettingsScreen() || world.KeyboardLayoutListActive()) {
                    // Options > Language settings, and the layout list of Keyboard setup: what the OS layout types (any script) filters the list. Space, Backspace and the
                    // letters that are menu keys (G, H) belong to the filter; the arrows, Enter and Esc stay pad keys.
                    if (ev.type == T::Text) {
                        std::string typed;
                        for (size_t at = 0, n; !g_textRepeat && at < ev.text.size(); at += n) {
                            char32_t cp;
                            n = game::NameDecode(ev.text, at, cp);
                            if (!n) { n = 1; continue; }
                            if (g_deadAccent) {
                                if (const char32_t composed = game::TypingComposeDeadKey(g_deadAccent, cp)) cp = composed;
                                g_deadAccent = 0;
                            }
                            if (cp == g_suppressText && cp >= 127) { g_suppressText = 0; continue; }
                            if (cp >= 127 && game::TypingIsDeadAccent(cp)) { g_deadAccent = cp; continue; }
                            if (cp >= 32) game::NameAppend(typed, cp);
                        }
                        if (!typed.empty()) world.LanguageSettingsType(typed);
                        continue;
                    }
                    if (ev.type == T::KeyDown || ev.type == T::KeyUp) {
                        const bool down = ev.type == T::KeyDown;
                        if (down) g_textRepeat = ev.repeat || (ev.scanCode >= 84 && ev.scanCode <= 99);
                        const auto k = ev.key;
                        if (k == platform::Key::Backspace || k == platform::Key::Space || k == platform::Key::G || k == platform::Key::H) {
                            g_keys &= ~KeyBit(k);
                            if (down && active && k == platform::Key::Backspace) world.LanguageSettingsType("\b");
                            else if (down && active && !ev.repeat && ev.layoutCodepoint && !game::TypingIsDeadAccent(ev.layoutCodepoint)) {   // plain X11 sends text for Latin-1 only
                                std::string typed;
                                game::NameAppend(typed, ev.layoutCodepoint);
                                world.LanguageSettingsType(typed);
                                g_suppressText = ev.layoutCodepoint;
                            }
                            continue;
                        }
                        if (k == platform::Key::Home || k == platform::Key::End || k == platform::Key::PageUp || k == platform::Key::PageDown) {
                            if (down && active) world.LanguageSettingsType(std::string(1, k == platform::Key::Home ? '\x01' : k == platform::Key::End ? '\x02' : k == platform::Key::PageUp ? '\x03' : '\x04'));
                            continue;
                        }
                        if (down && active && !ev.repeat && ev.layoutCodepoint && ev.layoutCodepoint >= 127 && !game::TypingIsDeadAccent(ev.layoutCodepoint)) {
                            std::string typed;
                            game::NameAppend(typed, ev.layoutCodepoint);
                            world.LanguageSettingsType(typed);
                            g_suppressText = ev.layoutCodepoint;
                        }
                    }
                }
                if (world.NetworkAnyKeyScreen() && ev.type == T::KeyDown && active && !ev.repeat) world.NetworkAnyKey();   // FAILED!! / CANCEL!!: any key leaves
                if (world.NetworkTextScreen()) {
                    // NETWORK CONNECTION, INPUT IP ADDRESS: digits and '.' are the address (the original's edit control accepts nothing else),
                    // Backspace erases; they never act as game keys. Enter, Esc and the arrows stay pad keys.
                    if (ev.type == T::Text) continue;
                    if (ev.type == T::KeyDown && active) {
                        if (ev.key == platform::Key::Backspace) {
                            world.NetworkType("\b");
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                        if (!ev.repeat && (isdigit(static_cast<unsigned char>(ev.ch)) || ev.ch == '.')) {
                            world.NetworkType(std::string(1, char(ev.ch)));
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                    }
                }
                if (world.PasswordScreen()) {
                    // TOD Password Entry: letters and digits are the password (Shift = capitals, as the original reads them), Backspace
                    // erases; they never act as game keys (H, P ...). Enter, Esc and the arrows stay pad keys.
                    if (ev.type == T::Text) continue;
                    if (ev.type == T::KeyDown && active) {
                        if (ev.key == platform::Key::F10) {
                            if (!ev.repeat) world.PasswordResetKey();
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                        if (ev.key == platform::Key::Backspace) {
                            world.PasswordType("\b");
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                        if (!ev.repeat && isalnum(static_cast<unsigned char>(ev.ch))) {
                            world.PasswordType(std::string(1, ev.shift ? char(toupper(ev.ch)) : char(tolower(ev.ch))));
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                    }
                }
                int physicalTypingPlayer = 0;
                if (ev.keyboardId && (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                    if (!volumes.typingKeyboard[0].empty() || !volumes.typingKeyboard[1].empty()) {
                        // A saved setup: tell the keyboards apart by their OS names; with one player saved, any other keyboard is the other player's.
                        const std::string name = plat.KeyboardName(ev.keyboardId);
                        if (!volumes.typingKeyboard[0].empty() && name == volumes.typingKeyboard[0]) typingKeyboardIds[0] = ev.keyboardId;
                        else if (!volumes.typingKeyboard[1].empty() && name == volumes.typingKeyboard[1]) typingKeyboardIds[1] = ev.keyboardId;
                        else if (volumes.typingKeyboard[1].empty() && ev.keyboardId != typingKeyboardIds[0] && !typingKeyboardIds[1]) typingKeyboardIds[1] = ev.keyboardId;
                        else if (volumes.typingKeyboard[0].empty() && ev.keyboardId != typingKeyboardIds[1] && !typingKeyboardIds[0]) typingKeyboardIds[0] = ev.keyboardId;
                    } else if (!typingKeyboardIds[0]) typingKeyboardIds[0] = ev.keyboardId;
                    else if (ev.keyboardId != typingKeyboardIds[0] && !typingKeyboardIds[1]) typingKeyboardIds[1] = ev.keyboardId;
                    if (ev.keyboardId == typingKeyboardIds[1]) physicalTypingPlayer = 1;
                }
                // SDL text events (the letters of a language that types by text) carry no keyboard id: they belong to the keyboard
                // whose key press produced them, i.e. the last key event.
                {
                    static int lastKeyPlayer = 0;
                    if (ev.type == T::KeyDown) lastKeyPlayer = physicalTypingPlayer;
                    else if (ev.type == T::Text) physicalTypingPlayer = lastKeyPlayer;
                }
                // A network game has one local typist: every keyboard of this machine is player 0's input (the exchange puts it into this machine's slot),
                // whatever Keyboard setup says; only the layout of the keyboard (the setup's player) is kept. Otherwise a second keyboard, or a
                // keyboard saved as player 2, would type into a slot whose input the exchange overwrites.
                const int layoutPlayer = physicalTypingPlayer;
                if (net.Playing()) physicalTypingPlayer = 0;
                else if (netEndedSlot >= 0) physicalTypingPlayer = netEndedSlot;   // the peer is gone: Keyboard setup would send the first keyboard to the departed host's slot
                if (static const bool kbdTrace = getenv("TOD_KBD_TRACE") != nullptr; kbdTrace && ev.type == T::KeyDown && !ev.repeat)
                    fprintf(stderr, "kbd: id %u '%s' scan %d -> player %d (saved %u / %u, names '%s' / '%s')\n", ev.keyboardId,
                            plat.KeyboardName(ev.keyboardId).c_str(), int(ev.scanCode), physicalTypingPlayer + 1, typingKeyboardIds[0],
                            typingKeyboardIds[1], volumes.typingKeyboard[0].c_str(), volumes.typingKeyboard[1].c_str());
                if (ev.keyboardId && (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                    if (ev.scanCode == 225 || ev.scanCode == 229) {
                        const uint8_t bit = ev.scanCode == 225 ? 1 : 2;
                        if (ev.type == T::KeyDown) typingShift[physicalTypingPlayer] |= bit;
                        else typingShift[physicalTypingPlayer] &= uint8_t(~bit);
                    }
                    ev.shift = typingShift[physicalTypingPlayer] != 0;
                }
                // Skippable cut scene in Typing of the Dead: Enter is the skip button (the original shows "Press the
                // Enter key to skip"). It reaches the world as the reload bit, which the cut-scene skip watcher reads.
                if (active && typingInput && world.Hud().typingCanSkip && !world.PortTypingPaused() &&   // the pause screen's Enter selects a row
                    (ev.type == T::KeyDown || ev.type == T::KeyUp) && ev.key == platform::Key::Enter) {
                    if (ev.type == T::KeyDown && !ev.repeat) {
                        // A player who is not in the game (9: never joined / out, 4: continue prompt) joins with this Enter instead of
                        // skipping: the world shows PLEASE WAIT (state 10) until the cut scene ends (PlayerStartCheck).
                        const int state = world.Hud().player[netMe(physicalTypingPlayer)].state;   // a network guest's own player is slot 1, not player 0
                        if (static const bool kbdTrace = getenv("TOD_KBD_TRACE") != nullptr; kbdTrace)
                            fprintf(stderr, "enter in skippable cut scene: player %d state %d -> %s\n", physicalTypingPlayer + 1, state,
                                    state == 9 || state == 4 ? "join" : "skip");
                        if (state == 9 || state == 4) typingButtons[physicalTypingPlayer] |= 8u;
                        else typingButtons[physicalTypingPlayer] |= 2u;  // the reload bit of that player's own button word
                    }
                    continue;
                }
                if (active && typingInput && physicalTypingPlayer == 1 && !world.PortTypingPaused() &&
                    (ev.type == T::KeyDown || ev.type == T::KeyUp) && ev.key == platform::Key::Enter) {
                    if (ev.type == T::KeyDown && !ev.repeat)
                        typingButtons[1] |= world.Hud().player[1].state == 5 ? 4u : 8u;
                    continue;
                }
                if (ev.type == T::Quit) quit = true;
                // The typing build's pause screen (world_typing_pause.cpp): F10 opens it (below: the start bit; the drill's own
                // request), Escape no longer pauses. While it is up its keys go to the world: Up / Down move, Enter selects,
                // Escape resumes (or backs out of the confirmation), F10 asks "return to main menu?".
                if (active && (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                    if (ev.type == T::KeyUp && ev.key == platform::Key::F10) g_keys &= ~play::kEscapeKey;   // the key that opened the screen
                    if (world.PortTypingPaused()) {
                        int pauseKey = 0;
                        switch (ev.key) {
                        case platform::Key::Up: pauseKey = game::World::kPauseUp; break;
                        case platform::Key::Down: pauseKey = game::World::kPauseDown; break;
                        case platform::Key::Enter: pauseKey = game::World::kPauseConfirm; break;
                        case platform::Key::Escape: pauseKey = game::World::kPauseEscape; break;
                        case platform::Key::F10: pauseKey = game::World::kPauseF10; break;
                        default: break;
                        }
                        if (!pauseKey && ev.type == T::KeyDown && !ev.repeat && ev.ch >= 32 && ev.ch < 127) pauseKey = ev.ch;   // typed: a row's label selects it
                        if (pauseKey) {
                            const bool arrows = pauseKey == game::World::kPauseUp || pauseKey == game::World::kPauseDown;
                            if (ev.type == T::KeyDown && (!ev.repeat || arrows)) {
                                if (net.Playing()) { if (netPauseKeys.size() < 16) netPauseKeys += char(pauseKey); }   // exchanged: both machines apply it in the same frame
                                else world.PortPauseKey(pauseKey);
                            }
                            continue;
                        }
                    } else if (play::TypingEscapeDropped(typingGameplay, world.PortTypingNameActive()) && ev.key == platform::Key::Escape) {
                        // not pause any more, but it still resets the word box: the control code 0x1B cancels the selection (as in the Drill)
                        if (ev.type == T::KeyDown && !ev.repeat) typingKeys[physicalTypingPlayer] += '\x1b';
                        continue;
                    }
                }
                if(active&&drillInput&&ev.key==platform::Key::F10&&
                    (ev.type==T::KeyDown||ev.type==T::KeyUp)) {
                    if(ev.type==T::KeyDown&&!ev.repeat)world.PauseTypingDrill();
                    continue;
                }
                if (active && (typingGameplay || (world.PortTypingActive() && world.Hud().paused)) && ev.key == platform::Key::F10 &&
                    (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                    if (ev.type == T::KeyDown) g_keys |= play::kEscapeKey;
                    else g_keys &= ~play::kEscapeKey;
                    continue;
                }
                if (active && (typingInput || drillInput)) {
                    const int typingPlayer = physicalTypingPlayer;
                    // The lessons read keys by position (their tiles are US positions). Lesson 5's free-words drill is the normal typing engine:
                    // its words are typed like the arcade's, with the language's letters (ö, ü ...), not by key position.
                    const bool tutorialKeys = world.PortTutorialActive() && !world.PortTutorialFreeWords();
                    if (ev.type == T::KeyDown) g_textRepeat = ev.repeat || (ev.scanCode >= 84 && ev.scanCode <= 99);  // their text is not typed again
                    auto queueTyping = [&](const std::string& text, bool cancel=false) {
                        if (cancel) { typingKeys[typingPlayer].clear(); typingCancel[typingPlayer] = true; }
                        else typingKeys[typingPlayer] += text;
                    };
                    // The layout of the keyboard of this player: the one chosen in Keyboard setup, else the detected one.
                    auto typingKeyLayout = [&](int player) -> int {
                        if (game::KeyLayout chosen; game::KeyLayoutFromCode(volumes.typingLayout[player], &chosen)) return int(chosen);
                        return plat.KeyboardLayoutFamily();
                    };
                    // What a code point typed in the active language stands for: the cell character (dead keys wait for their letter).
                    auto languageCell = [&](char32_t cp) -> std::string {
                        std::string typed;
                        if (g_deadAccent) {
                            const char32_t composed = game::TypingComposeDeadKey(g_deadAccent, cp);
                            g_deadAccent = 0;
                            if (composed) cp = composed;
                        }
                        if (cp == g_suppressText && cp >= 127) { g_suppressText = 0; return typed; }
                        if (game::TypingIsDeadAccent(cp)) { g_deadAccent = cp; return typed; }
                        if (cp < 127) {
                            if (const char viaKey = game::TypingLanguageKeyCell(char(cp))) typed += viaKey;
                            else if (cp > 32 && !game::TypingLanguageReserved(char(cp))) typed += char(cp);
                            else if (cp > 32) if (const char plain = game::TypingLanguageCell(cp)) typed += plain;   // Latin languages: a character whose cell holds a letter (French digits)
                        }
                        else if (const char cell = game::TypingLanguageCell(cp)) typed += cell;
                        else if (cp >= 0xFEF5 && cp <= 0xFEFB && cp != 0xFEF6 && cp != 0xFEF8 && cp != 0xFEFA) {
                            // the Arabic lam-alef keys type two letters: lam, then alef (plain / with madda, hamza above, hamza below)
                            const char32_t alef = cp == 0xFEFB ? 0x627 : cp == 0xFEF9 ? 0x625 : cp == 0xFEF7 ? 0x623 : 0x622;
                            const char lam = game::TypingLanguageCell(0x644), second = game::TypingLanguageCell(alef);
                            if (lam && second) { typed += lam; typed += second; }
                        }
                        return typed;
                    };
                    if (ev.type == T::KeyDown && KeyLayoutByLanguage() && game::TypingLanguageActive() && !world.PortTypingNameActive() && !tutorialKeys &&
                        !(ev.scanCode >= 84 && ev.scanCode <= 99)) {
                        // The layout follows the language: the key is read by position and typed as that language's keyboard would
                        // (the OS layout, and the text events it produces, are ignored).
                        const unsigned char plain = (unsigned char)game::TypingKeyCharacter(ev.scanCode, false, game::TypingKeyboard::US);
                        const unsigned char shifted = (unsigned char)game::TypingKeyCharacter(ev.scanCode, true, game::TypingKeyboard::US);
                        const game::KeyLayout layout = game::KeyLayoutForLanguage(game::TypingLanguageCode());
                        if (ev.alt) {  // AltGr letters of the language (Hausa hook letters)
                            if (const char32_t cp = game::KeyAltGrTypedFor(game::TypingLanguageCode(), plain, ev.shift)) {
                                if (!ev.repeat) { const std::string typed = languageCell(cp); if (!typed.empty()) queueTyping(typed); }
                                g_keys &= ~KeyBit(ev.key);
                                continue;
                            }
                        }
                        const char32_t script = game::KeyScriptCodepointFor(game::TypingLanguageCode(), ev.shift ? shifted : plain);
                        // the scancode table gives a letter key's shifted character in lower case too: Shift on a letter key is the upper-case letter
                        const unsigned char shiftedTyped = plain >= 'a' && plain <= 'z' ? (unsigned char)(plain - 32) : shifted;
                        if (const char32_t cp = script ? script : game::KeyTypedFor(layout, plain, shiftedTyped, ev.shift); cp > 32) {
                            if (!ev.repeat) { const std::string typed = languageCell(cp); if (!typed.empty()) queueTyping(typed); }
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                    }
                    if (ev.type == T::KeyDown && game::TypingLanguageActive() && !world.PortTypingNameActive() && !tutorialKeys) {
                        // A key that types a letter outside ASCII is read here; the text event that follows it (an input
                        // method delivers one, plain X11 only for Latin-1) must not type it a second time.
                        g_suppressText = 0;
                        if (ev.layoutCodepoint) {
                            if (const char cell = game::TypingLanguageCell(ev.layoutCodepoint)) {
                                if (!ev.repeat) queueTyping(std::string(1, cell));
                                g_suppressText = ev.layoutCodepoint;
                                g_keys &= ~KeyBit(ev.key);
                                continue;
                            }
                        }
                    }
                    if (ev.type == T::KeyDown) g_editorKeyByPosition = false;
                    if (ev.type == T::KeyDown && world.PortConfigEditorActive() && !ev.repeat && ev.key == platform::Key::Escape) {
                        // Escape goes back one level (the editor reads it as the control code 0x1B); the position / layout handling below
                        // must not see it, it swallowed the key in the lists
                        queueTyping(std::string(1, '\x1b'));
                        g_keys &= ~KeyBit(ev.key);
                        continue;
                    }
                    if (ev.type == T::KeyDown && world.PortConfigEditorActive() && !ev.repeat) {
                        // Configuration Mode's editor draws the keyboard of the language being edited: the key is read by position and types
                        // what its keycap shows (key_layout.h EditorKeyCodepoint); the OS text event of the same press is dropped.
                        char32_t cp = game::EditorKeyCodepoint(game::TypingLanguageCode(), ev.scanCode, ev.shift, ev.alt);
                        if (world.PortConfigEditorEntryView() && !ev.alt) {
                            // Delete / Reset: the language's letters (lang editor_delete / editor_reset) by position on the drawn keyboard, on
                            // either level and before the input method of zh / yue / wuu / ja / ko / vi sees the key; a pending accent is dropped
                            char32_t deleteKey, resetKey;
                            game::TypingLanguageEditorKeys(deleteKey, resetKey);
                            if (const char32_t hot = game::EditorHotKeyPress(game::TypingLanguageCode(), ev.scanCode, deleteKey, resetKey)) {
                                g_editorKeyByPosition = true;
                                g_deadAccent = 0;
                                std::string typed;
                                game::NameAppend(typed, hot);
                                queueTyping(typed);
                                g_keys &= ~KeyBit(ev.key);
                                continue;
                            }
                        }
                        if (cp) {
                            g_editorKeyByPosition = true;
                            std::string typed;
                            if (g_deadAccent) {  // a pending accent composes with a letter, else it is typed as it is (accent twice = the accent twice)
                                if (const char32_t composed = game::TypingComposeDeadKey(g_deadAccent, cp)) cp = composed;
                                else game::NameAppend(typed, g_deadAccent);
                                g_deadAccent = 0;
                            }
                            if (game::EditorKeyIsDead(game::TypingLanguageCode(), cp)) g_deadAccent = cp;
                            else game::NameAppend(typed, cp);
                            if (!typed.empty()) queueTyping(typed);
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                    }
                    if (ev.type == T::KeyDown && world.PortTypingNameActive()) {
                        // Record name: a key that types a character outside ASCII is read here (plain X11 delivers text events only
                        // for Latin-1); the text event that follows must not add it again. A dead key waits for its letter instead.
                        g_suppressText = 0;
                        if (ev.layoutCodepoint && !game::TypingIsDeadAccent(ev.layoutCodepoint)) {
                            if (!ev.repeat) {
                                std::string typed;
                                game::NameAppend(typed, ev.layoutCodepoint);
                                queueTyping(typed);
                            }
                            g_suppressText = ev.layoutCodepoint;
                            g_keys &= ~KeyBit(ev.key);
                            continue;
                        }
                    }
                    if (tutorialKeys && (ev.scanCode == 63 || ev.scanCode == 64)) {  // F6 / F7: the pace of lesson 2's timed prompt (World: tutorial.paceKeys)
                        if (ev.type == T::KeyDown && !ev.repeat) typingItems[typingPlayer] |= uint8_t(1u << (ev.scanCode - 58));
                        continue;
                    }
                    if (typingGameplay && ev.scanCode >= 58 && ev.scanCode <= 61) {
                        if (ev.type == T::KeyDown && !ev.repeat) typingItems[typingPlayer] |= uint8_t(1u << (ev.scanCode - 58));
                        continue;
                    }
                    if (ev.type == T::Text && world.PortConfigEditorActive() && g_editorKeyByPosition) continue;  // typed by position already
                    if (ev.type == T::Text && world.PortConfigEditorActive() && g_deadAccent && ev.text == " ") {  // dead key + Space: the accent itself
                        std::string typed;
                        game::NameAppend(typed, g_deadAccent);
                        g_deadAccent = 0;
                        queueTyping(typed);
                        continue;
                    }
                    if (ev.type == T::Text && world.PortTypingNameActive()) {
                        // A record name takes what the OS layout types (any script): the text events, UTF-8. Dead keys compose here
                        // too when the platform delivers the accent and the letter separately.
                        std::string typed;
                        for (size_t at = 0, n; !g_textRepeat && at < ev.text.size(); at += n) {
                            char32_t cp;
                            n = game::NameDecode(ev.text, at, cp);
                            if (!n) { n = 1; continue; }
                            if (g_deadAccent) {
                                if (const char32_t composed = game::TypingComposeDeadKey(g_deadAccent, cp)) cp = composed;
                                g_deadAccent = 0;
                            }
                            if (cp == g_suppressText && cp >= 127) { g_suppressText = 0; continue; }
                            if (cp >= 127 && game::TypingIsDeadAccent(cp)) { g_deadAccent = cp; continue; }
                            if (cp >= 32) game::NameAppend(typed, cp);
                        }
                        if (!typed.empty()) queueTyping(typed);
                        continue;
                    }
                    if (ev.type == T::Text) {
                        // The selected US/UK keyboard uses physical keys. SDL
                        // text commits would duplicate those keys and follow
                        // the OS layout instead of the game's selected layout.
                        // With a language active the text is what counts (dead keys, AltGr): letters of the language become
                        // their cell character, ASCII stays itself unless the language uses it as a cell.
                        if (game::TypingLanguageActive() && !world.PortTypingNameActive() && !g_textRepeat && !KeyLayoutByLanguage() && !tutorialKeys) {
                            std::string typed;
                            for (size_t at = 0; at < ev.text.size();) {
                                const unsigned char lead = static_cast<unsigned char>(ev.text[at]);
                                const int length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
                                char32_t cp = length == 1 ? lead : char32_t(lead & (0xFF >> (length + 1)));
                                for (int k = 1; k < length && at + k < ev.text.size(); ++k) cp = (cp << 6) | (ev.text[at + k] & 0x3F);
                                at += size_t(length);
                                // Without an input method SDL delivers a dead key's accent and the letter as two texts.
                                if (g_deadAccent) {
                                    const char32_t composed = game::TypingComposeDeadKey(g_deadAccent, cp);
                                    g_deadAccent = 0;
                                    if (composed) cp = composed;
                                }
                                if (cp == g_suppressText && cp >= 127) { g_suppressText = 0; continue; }
                                if (game::TypingIsDeadAccent(cp)) { g_deadAccent = cp; continue; }
                                if (cp < 127) {
                                    if (const char viaKey = game::TypingLanguageKeyCell(char(cp))) typed += viaKey;
                                    else if (cp > 32 && !game::TypingLanguageReserved(char(cp))) typed += char(cp);
                                    else if (cp > 32) if (const char plain = game::TypingLanguageCell(cp)) typed += plain;   // Latin languages: a character whose cell holds a letter (French digits)
                                }
                                else if (const char cell = game::TypingLanguageCell(cp)) typed += cell;
                            }
                            if (!typed.empty()) queueTyping(typed);
                        }
                        continue;
                    }
                    if(drillInput&&world.PortTypingDrillPlaying()&&ev.key==platform::Key::Escape&&
                        (ev.type==T::KeyDown||ev.type==T::KeyUp)) {
                        if(ev.type==T::KeyDown&&!ev.repeat)queueTyping(std::string(1,'\x1b'));
                        g_keys&=~KeyBit(ev.key);continue;
                    }
                    if ((ev.key == platform::Key::Home || ev.key == platform::Key::End || ev.key == platform::Key::PageUp || ev.key == platform::Key::PageDown) &&
                        (ev.type == T::KeyDown || ev.type == T::KeyUp) && world.PortConfigEditorActive()) {
                        // Configuration Mode's editor: control codes 1-4 (auto-repeat allowed, like the arrows)
                        if (ev.type == T::KeyDown) queueTyping(std::string(1, ev.key == platform::Key::Home ? '\x01' : ev.key == platform::Key::End ? '\x02' : ev.key == platform::Key::PageUp ? '\x03' : '\x04'));
                        continue;
                    }
                    if (ev.type == T::KeyDown && ev.key == platform::Key::Escape && world.PortTypingNameActive()) {
                        if (!ev.repeat) queueTyping(std::string(1, '\x1b'));
                        continue;
                    }
                    // (the tutorial reads Backspace as a pad bit: lesson 3's "Delete a Letter", menu Back)
                    if ((typingGameplay || drillInput) && ev.key == platform::Key::Backspace && !tutorialKeys &&
                        (ev.type == T::KeyDown || ev.type == T::KeyUp)) {
                        if (ev.type == T::KeyDown && !ev.repeat) queueTyping({},true);
                        g_keys &= ~KeyBit(ev.key);
                        continue;
                    }
                    if ((ev.type == T::KeyDown || ev.type == T::KeyUp) &&
                        (TypingCharacterFor(ev, world.PortTypingOptions().keyboard, tutorialKeys, (tutorialKeys && world.PortTutorialIsoKey()), typingKeyLayout(layoutPlayer)) ||
                         (ev.ch >= 32 && ev.ch < 127) || (ev.key == platform::Key::Backspace && !tutorialKeys) ||
                         (world.PortTypingNameActive() && ev.scanCode == 43))) {
                        if (ev.type == T::KeyDown && !ev.repeat) {
                            char typedKey = TypingCharacterFor(ev, world.PortTypingOptions().keyboard, tutorialKeys, (tutorialKeys && world.PortTutorialIsoKey()), typingKeyLayout(layoutPlayer));
                            if (getenv("TOD_KEY_TRACE")) fprintf(stderr, "key: scancode %d keycode %d shift %d -> '%c' (%d)\n", ev.scanCode, int(ev.key), int(ev.shift), typedKey >= 32 ? typedKey : '?', int(typedKey));
                            // Name entry: the letters arrive as text events (any script); only Backspace is a key.
                            if (world.PortTypingNameActive()) typedKey = ev.key == platform::Key::Backspace ? '\b' : '\0';
                            if (typedKey) queueTyping(std::string(1,typedKey));
                        }
                        g_keys &= ~KeyBit(ev.key);
                        continue;
                    }
                }
                if (active && ev.type == T::KeyDown) g_keys |= KeyBit(ev.key);
                if (ev.type == T::KeyUp) g_keys &= ~KeyBit(ev.key);
                if (ev.type == T::Focus && ev.active != active) {
                    // Keep the simulation and sound running in the background. Focus only controls local input;
                    // pausing is an explicit player action through Start / Escape.
                    active = ev.active;
                    if (!active) heldKeys = {};  // a key released while another window had the focus never reports its release
                    printf("play: %s at game frame %d (manual pause %s)\n", active ? "active" : "inactive (background play)", world.Frame(),
                           world.Hud().paused ? "on" : "off");
                    fflush(stdout);
                    if (!active) {
                        typingKeys[0].clear();
                        typingCancel[0] = true;
                        typingShift[0] = typingShift[1] = 0;
                        {
                            typingKeys[1].clear(); typingCancel[1] = true;
                            typingItems[0] = typingItems[1] = 0;
                        }
                        g_keys = menuPrevKeys = 0;
                        scoreDisplay.ResetSequence();
                    }  // key-ups are not seen while inactive
                }
            }
            if (quit) return 0;
            int windowW = width, windowH = height;
            plat.ClientSize(&windowW, &windowH);
            if (play::DisplayViewportAspect(volumes.display.viewport, windowW, windowH) != viewportAspect ||
                desiredRenderSize(viewportAspect) != lastBaseSize)
                applyDisplay();
            steps = clock.Advance(plat.Seconds());
            if (const char* wf = getenv("TOD_WARP")) {  // debug (test sessions): fast-forward; TOD_WARP=N or TOD_WARP=/path/file holding N (re-read every 30 frames)
                static int warp = 1, reread = 0;
                if (reread++ % 30 == 0) {
                    if (wf[0] == '/') { std::ifstream f(wf); int v = 1; if (f >> v) warp = std::max(1, v); }
                    else warp = std::max(1, atoi(wf));
                }
                steps *= warp;
            }
            gameFrames += steps;
            if (runFrames > 0 && gameFrames >= runFrames) {
                const double t = plat.Seconds() - runStart;
                printf("play: %lld game frames in %.3f s (%.2f per s), %lld frames presented\n", gameFrames, t, gameFrames / t, presented);
                return 0;
            }
        } else if (pace) {  // --pace: headless at the game clock
            steps = clock.Advance(plat.Seconds());
            if (steps == 0) {
                Idle(1);
                return -1;
            }
        }
        if (leds.Active()) {
            if (world.TutorialKeyboardActive() || !leds.HasClients()) leds.Update(world.TutorialKeyboardActive(), world.TutorialLitKeys());
            else {
                const auto gameplay = GameplayLitKeys();
                leds.Update(gameplay.first, gameplay.second);
            }
        }
#ifndef _WIN32
        if (ctl.Active()) {
            ctl.Poll(ctlHandle);
            if (ctlShotPath.empty() && ctlSeqLeft > 0) {
                char name[600];
                snprintf(name, sizeof(name), "%s/%04d.png", ctlSeqDir.c_str(), ctlSeqIndex++);
                ctlShotPath = name; --ctlSeqLeft; gpu->RequestFrameCapture();
            }
            if (!ctlShotPath.empty()) {
                std::vector<uint8_t> px;
                int cw = 0, ch = 0;
                if (gpu->TakeFrameCapture(&px, &cw, &ch)) {
                    ctlShotResult = platform::Platform::SavePng(ctlShotPath, px, cw, ch) ? "saved " + ctlShotPath : "failed";
                    ctlShotPath.clear();
                }
            }
        }
#endif
        sounds.clear();
        if (!net.Playing()) {
            bool netUp = false;
            if (netCli) {
                auto state = net.Poll();
                if (state == game::WorldNetwork::State::Review) state = net.Accept() ? net.Poll() : game::WorldNetwork::State::Failed;   // headless: the host's word lists are taken
                netUp = state == game::WorldNetwork::State::Ready;
                if (state == game::WorldNetwork::State::Failed) { fprintf(stderr, "network: %s\n", net.Error().c_str()); return 1; }
            } else netUp = world.NetworkStartRequested();
            if (netUp && !startNetworkGame()) { if (netCli) return 1; }
            if (netUp) { keyScript.clear(); keyScriptPos = 0; ctlNextKeyFrame = 0; }   // the new world counts frames from 0: pending test keys are stale
            if (netCli && !netUp && headless) { Idle(2); return -1; }   // a headless run does not play on its own while the other player is not there
        }
        for (int step = 0; step < steps; ++step) {
            // --- input for this game frame ---
            const int frame = world.Frame();
            bool netPresent[2] = {};  // whether this step carries input for the player
            // The pause menu opens with the world's pause (Game_UpdatePause 0x0040E500) and takes the input while it is
            // open; Resume feeds the world the start press the original resumes with.
            bool menuWasOpen = false, menuInjectStart = false;
            if (!keyScript.empty())
                while (keyScriptPos < keyScript.size() && keyScript[keyScriptPos].first <= frame + 1)
                    g_keys = keyScript[keyScriptPos++].second;
            const bool scoreCodeEligible = (active || headless) &&
                play::ScoreDisplayCode::FrontEnd(world.GameMode(), world.Hud().menuPage);
            const auto scoreInput = scoreDisplay.Update(g_keys, scoreCodeEligible);
            const uint32_t frameKeys = scoreInput.keys;
            if (scoreInput.toggled) scoreNoticeUntil = frame + 150;
            const uint32_t scriptedKeyEdges = frameKeys & ~menuPrevKeys;
            int menuPausePlayer = 0;
            if (world.PortPauseReturnRequested()) {   // "Exit to main menu" was confirmed on the typing build's pause screen
                if (sndDriver) sndDriver->StopAll();
                if (world.Hud().menuPage == 12) world.ReturnToTypingDrillMenu();
                world.RequestTitle();
                g_keys = menuPrevKeys = 0;
            }
            menuPrevKeys = g_keys;
            if (!script.empty()) scriptFrame(frame + 1);
            for (int p = 0; p < 2; ++p) {
                const int kb = 0;   // the keyboard is local player 0's input; in a network game it is exchanged and lands in this machine's slot (netMe)
                if (!script.empty()) {
                    if (!scriptJoined[p]) continue;
                } else if (!headless) {
                    // keyboard (P1 pad bits 0x10 / 0x20 / start 0x8), edges since the last game frame.
                    static uint32_t prevKeys = 0;
                    const uint32_t rawKeys = p == kb ? frameKeys : 0;
                    const bool inGame = world.GameMode() == 6 && !world.Hud().stageResults.active &&
                                        !world.PortTypingReportActive() && (world.Hud().flags5900 & 0x18) == 0 && !world.PortSelectScreenActive();
                    const bool activePlayer = world.Hud().player[netMe(p)].state == 5;
                    const bool typingGameplay = play::TypingGameplayKeyboard(world.PortTypingActive(),world.PortTypingReportActive(),
                                                                              world.Hud().subState,world.Hud().stageResults.shown) && !world.PortSelectScreenActive();
                    // Typing gameplay turns Enter into the in-play confirm (bit 4) for everybody; a player on the continue prompt (4), on
                    // GAME OVER (6) or out of the game (9) needs the start bit (8) instead - with the partner still playing the sub state
                    // stays 'gameplay' and their Enter never reached continue / join (player 2's keyboard path does the same check).
                    const int pState = world.Hud().player[netMe(p)].state;
                    const bool typingConfirm = typingGameplay && pState != 4 && pState != 6 && pState != 9;
                    const uint32_t keys = play::WorldKeyboardBits(rawKeys, inGame, activePlayer, typingConfirm);
                    const uint32_t keysPressed = play::WorldKeyboardBits(rawKeys & ~prevKeys, inGame, activePlayer, typingConfirm);
                    if (p == kb) prevKeys = g_keys;
                    if (p != kb) {
                        // A keyboard-only second typist has no device to rebuild this from: without the reset the join
                        // press (start) stayed in in[p] and every later input of that player paused the game.
                        in[p].held = in[p].pressed = 0;
                        continue;
                    }
                    in[p] = game::WorldInput{};  // keyboard player (input kind 0)
                    in[p].held = keys;
                    in[p].pressed = keysPressed;
                    if (menuWasOpen) {  // the pause menu took this frame's input (the world ignores all but start while paused)
                        in[p].held = in[p].pressed = 0;
                        if (menuInjectStart && p == menuPausePlayer) in[p].pressed = 0x8;  // device record +0x10 start
                    }
                }
                netPresent[p] = true;
            }
            if (headless && !keyScript.empty() && !menuWasOpen) {
                const int p = 0;
                const bool playing = world.GameMode() == 6;
                in[p].held |= play::WorldKeyboardBits(frameKeys, playing, world.Hud().player[p].state == 5);
                in[p].pressed |= play::WorldKeyboardBits(scriptedKeyEdges, playing, world.Hud().player[p].state == 5);
            }
            if (!headless && !active && script.empty()) {
                // Keep sending neutral local input while the world advances. Desktop clicks and
                // held controller buttons must not shoot, pause, join or operate a background menu.
                for (int p = 0; p < 2; ++p) {
                    in[p].held = in[p].pressed = 0;
                    netPresent[p] = true;
                }
            }
            if (!world.Hud().stageResults.active)
                resultsPresented = false;
            else if (!headless && (!resultsPresented || plat.Seconds() - resultsPresentedAt < 3.0)) {
                // Start the local minimum after the first completed render, including texture loading.
                // Gate newly captured input, never recorded/replayed input shared by both worlds.
                for (auto& local : in) {
                    local.pressed &= ~0xCu;
                }
            }
            if (world.TodDemoActive() && (frameKeys & 0x8)) world.TodDemoAbort();
            // Debug: TOD_AUTOTYPE_STOP_SCENE=N stops the debug auto typer for good once event scene N starts (the player types from there on).
            static bool autoTypeStopped = false;
            if (static const int stopScene = getenv("TOD_AUTOTYPE_STOP_SCENE") ? atoi(getenv("TOD_AUTOTYPE_STOP_SCENE")) : -1; stopScene >= 0 && !autoTypeStopped) {
                int scene = -1;
                if (std::sscanf(world.Hud().dbgCiv.c_str(), "sc %d", &scene) == 1 && scene >= stopScene) autoTypeStopped = true;
            }
            // Debug: TOD_AUTOTYPE_STOP_FRAME=N pauses the debug auto typer from world frame N, TOD_AUTOTYPE_RESUME_FRAME=M (optional) lets it type again from frame M
            // (tests what a scene does when the player stops typing mid-scene and carries on later).
            static const int stopFrame = getenv("TOD_AUTOTYPE_STOP_FRAME") ? atoi(getenv("TOD_AUTOTYPE_STOP_FRAME")) : -1;
            static const int resumeFrame = getenv("TOD_AUTOTYPE_RESUME_FRAME") ? atoi(getenv("TOD_AUTOTYPE_RESUME_FRAME")) : -1;
            const bool autoTypePaused = stopFrame >= 0 && world.Frame() >= stopFrame && (resumeFrame < 0 || world.Frame() < resumeFrame);
            // Debug: TOD_AUTOTYPE also fills in a name dialog (chapter ranking, report, Drill): a random name, Enter, then Up + Enter on
            // "Is this name OK?" (it opens on No). Paced so each press is seen by its own frame; TOD_AUTOTYPE_NAME=text fixes the name.
            static const bool autoTypeOn = getenv("TOD_AUTOTYPE") != nullptr;
            const int nameStage = autoTypeOn && !autoTypeStopped && !autoTypePaused ? world.PortTypingNameStage() : 0;
            static int nameTick = 0, lastNameStage = 0, namePhase = 0;
            if (nameStage != lastNameStage) { nameTick = 0; if (!lastNameStage) namePhase = 0; lastNameStage = nameStage; }
            if (nameStage && ++nameTick % 15 == 0) {
                if (nameStage == 1) {
                    if (namePhase == 0) {
                        std::string name;
                        if (const char* fixed = getenv("TOD_AUTOTYPE_NAME")) name = fixed;
                        else for (int i = 0; i < 3; ++i) name += char('A' + rand() % 26);
                        typingKeys[0].append(name);
                        namePhase = 1;
                    } else typingKeys[0].push_back('\r');
                } else if (nameStage == 2) typingButtons[0] |= 0x10u;   // No is the default: Up selects Yes
                else typingButtons[0] |= 0x8u;                          // Enter on Yes
                printf("autotype: name dialog stage %d\n", nameStage); fflush(stdout);
            }
            // Drill result book (event driven from the World): Enter turns each page that waits for a key and answers the
            // "practice the weak keys?" question with its default No; the name dialog above handles the ranking entry.
            // The Original mode's coin screen and its unlock scrolls wait for Enter the same way (coin page 1 / 2 count as pages 11 / 12 here).
            if (const int drillPage = autoTypeOn && !autoTypeStopped && !autoTypePaused ? (world.PortTypingDrillPage() ? world.PortTypingDrillPage() : world.PortTypingCoinPage() ? 10 + world.PortTypingCoinPage() : 0) : 0; drillPage) {
                static int drillTick = 0, lastDrillPage = 0;
                if (drillPage != lastDrillPage) { drillTick = 0; lastDrillPage = drillPage; }
                if (++drillTick % 15 == 0) { typingButtons[0] |= 0x8u; printf("autotype: drill page %d\n", drillPage); fflush(stdout); }
            }
            if (static const bool autoType = getenv("TOD_AUTOTYPE") != nullptr; world.TodDemoActive() || (autoType && !autoTypeStopped && !autoTypePaused && (world.PortTypingActive() || world.PortTypingDrillActive()) && !nameStage)) {  // the TOD attract demo: the host types for the player (about 15 characters per second); TOD_AUTOTYPE: debug, the same for a real run
                static int demoTick = 0;
                // A network game applies the typed characters `delay` frames late: the next one is chosen only when the previous one has shown in the
                // prompt's progress, or the same character would be typed again (a typo for the game).
                if (++demoTick % (net.Playing() ? int(net.InputDelay()) + 2 : getenv("TOD_AUTOTYPE") ? 1 : 4) == 0) {
                    const auto prompts = world.PortTypingPrompts(netMe(0));
                    const game::PortTypingPrompt* pick = nullptr;
                    const bool quiz = std::any_of(prompts.begin(), prompts.end(), [](const auto& p) { return p.quizAnswer; });
                    const auto wanted = [&](const game::PortTypingPrompt& p) { return !quiz || p.quizCorrect; };   // a quiz: only the right head's answer
                    for (const auto& prompt : prompts) if (prompt.selected && wanted(prompt) && prompt.progress < prompt.text.size()) { pick = &prompt; break; }
                    if (netMe(0) == 1)   // a network game's second typist takes the last open word, not the one player 1 goes for
                        for (size_t i = prompts.size(); !pick && i-- > 0;) { if (wanted(prompts[i]) && !prompts[i].waiting && prompts[i].progress < prompts[i].text.size()) pick = &prompts[i]; }
                    else
                    for (const auto& prompt : prompts) if (!pick && wanted(prompt) && !prompt.waiting && prompt.progress < prompt.text.size()) { pick = &prompt; break; }
                    if (pick) typingKeys[0].push_back(pick->text[pick->progress]);
                    else if (world.PortTypingDrillActive()) {   // the Drill scene's current word
                        const auto d = world.PortTypingDrillPrompt();
                        if (d.second < d.first.size()) typingKeys[0].push_back(d.first[d.second]);
                    }
                    // TOD_AUTOTYPE=2: a second typist for player 2 (joins by itself; takes the last open word, not player 1's pick)
                    if (static const bool two = getenv("TOD_AUTOTYPE") && atoi(getenv("TOD_AUTOTYPE")) >= 2; two) {
                        const int state2 = world.Hud().player[1].state;
                        if (state2 == 9 || state2 == 4) {
                            if (demoTick % 120 == 0) typingButtons[1] |= 8u;
                        } else if (state2 == 5) {
                            const auto prompts2 = world.PortTypingPrompts(1);
                            const game::PortTypingPrompt* pick2 = nullptr;
                            const bool quiz2 = std::any_of(prompts2.begin(), prompts2.end(), [](const auto& p) { return p.quizAnswer; });
                            for (const auto& prompt : prompts2) if (prompt.selected && (!quiz2 || prompt.quizCorrect) && prompt.progress < prompt.text.size()) { pick2 = &prompt; break; }
                            const long pickIndex = pick ? long(pick - prompts.data()) : -1;
                            for (long i = long(prompts2.size()) - 1; !pick2 && i >= 0; --i)
                                if ((!quiz2 || prompts2[size_t(i)].quizCorrect) && !prompts2[size_t(i)].waiting &&
                                    prompts2[size_t(i)].progress < prompts2[size_t(i)].text.size() && i != pickIndex) pick2 = &prompts2[size_t(i)];
                            if (pick2) typingKeys[1].push_back(pick2->text[pick2->progress]);
                        }
                    }
                }
            }
            // Debug auto typer: the typed credits roll of the Arcade ending (its lines are not word prompts), one letter per frame like the words.
            if (autoTypeOn && !autoTypeStopped && !autoTypePaused) {
                if (const char c = world.PortCreditsNextChar()) {
                    typingKeys[0].push_back(c);
                    static int creditsLetters = 0;
                    if (++creditsLetters == 1 || creditsLetters % 100 == 0) { printf("autotype: credits roll, %d letters\n", creditsLetters); fflush(stdout); }
                }
            }
            for (int p = 0; p < 2; ++p) {
                in[p].typingText.clear(); in[p].typingCancel = false; in[p].typingItems = 0;
                if (!menuWasOpen &&
                    (world.PortTypingActive() || world.PortTypingReportActive() || world.PortTypingDrillActive() || world.PortTypingDrillPage() || world.PortTypingCoinPage())) {
                    const size_t count = std::min<size_t>(32,typingKeys[p].size());
                    in[p].typingText = typingKeys[p].substr(0,count);
                    typingKeys[p].erase(0,count);
                    in[p].typingCancel = typingCancel[p]; in[p].typingItems = typingItems[p];
                    in[p].typingMods = shiftMods;
                    in[p].typingHeld = heldKeys;
                    if (shiftMods != sentShiftMods) { netPresent[p] = true; sentShiftMods = shiftMods; }
                    in[p].pressed |= typingButtons[p];
                    if (count || typingCancel[p] || typingItems[p] || typingButtons[p]) netPresent[p] = true;
                } else { typingKeys[p].clear(); in[p].typingHeld = {}; }
                typingCancel[p] = false; typingItems[p] = 0; typingButtons[p] = 0;
            }
            if (replaying) {   // the recording replaces the live input (lock-step test)
                netPresent[0] = netPresent[1] = false;
                if (auto it = inputReplay.find(frame); it != inputReplay.end())
                    for (const auto& r : it->second) { in[r.player] = r.in; netPresent[r.player] = true; }
            }
            if (inputLog)
                for (int p = 0; p < 2; ++p)
                    if (netPresent[p]) {
                        fprintf(inputLog, "%d %d %u %u %d %d %d %s\n", frame, p, in[p].held, in[p].pressed, in[p].typingCancel ? 1 : 0,
                                int(in[p].typingItems), int(in[p].typingMods), detharness::Hex(in[p].typingText).c_str());
                        fflush(inputLog);
                    }
            if (net.Playing()) {   // lock-step: both players' input for this frame, or wait for the peer
                in[0].pauseKeys = std::move(netPauseKeys);
                netPauseKeys.clear();
                game::WorldInput both[2];
                const auto got = net.Exchange(in[0], both);
                if (got == play::NetBridge::Frame::Wait) { Idle(1); break; }
                if (got == play::NetBridge::Frame::Ended) {
                    fprintf(stderr, "network: %s (exchanged frame %u, desync frame %u)\n", net.Error().c_str(), world.Frame(), net.DesyncFrame());
                    if (netCli) return 1;
                    // As the original: the game goes on locally, the message drawn for 800 frames.
                    // The original's three texts (FUN_00477ea0): the peer left (PLAYER2 shown to the host, PLAYER1 to the client), the time-out, anything else.
                    const bool client = net.Slot() == 1;
                    std::string why = net.Error();
                    if (why == "PLAYER DISCONNECTED.") why = client ? "PLAYER1 DISCONNECTED." : "PLAYER2 DISCONNECTED.";
                    else if (why != "TIME OUT. DISCONNECTED." && why != "OUT OF SYNC.") why = "FAILED. DISCONNECTED.";
                    netEndedSlot = client ? 1 : 0;
                    net.End();
                    world.EndNetwork();
                    world.ShowNetworkMessage(why, client);
                    break;
                }
                in[0] = both[0];
                in[1] = both[1];
                netPresent[0] = netPresent[1] = true;
            }
            for (int p = 0; p < 2; ++p)
                if (netPresent[p]) world.SetInput(p, in[p]);
            // --- one game frame ---
            // TOD_KEY_LAYOUT=language (development/tests): the tutorial keyboard follows the in-game language instead of the attached keyboard.
            world.SetKeyLayout(laptopLayout());
            world.Step();
            if (net.Playing()) {
                net.AfterStep(world);
                // The original tears the network down when the game is left or reaches the title (0x4775C0 skips scene 3): both machines see it on the same frame.
                if (world.NetworkGameLeft() || world.GameMode() == 3) { net.End(); world.EndNetwork(); }
            }
            if (netEndedSlot >= 0 && world.GameMode() == 3) netEndedSlot = -1;   // back at the title: Keyboard setup rules again
            if (stateLog) {
                detharness::WriteState(stateLog, world);
#ifdef __EMSCRIPTEN__
                fflush(stateLog);   // the page reads the file while the program is still running / exits without flushing
#endif
            }
            if (trace) {
                static int lastMode = -1, lastSub = -1;
                const auto& h = world.Hud();
                if (h.gameMode != lastMode || h.subState != lastSub)
                    printf("trace frame %d: game mode %d sub-state %d (game type %d, menu cursor %d, P1 state %d)\n", world.Frame(),
                           h.gameMode, h.subState, h.gameType, h.menuCursor, h.player[0].state);
                lastMode = h.gameMode;
                lastSub = h.subState;
                for (const auto& n : world.Notes()) printf("trace frame %d note: %s\n", world.Frame(), n.c_str());
            }
            if (static FILE* zlog = getenv("TOD_PLAY_ZLOG") ? fopen(getenv("TOD_PLAY_ZLOG"), "w") : nullptr; zlog) {
                const auto& cm = world.Camera();
                fprintf(zlog, "%d %08X %d %d R %.9g %.9g %.9g %d %d %d\n", world.Frame(), world.RandState(), world.Hud().player[0].score,
                        world.GameMode(), cm.playerPos[0], cm.playerPos[1], cm.playerPos[2], cm.playerPitch, cm.playerYaw, cm.playerRoll);
                if (getenv("TOD_PLAY_KLOG") && world.Frame() >= 14659) {
                    fprintf(zlog, "K");
                    for (const auto& ti : world.Tasks()) fprintf(zlog, " %u:%X", ti.serial, ti.fn);
                    fprintf(zlog, "\n");
                }
            }
            // debug: game mode / sub-state and both players (state, lives, continue timer) whenever they change, to plan
            // the two-player continue / game-over captures (the old twoplayer2 note (removed))
            if (static FILE* stlog = getenv("TOD_PLAY_STATELOG") ? fopen(getenv("TOD_PLAY_STATELOG"), "w") : nullptr; stlog) {
                const auto& h = world.Hud();
                char line[160];
                snprintf(line, sizeof(line), "%d %d %d %d %d %d %d %d", world.GameMode(), h.subState, h.player[0].state, h.player[0].lives,
                         h.player[1].state, h.player[1].lives, h.player[0].continueTimer >> 12, h.player[1].continueTimer >> 12);
                static std::string last;
                if (last != line) {
                    fprintf(stlog, "%d %s\n", world.Frame(), line);
                    fflush(stlog);
                    last = line;
                }
            }
            if (static FILE* elog = getenv("TOD_PLAY_ENVLOG") ? fopen(getenv("TOD_PLAY_ENVLOG"), "w") : nullptr; elog) {
                // the env blocks as the hook's V lines print them (TOD_SCENECAP_ENV; tools/env_compare.py)
                const game::Environment& e = world.Env();
                fprintf(elog, "V %d %d", world.Frame(), world.GameMode());
                for (int b = 0; b < 2; ++b) {
                    const game::EnvBlock& k = e.Block(b);
                    fprintf(elog, " | %d %d %d %d %d %.7g %.7g %d %.7g %.7g %.7g %.7g", k.lightPitch, k.lightYaw, k.fogColor[0],
                            k.fogColor[1], k.fogColor[2], k.fogNear, k.fogFar, 0, k.lightColor[0], k.lightColor[1], k.lightColor[2],
                            k.lightIntensity);
                }
                const game::WorldLights& l = world.Lights();
                fprintf(elog, " | %.7g %.7g %.7g | %zu", l.tableAmbient[0], l.tableAmbient[1], l.tableAmbient[2], l.table.size());
                for (const auto& s : l.table)
                    fprintf(elog, " %d %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g", s.type, s.diffuse[0], s.diffuse[1], s.diffuse[2],
                            s.pos[0], s.pos[1], s.pos[2], s.dir[0], s.dir[1], s.dir[2]);
                fputc('\n', elog);
            }
            StepTitleCard(world.Hud());
            if (static FILE* tlog = getenv("TOD_PLAY_TEXLOG") ? fopen(getenv("TOD_PLAY_TEXLOG"), "w") : nullptr; tlog) {
                // debug: every frame's sprites that Spr_Draw skips (texture file not loaded): "<frame> <sprite id> <file>"
                static game::SpriteTables tables;
                static bool loaded = (tables.Load(assets.Exe()), true);
                (void)loaded;
                game::HudState ls =
                    MakeHudState(world, modeAge, world.Hud().paused ? blink : world.Hud().frameCounter, credits < 0, scoreDisplay.Enabled());
                std::vector<game::SpriteDef> all = WorldSprites(world.Hud());
                const auto hud = HudSprites(ls, world.Hud());
                all.insert(all.end(), hud.begin(), hud.end());
                const auto& tf = world.Hud().texFiles;
                for (const auto& d : all)
                    if (const int f = tables.TextureFile(d.id);
                        f >= 0 && f < static_cast<int>(tf.size()) && tf[static_cast<size_t>(f)] != 4)
                        fprintf(tlog, "%d %X %X\n", world.Frame(), d.id, f);
            }
            ++modeAge;
            attract.Step(dir, world.Hud().typingHome &&
                (world.Hud().menuPage >= 0) && world.Hud().menuPage != 12,
                1,world.Hud().typingHome);
            if (attractionDriver)
                attractionAudio.Update(*attractionDriver, sndTable, attract, attract.Get() && world.Hud().menuPage != 9);
            {
                // Asset pack: the overrides of a texture file the game has just started loading (WorldHud::texFiles
                // 0 -> 3 / 4, Res_LoadTexFile) are decoded on worker threads from now on, ahead of their first draw.
                static std::vector<uint8_t> prevTexFiles;
                const game::World& renderedWorld = attract.Get() ? *attract.Get() : world;
                if (scene.PrepareWorld(renderer, renderedWorld)) prevTexFiles.clear();
                {
                    // the learned plan: what each scene asks for early and what follows it; at a scene change the early files of the
                    // likely next scenes start decoding on the workers, so that they are ready at the change after it
                    static port::PrefetchPlan plan;
                    static const bool planOn = screenshot.empty() && !getenv("TOD_NO_PREFETCH");
                    static const std::string planPath = savePath + ".prefetch";
                    static bool planLoaded = false;
                    static port::PrefetchPlan::Key planScene = -1;
                    static int planSceneFrame = 0;
                    if (planOn) {
                        if (!planLoaded) { planLoaded = true; plan.Load(planPath); }
                        const auto key = port::PrefetchPlan::MakeKey(renderedWorld.GameMode(), renderedWorld.Hud().titleChapter, renderedWorld.Hud().texFiles);
                        if (key != planScene) {
                            const auto ahead = plan.Enter(planScene, key);
                            if (static const bool log = getenv("TOD_PLAY_TIMING") != nullptr; log)
                                fprintf(stderr, "scene %llx -> %llx: plan prefetches %zu files\n", (unsigned long long)planScene, (unsigned long long)key, ahead.size());
                            if (static const bool log2 = getenv("TOD_PLAY_TIMING") != nullptr; log2) {
                                static port::AssetStore::TakeStats last;
                                const auto& t = assets.takeStats;
                                fprintf(stderr, "take stats before the change (frame %d): ready %d, waited %d (%.0f ms), stolen %d, missed %d; decode total %.0f ms; pol files %d (%.0f ms)\n",
                                        world.Frame(), t.ready - last.ready, t.waited - last.waited, t.waitMs - last.waitMs, t.stolen - last.stolen,
                                        t.missed - last.missed, t.decodeMs - last.decodeMs, t.pols - last.pols, t.polMs - last.polMs);
                                last = t;
                            }
                            for (const std::string& f : ahead) assets.PrefetchTexFile(f);
                            if (planScene >= 0 && plan.Dirty()) plan.Save(planPath);
                            planScene = key;
                            planSceneFrame = 0;
                        }
                        for (const std::string& f : assets.TakeRequestedTexFiles()) plan.Observe(key, f, planSceneFrame);
                        ++planSceneFrame;
                    }
                }
                const auto& tf = renderedWorld.Hud().texFiles;
                for (size_t f = 0; f < tf.size(); ++f)
                    if (tf[f] != 0 && (f >= prevTexFiles.size() || prevTexFiles[f] == 0)) assets.PrefetchFile(static_cast<int>(f));
                prevTexFiles = tf;
                // the mode select: the usual next stop is arcade stage 1, whose section files, agents and the stage's
                // own file decode while the player is choosing (the stage-start frame draws them at once otherwise)
                static bool stage1Prefetched = false;
                if (!stage1Prefetched && world.GameMode() == 4) {
                    stage1Prefetched = true;
                    game::StageSections s1;
                    if (s1.Load(assets.Exe(), 0, false))
                        for (const auto& [modelId, mode] : s1.objects) {
                            uint16_t file = 0;
                            if (modelId > 0 && assets.Exe().Read(game::tod::kModelToPolfile + static_cast<uint32_t>(modelId) * 2, &file, 2))
                                assets.PrefetchPolFile(assets.PolFileName(static_cast<uint32_t>(file)));
                        }
                    for (const char* f : {"st1_1.bin", "char_adv00.bin", "char_adv04.bin", "player1.bin", "player2.bin", "scr_load2.bin"})
                        assets.PrefetchTexFile(f);
                }
                // the model textures come with their pol files (op 0x50 / 0x52: pol file name table 0x004EFB78)
                for (const int file : renderedWorld.Hud().polFileLoads) {
                    const std::string pol = assets.PolFileName(static_cast<uint32_t>(file));
                    if (static const bool log = getenv("TOD_PLAY_TIMING") != nullptr; log)
                        fprintf(stderr, "pol load frame %d: file %d %s -> tex %s\n", world.Frame(), file, pol.c_str(),
                                assets.TextureFileFor(pol).c_str());
                    if (!pol.empty()) assets.PrefetchPolFile(pol);
                }
                // and the decoded ones get their GPU textures a few per frame, ahead of the first draw
                for (const port::RgbaImage* img : assets.DrainPrefetched(4)) renderer.WarmTexture(img);
            }
            if (static const bool timing = getenv("TOD_PLAY_TIMING") != nullptr; timing) {
                // debug: frames that took longer than 30 ms of wall time since the previous one (hitches), with the
                // asset pack's inline decode count so a texture decode on the main thread shows as the cause
                static auto last = std::chrono::steady_clock::now();
                static int lastInline = 0;
                static size_t lastGpu = 0;
                const auto now = std::chrono::steady_clock::now();
                const double ms = std::chrono::duration<double, std::milli>(now - last).count();
                const int inl = assets.OverridesDecodedInline();
                const size_t gpu = renderer.TextureCount();
                if (ms > 30.0 && modeAge > 1) {
                    printf("slow frame %d: %.1f ms (mode %d, inline texture decodes %d, prefetched %d, gpu textures +%d, draws %d, mips: %d precomputed, %d built here)\n",
                           world.Frame(), ms, world.GameMode(), inl - lastInline, assets.OverridesPrefetched(),
                           static_cast<int>(gpu - lastGpu), static_cast<int>(world.Draws().size()), port::g_mipsPrecomputedUsed.load(), port::g_mipsBuiltInline.load());
                    fflush(stdout);
                }
                last = now;
                lastInline = inl;
                lastGpu = gpu;
            }
            if (sndDriver) {   // Options > Sound settings (Type of the Dead): the group levels follow the world's settings
                static std::array<int, game::kTypingSoundGroups> applied = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
                const auto levels = world.PortTypingOptions().soundLevels;
                if (levels != applied) {
                    applied = levels;
                    float gains[game::kTypingSoundGroups];
                    for (int g = 0; g < game::kTypingSoundGroups; ++g) gains[g] = float(levels[size_t(g)]) / 10.f;
                    sndDriver->SetGroupGains(gains);
                }
            }
            if (world.QuitRequested()) quit = true;
            if (direct && !typingMode && world.GameMode() != 6 && world.GameMode() != 7) {  // the game-over sequence reached the title: new game
                if (!startGame()) {
                    fprintf(stderr, "world: %s\n", err.c_str());
                    return 1;
                }
                modeAge = 0;
            }
            for (const auto& s : world.Sounds()) sounds.push_back(s);
            // debug: every sound-layer call, "<frame> <kind> <id> <serial> <game mode> <game type>" (kind 0 = the
            // captures' U lines)
            if (static FILE* slog = getenv("TOD_PLAY_SOUNDLOG") ? fopen(getenv("TOD_PLAY_SOUNDLOG"), "w") : nullptr; slog)
                for (const auto& s : world.Sounds())
                    fprintf(slog, "%d %d %X %u %d %d\n", world.Frame(), s.kind, s.id, s.serial, s.gameMode, s.gameType);
        }
        if (sndDriver)  // in order, each with the game mode / type it was issued in (BGM table), stops and commands too
            for (const auto& s : sounds) game::PlaySoundEvent(*sndDriver, sndTable, s);
        // Gate transitions even when a menu action skipped the simulation tick above.
        if (attractionDriver)
            attractionAudio.Update(*attractionDriver, sndTable, attract,
                world.Hud().typingHome && world.Hud().menuPage != 9 &&
                (world.Hud().menuPage >= 0));
        // --- render ---
        const bool everyShot =
            headless && shotEvery > 0 && world.Frame() % shotEvery == shotPhase && world.Frame() >= shotFrom && world.Frame() < shotFrame;
        if (headless && world.Frame() < shotFrame && !everyShot) return -1;
        const int renderFrameCap = volumes.display.frameCap;
        if (!headless && !presentClock.Due(plat.Seconds(), renderFrameCap)) {
            Idle(1);
            return -1;
        }
        if (!world.Hud().paused) blink = world.Hud().frameCounter;
        scene.SetRenderInterpolation(false, static_cast<float>(clock.Alpha()));
        game::Mat4 vp;
        std::vector<port::ModelRenderer::SpriteDraw> sprites;
        auto buildAttractBackground = [&] {
            const game::World& preview = *attract.Get();
            std::vector<game::WorldDraw> backgroundDraws;
            if(attract.Typing()) {
                backgroundDraws=preview.Draws();
                // Keep the authored word posters and scenery, with the menu's
                // logo replacing the demo's permanent PERFECT and life HUD.
                std::erase_if(backgroundDraws,[](const auto& draw) {
                    return draw.fn==0x004AC150 || draw.fn==0x004AC470 ||
                           draw.fn==0x004AC720 || draw.fn==0x004AC5A0;
                });
            }
            vp = scene.BuildFromWorld(renderer, preview,attract.Typing()?&backgroundDraws:nullptr);
            if (noHud) return;
            // Tutorial instructions, story pictures / caption effects, and dialogue belong to
            // the preview World. The live game's chapter-card animation must not leak into it.
            auto defs = WorldSprites(preview.Hud(), false);
            std::erase_if(defs, [&](const game::SpriteDef& definition) {
                if(attract.Typing() && (definition.source==0x004871F0 || definition.source==0x004514E9 ||
                    definition.source==0x0045151E || definition.source==0x00486AC0 || definition.source==0x00486B00))return true;
                if (definition.id == 0x900) return true;  // original PRESS START prompt
                // Keep the menu's own logo and text as the only title overlay.
                return preview.GameMode() == 3 &&
                       ((definition.id >= 0xAB1 && definition.id <= 0xAB5) || definition.id == 0x8FE ||
                        definition.id == 0xA5A || definition.id == 0x231);
            });
            static const bool noTexRes = getenv("TOD_NO_TEXRES") != nullptr;
            const auto overlay = scene.MakeSpriteDraws(defs, .8f, noTexRes ? nullptr : &preview.Hud().texFiles);
            sprites.insert(sprites.end(), overlay.begin(), overlay.end());
        };
        if (world.Hud().stageResults.active) {
            renderer.SetScene(assets, {});
            vp = game::Mat4::Identity();
            std::vector<game::SpriteDef> results;
            const int visibleFrames =
                headless ? world.Hud().stageResults.frames
                         : std::min(world.Hud().stageResults.frames,
                                    resultsPresented ? static_cast<int>(std::min(3.0, plat.Seconds() - resultsPresentedAt) * 60) : 0);
            game::StageResultsSprites(assets.Exe(), world.Hud().stageResults, visibleFrames, results);
            sprites = scene.MakeSpriteDraws(results, 0.001f, nullptr);
        } else if (world.Hud().menuPage >= 0) {
            if(world.Hud().menuPage==12)
                vp=scene.BuildFromWorld(renderer,world);
            else if (attract.Get())
                buildAttractBackground();
            else {
                renderer.SetScene(assets, {});
                vp = game::Mat4::Identity();
            }
            if (!noHud) {
                const auto& menuHud=world.Hud();
                play::AppendMenuPanels(menuHud, sprites, viewportAspect, kMenuPanelOpacity);
                std::vector<game::SpriteDef> menuDefs;
                for (const auto& definition : world.Hud().sprites)
                    if (!uiFont.Available() || (definition.id >= 0xAB1 && definition.id <= 0xAB5) ||
                        (world.Hud().menuPage == 12 && (definition.id >= 0x4000||definition.id==0x8E7||definition.id==0x8E8)) ||
                        (world.Hud().menuPage == 7 && definition.id >= 0xAA8 && definition.id <= 0xAAF))
                        menuDefs.push_back(definition);
                auto menuSprites = scene.MakeSpriteDraws(menuDefs, .001f, nullptr);
                if(world.Hud().menuPage==12)for(auto& draw:menuSprites)draw.hud=false;
                sprites.insert(sprites.end(), menuSprites.begin(), menuSprites.end());
                auto appendText=[&](const auto& lines,auto& out) {
                    if(uiFont.Available()) {uiFont.Append(lines,out,port::ViewportXScale(viewportAspect));return;}
                    std::vector<game::SpriteDef> defs;
                    for(const auto& line:lines) {
                        const size_t first=defs.size();
                        game::MenuTextScaled(assets.Exe(),line.x,line.y-12*line.scale,line.text,0,line.scale,defs);
                        for(size_t i=first;i<defs.size();++i) {
                            auto& d=defs[i];d.flags|=0x700;d.depth=.005f;d.tinted=true;
                            d.tint[0]=((line.color>>16)&255)/255.f;d.tint[1]=((line.color>>8)&255)/255.f;d.tint[2]=(line.color&255)/255.f;
                            d.alpha=(line.color>>24)/255.f;
                        }
                    }
                    const auto rendered=scene.MakeSpriteDraws(defs,.001f,nullptr);
                    out.insert(out.end(),rendered.begin(),rendered.end());
                };
                appendText(menuHud.menuText,sprites);
                const auto logos=scene.MakeSpriteDraws(play::MenuGameLogos(menuHud),.001f,nullptr);
                sprites.insert(sprites.end(),logos.begin(),logos.end());
                for (const auto& hint : world.Hud().menuScrollHints)
                    play::AppendMenuScrollHint(hint, sprites, viewportAspect);
            }
        } else {
            vp = scene.BuildFromWorld(renderer, world);
            game::HudState hs = MakeHudState(world, modeAge, blink, credits < 0, scoreDisplay.Enabled());
            std::vector<game::SpriteDef> defs = noHud ? std::vector<game::SpriteDef>() : WorldSprites(world.Hud());
            const auto hud = noHud || world.PortTypingActive() || world.PortTypingReportActive() ? std::vector<game::SpriteDef>()
                                                              : HudSprites(hs, world.Hud());
            defs.insert(defs.end(), hud.begin(), hud.end());
            // Game_UpdatePause 0x0040E500 sets the near plane to 0.001 (0x004194C0) before the PAUSE label
            static const bool noTexRes = getenv("TOD_NO_TEXRES") != nullptr;  // comparisons: every sprite file loaded
            const auto spr = scene.MakeSpriteDraws(defs, world.Hud().paused ? 0.001f : 0.8f,
                noTexRes ? nullptr : &world.Hud().texFiles);
            sprites.insert(sprites.end(), spr.begin(), spr.end());
            if (!noHud && world.PortTypingActive()) {
                play::AppendMenuPanels(world.Hud(),sprites,viewportAspect,100);
                if (uiFont.Available()) uiFont.Append(world.Hud().menuText,sprites,port::ViewportXScale(viewportAspect));
            }
            if (!noHud && world.PortTypingActive())
                keyLabelFont.UseLanguageGlyphs(game::KeyCapsNameFor(game::KeyLayout(laptopLayout())));
                keyLabelFont.Append(world.Hud().keyLabels,sprites,port::ViewportXScale(viewportAspect),world.Hud().keyLabelsUnderModels?7u:0xFu);
            if (!noHud) {
                for (const auto& hint : world.Hud().menuScrollHints)
                    play::AppendMenuScrollHint(hint, sprites, viewportAspect);
            }
        }
        if (!noHud && world.Frame() < scoreNoticeUntil &&
            play::ScoreDisplayCode::FrontEnd(world.GameMode(), world.Hud().menuPage)) {
            std::vector<game::SpriteDef> status;
            game::MenuText(assets.Exe(), 0, 17.5f, scoreDisplay.Enabled() ? "SCORE DISPLAY ON" : "SCORE DISPLAY OFF", 3, status);
            for (auto& s : status) s.flags |= 0x700;
            const auto overlay = scene.MakeSpriteDraws(status, 0.0001f, nullptr);
            sprites.insert(sprites.end(), overlay.begin(), overlay.end());
        }
        if (!noHud && (!world.Hud().glyphs.empty() || !world.Hud().rects.empty() || !world.Hud().icons.empty())) {
            // Language glyphs (Hindi ...): quads from the language's alpha atlas, over the poster frames; the glyphs of record
            // names (typing_names.h) come from the name atlas.
            // Split into bands of at most 2048 rows: the Pi's VC4 GPU cannot take a texture taller than 2048 (the name atlas is
            // 8192 tall), and an oversized upload would draw every glyph as a plain white quad. Glyph rows are boxHeight tall,
            // so a band holds whole rows.
            constexpr int kMaxTextureSide = 2048;
            // levels[L]: the atlas re-packed (glyph_mip.h: every cell filtered on its own, one transparent texel around it) and, for L > 0,
            // box-filtered down 2^L times; built when first asked for. Glyphs drawn much smaller than the atlas are sampled from the nearest
            // level: a bilinear lookup of the full-size atlas at 1/4 scale skips texels, so thin strokes (the left component of the hanzi
            // 临 at 15 px) break up into separate bars. The gutter keeps neighbouring cells out of the lookups at a quad's edge.
            struct GlyphLevel { bool built = false; game::GlyphPacked packed; std::vector<port::RgbaImage> images; };
            struct GlyphSheet { GlyphLevel levels[4]; uint32_t serial = 0; bool loaded = false; };
            static GlyphSheet languageSheet, nameSheet, overlaySheet, uiSheet;
            const auto sheetLevel = [](GlyphSheet& sheet, const game::TypingGlyphAtlas& atlas, int level) -> const GlyphLevel& {
                if (sheet.loaded && sheet.serial != atlas.serial) for (auto& l : sheet.levels) l = GlyphLevel{};
                sheet.serial = atlas.serial; sheet.loaded = true;
                GlyphLevel& l = sheet.levels[level];
                if (l.built) return l;
                l.built = true;
                const size_t count = atlas.baseCount > 0 ? size_t(atlas.baseCount) : atlas.rects.size();   // not the glyphs shaped at run time
                std::vector<game::GlyphCell> cells(count);
                for (size_t i = 0; i < count; ++i) cells[i] = {atlas.rects[i].x, atlas.rects[i].y, atlas.rects[i].w, atlas.rects[i].h};
                // at most 2048 rows per texture: the Pi's VC4 GPU cannot take a taller one (the name atlas is 8192 tall), and an oversized
                // upload would draw every glyph as a plain white quad
                l.packed = game::GlyphPackLevel(atlas.alpha.data(), atlas.width, atlas.height, cells.data(), count, atlas.boxHeight, level, kMaxTextureSide);
                for (const auto& band : l.packed.bands) {
                    port::RgbaImage image;
                    image.width = band.width; image.height = band.height; image.noMips = true;
                    image.pixels.assign(size_t(band.width) * size_t(band.height) * 4, 255);
                    for (size_t i = 0, n = band.alpha.size(); i < n; ++i) image.pixels[i * 4 + 3] = band.alpha[i];
                    l.images.push_back(std::move(image));
                }
                return l;
            };
            const float hs = port::ViewportXScale(viewportAspect);
            size_t order = 0;
            size_t rectOrder = 0;
            for (const auto& r : world.Hud().rects) {   // Configuration Mode's boxes: behind the glyphs, in front of the lesson screen
                port::ModelRenderer::SpriteDraw sprite{};
                sprite.depth = .00006f - float(rectOrder++) * .00000001f;
                sprite.key = 0x8000000F; sprite.isp = 0xE4000000; sprite.tsp = 0x94918000;
                const float x0 = 320 + (r.x0 - 320) * hs, x1 = 320 + (r.x1 - 320) * hs;
                sprite.v[0] = {x0, r.y0, 0, 1, r.color, 0, 0, 0}; sprite.v[1] = {x0, r.y1, 0, 1, r.color, 0, 0, 1};
                sprite.v[2] = {x1, r.y0, 0, 1, r.color, 0, 1, 0}; sprite.v[3] = {x1, r.y1, 0, 1, r.color, 0, 1, 1};
                sprites.push_back(sprite);
            }
            static std::map<std::string, port::RgbaImage> iconImages;   // name -> picture (width 0: missing); node addresses stay valid
            for (const auto& icon : world.Hud().icons) {
                auto found = iconImages.find(icon.name);
                if (found == iconImages.end()) {
                    port::RgbaImage image;
                    port::PngImage png;
                    if (icon.name.find_first_of("/\\.") == std::string::npos &&
                        port::ReadPngFile(game::TypingLanguageDirectory() + "/flags/" + icon.name + ".png", png) && png.width > 0 && png.height > 0) {
                        image.width = png.width; image.height = png.height; image.pixels = std::move(png.rgba);
                    }
                    found = iconImages.emplace(icon.name, std::move(image)).first;
                }
                if (found->second.width == 0) continue;
                port::ModelRenderer::SpriteDraw sprite{};
                sprite.texture = &found->second; sprite.linear = true;
                sprite.depth = icon.depth > 0 ? icon.depth - float(rectOrder++) * .0001f : .00007f - float(rectOrder++) * .00000001f;
                sprite.key = 0x8000000F; sprite.isp = 0xE4000000; sprite.tsp = 0x94918000;
                const float x0 = 320 + (icon.x - 320) * hs, x1 = 320 + (icon.x + icon.w - 320) * hs;
                sprite.v[0] = {x0, icon.y, 0, 1, icon.color, 0, 0, 0}; sprite.v[1] = {x0, icon.y + icon.h, 0, 1, icon.color, 0, 0, 1};
                sprite.v[2] = {x1, icon.y, 0, 1, icon.color, 0, 1, 0}; sprite.v[3] = {x1, icon.y + icon.h, 0, 1, icon.color, 0, 1, 1};
                sprites.push_back(sprite);
            }
            for (const auto& g : world.Hud().glyphs) {
                const game::TypingGlyphAtlas* atlas = g.ui ? game::TypingUiAtlas() : g.names ? game::TypingNameAtlas() : g.overlay ? game::TypingLanguageOverlayAtlas() : game::TypingLanguageAtlas();
                if (!atlas || g.glyph < 0 || size_t(g.glyph) >= atlas->rects.size()) continue;
                GlyphSheet& sheet = g.ui ? uiSheet : g.names ? nameSheet : g.overlay ? overlaySheet : languageSheet;
                const auto& r = atlas->rects[size_t(g.glyph)];
                if (atlas->baseCount > 0 && g.glyph >= atlas->baseCount) {
                    // shaped at run time (a word the player typed): a small picture of its own, made once per glyph of this atlas load
                    static std::map<std::pair<uint32_t, int>, port::RgbaImage> shapedImages;
                    auto found = shapedImages.find({atlas->serial, g.glyph});
                    if (found == shapedImages.end()) {
                        port::RgbaImage image;
                        image.width = r.w + 2; image.height = atlas->boxHeight + 2; image.noMips = true;   // one transparent texel around the glyph
                        image.pixels.assign(size_t(image.width) * size_t(image.height) * 4, 255);
                        for (size_t i = 0; i < size_t(image.width) * size_t(image.height); ++i) image.pixels[i * 4 + 3] = 0;
                        for (int y = 0; y < atlas->boxHeight; ++y)
                            for (int x = 0; x < r.w; ++x)
                                image.pixels[(size_t(y + 1) * size_t(image.width) + size_t(x + 1)) * 4 + 3] = atlas->alpha[size_t(r.y + y) * size_t(atlas->width) + size_t(r.x + x)];
                        found = shapedImages.emplace(std::make_pair(atlas->serial, g.glyph), std::move(image)).first;
                    }
                    port::ModelRenderer::SpriteDraw sprite{};
                    sprite.texture = &found->second; sprite.linear = true;
                    sprite.depth = (g.front ? .000045f : .0002f) - float(order++) * .00000001f;
                    sprite.key = 0x8000000F; sprite.isp = 0xE4000000; sprite.tsp = 0x94918000;
                    const float x0 = 320 + (g.x - 320) * hs, x1 = 320 + (g.x + g.w - 320) * hs, y0 = g.y, y1 = g.y + g.h;
                    const float su0 = 1.f / float(found->second.width), su1 = float(r.w + 1) / float(found->second.width);
                    const float sv0 = 1.f / float(found->second.height), sv1 = float(atlas->boxHeight + 1) / float(found->second.height);
                    sprite.v[0] = {x0, y0, 0, 1, g.color, 0, su0, sv0}; sprite.v[1] = {x0, y1, 0, 1, g.color, 0, su0, sv1};
                    sprite.v[2] = {x1, y0, 0, 1, g.color, 0, su1, sv0}; sprite.v[3] = {x1, y1, 0, 1, g.color, 0, su1, sv1};
                    sprites.push_back(sprite);
                    continue;
                }
                port::ModelRenderer::SpriteDraw sprite{};
                const int level = g.h > 0.f && atlas->boxHeight > 0 ? game::GlyphMipLevel(float(atlas->boxHeight) / g.h) : 0;
                if (!g.ui && g.names) {
                    // The name atlas (13,000 glyphs, 2048x8192) is never packed and uploaded as a whole: a screen that shows a few dozen of its
                    // glyphs (the language list's own names) made the Pi's first frame take seconds. Each glyph used gets a picture of its own at
                    // its level (same filtering and gutter as the sheets), made once per atlas load.
                    struct One { port::RgbaImage image; game::GlyphSlot slot; };
                    static std::map<std::tuple<uint32_t, int, int>, One> ones;
                    auto found = ones.find({atlas->serial, g.glyph, level});
                    if (found == ones.end()) {
                        One one;
                        if (r.w > 0 && r.x + r.w <= atlas->width && r.y + atlas->boxHeight <= atlas->height) {
                            std::vector<uint8_t> cell(size_t(r.w) * size_t(atlas->boxHeight));
                            for (int y = 0; y < atlas->boxHeight; ++y)
                                std::copy_n(atlas->alpha.data() + size_t(r.y + y) * size_t(atlas->width) + size_t(r.x), r.w, cell.data() + size_t(y) * size_t(r.w));
                            const game::GlyphCell c{0, 0, r.w, atlas->boxHeight};
                            const auto packedOne = game::GlyphPackLevel(cell.data(), r.w, atlas->boxHeight, &c, 1, atlas->boxHeight, level, kMaxTextureSide);
                            if (!packedOne.bands.empty() && !packedOne.slots.empty() && packedOne.slots[0].band == 0) {
                                const auto& band = packedOne.bands[0];
                                one.image.width = band.width; one.image.height = band.height; one.image.noMips = true;
                                one.image.pixels.assign(size_t(band.width) * size_t(band.height) * 4, 255);
                                for (size_t i = 0, n = band.alpha.size(); i < n; ++i) one.image.pixels[i * 4 + 3] = band.alpha[i];
                                one.slot = packedOne.slots[0];
                            }
                        }
                        found = ones.emplace(std::make_tuple(atlas->serial, g.glyph, level), std::move(one)).first;
                    }
                    if (found->second.slot.band < 0) continue;
                    const game::GlyphSlot& slot = found->second.slot;
                    sprite.texture = &found->second.image; sprite.linear = true;
                    sprite.depth = (g.front ? .000045f : .00005f) - float(order++) * .00000001f;   // record names are also drawn in front of the name dialog's paper
                    sprite.key = 0x8000000F; sprite.isp = 0xE4000000; sprite.tsp = 0x94918000;
                    const float x0 = 320 + (g.x - 320) * hs, x1 = 320 + (g.x + g.w - 320) * hs, y0 = g.y, y1 = g.y + g.h;
                    sprite.v[0] = {x0, y0, 0, 1, g.color, 0, slot.u0, slot.v0}; sprite.v[1] = {x0, y1, 0, 1, g.color, 0, slot.u0, slot.v1};
                    sprite.v[2] = {x1, y0, 0, 1, g.color, 0, slot.u1, slot.v0}; sprite.v[3] = {x1, y1, 0, 1, g.color, 0, slot.u1, slot.v1};
                    sprites.push_back(sprite);
                    continue;
                }
                const GlyphLevel& packed = sheetLevel(sheet, *atlas, level);
                if (size_t(g.glyph) >= packed.packed.slots.size()) continue;
                const game::GlyphSlot& slot = packed.packed.slots[size_t(g.glyph)];
                if (slot.band < 0) continue;
                sprite.texture = &packed.images[size_t(slot.band)]; sprite.linear = true;
                sprite.depth = (g.ui ? .00004f : g.front ? .000045f : g.names ? .00005f : .0002f) - float(order++) * .00000001f;   // record names are also drawn in front of the name dialog's paper
                sprite.key = 0x8000000F; sprite.isp = 0xE4000000; sprite.tsp = 0x94918000;
                const float x0 = 320 + (g.x - 320) * hs, x1 = 320 + (g.x + g.w - 320) * hs, y0 = g.y, y1 = g.y + g.h;
                const float u0 = slot.u0, u1 = slot.u1, v0 = slot.v0, v1 = slot.v1;
                sprite.v[0] = {x0, y0, 0, 1, g.color, 0, u0, v0}; sprite.v[1] = {x0, y1, 0, 1, g.color, 0, u0, v1};
                sprite.v[2] = {x1, y0, 0, 1, g.color, 0, u1, v0}; sprite.v[3] = {x1, y1, 0, 1, g.color, 0, u1, v1};
                sprites.push_back(sprite);
            }
        }
        if (!headless) presentMapping();  // the window may have been resized / toggled; the settings may have changed
        const bool outputResolutionMenu =
            (world.PortTypingActive() ||
             world.Hud().menuPage >= 0 || !world.Hud().menuText.empty() || world.GameMode() == 12);
        // Menu readability is independent of scene resolution and the saved
        // gameplay Sharp HUD preference. Hide UI still previews the game alone.
        gpu->SetMenuOverlay(outputResolutionMenu);
        const bool beganFrame = gpu->BeginFrame(clear);
        if (!beganFrame) {
            if (!headless) Idle(1);
            return -1;
        }
        port::TemporalFrameInfo temporal;
        const double renderSeconds = plat.Seconds();
        temporal.frameTimeMs = lastRenderWorldFrame < 0 ? 1000.f / 60.f
                               : headless               ? std::max(1, world.Frame() - lastRenderWorldFrame) * (1000.f / 60.f)
                                                        : static_cast<float>(std::max(.001, (renderSeconds - lastRenderSeconds) * 1000));
        temporal.reset = temporal.frameTimeMs > 250;
        lastRenderSeconds = renderSeconds;
        lastRenderWorldFrame = world.Frame();
        if (volumes.display.graphics.temporalAA) {
            temporal.enabled = true;
            temporal.frameId = ++temporalFrameId;
            const uint64_t phase = (temporal.frameId - 1) % 8 + 1;
            temporal.jitterPixels[0] = HaltonJitter(phase, 2);
            temporal.jitterPixels[1] = HaltonJitter(phase, 3);
        }
        renderer.SetTemporalFrame(temporal);
        renderer.DrawGame(gpu->TargetWidth(), gpu->TargetHeight(), vp.m, &scene.lighting, &scene.fog, scene.view.m, &sprites,
                              &scene.itemLights, scene.projection.m);
        if (!gpu->HudCompositionError().empty() && gpu->HudCompositionError() != displayNotice) {
            displayNotice = gpu->HudCompositionError();
            std::fprintf(stderr, "HUD composition: %s\n", displayNotice.c_str());
        }
        auto finishFrame = [&] {
            gpu->EndFrame();
#ifdef __EMSCRIPTEN__
            WasmFramePresented();   // the browser shows the frame when iterate returns
#endif
            return true;
        };
        if (world.Hud().stageResults.active && !resultsPresented) {
            resultsPresented = true;
            resultsPresentedAt = plat.Seconds();
        }
        if (headless) {
            std::vector<uint8_t> pixels;
            char name[512];
            snprintf(name, sizeof(name), screenshot.c_str(), world.Frame());  // "%d" in the name: the frame
            int captureW = gpu->TargetWidth(), captureH = gpu->TargetHeight();
            if (volumes.display.graphics.outputResolutionHud || outputResolutionMenu || captureRenderSizeGiven) {
                captureW = width;
                captureH = height;
            }
            bool read = gpu->ReadPresentation(captureW, captureH, &pixels);
            if (!read && volumes.display.graphics == port::GraphicsOptions{} && volumes.display.crt == 0) read = gpu->ReadPixels(&pixels);
            if (!read || !platform::Platform::SavePng(name, pixels, captureW, captureH)) {
                fprintf(stderr, "failed to write %s\n", name);
                return 1;
            }
            if (captureRenderSizeGiven) {
                std::printf("render capture: scene %dx%d; output %dx%d; menu overlay %s; sharp HUD %s\n",
                            gpu->TargetWidth(), gpu->TargetHeight(), captureW, captureH, outputResolutionMenu ? "on" : "off",
                            volumes.display.graphics.outputResolutionHud ? "on" : "off");
            }
            if (!keyScript.empty()) {
                printf("checkpoint frame %d mode %d paused %d type %d rank %d difficulty %d\n", world.Frame(), world.GameMode(),
                       world.Hud().paused ? 1 : 0, world.Hud().gameType, world.Hud().rank, world.GetPortGameOptions().difficulty);
                fflush(stdout);
            }
            if (everyShot) {
                if (!finishFrame()) return 1;
                return -1;
            }
            const auto& h = world.Hud();
            const size_t stageModels =
                static_cast<size_t>(std::count_if(world.Draws().begin(), world.Draws().end(),
                                                  [](const game::WorldDraw& draw) { return draw.fn == 0x00401260; }));  // Stage_DrawSection
            printf(
                "%s: frame %d mode %d P1 state %d lives %d score %d; effects %zu draws %zu sprites %zu paused %d "
                "title %u stage-models %zu\n",
                screenshot.c_str(), world.Frame(), h.gameMode, h.player[0].state, h.player[0].lives, h.player[0].score,
                h.effects.size(), world.Draws().size(), sprites.size(), h.paused ? 1 : 0, h.titleSerial, stageModels);
            if (getenv("TOD_PLAY_DEBUG"))
                for (const auto& d : world.Draws())
                    if (d.drawMode != 8 || d.alpha >= 0 || d.viewSpace || getenv("TOD_PLAY_DEBUG_ALL"))
                        printf("  draw model %d task %u fn %08X mode %X alpha %.3f view %d\n", d.model, d.task, d.fn, d.drawMode, d.alpha,
                               d.viewSpace ? 1 : 0);
            if (getenv("TOD_PLAY_DEBUG"))
                for (const auto& s : sprites)
                    for (int k = 0; k < 4; ++k)
                        printf("  sprite tex %08X key %08X v%d %.1f %.1f z %.4f rhw %.4f col %08X uv %.2f %.2f\n", s.textureId, s.key, k,
                               s.v[k].x, s.v[k].y, s.v[k].z, s.v[k].rhw, s.v[k].diffuse, s.v[k].u, s.v[k].v);
            if (!finishFrame()) return 1;
            return 0;
        }
        if (!finishFrame()) return 1;  // only presentation can wait; gameplay uses the fixed 60 Hz clock
        ++presented;
        return -1;   // the next frame
    };
#ifdef __EMSCRIPTEN__
    // The browser calls iterate once per animation frame (no Asyncify). main's frame stays alive because this file is built
    // with -fno-exceptions (src/port/CMakeLists.txt): the unwind that leaves main would otherwise run the destructors.
    emscripten_set_main_loop_arg([](void* arg) {
        if ((*static_cast<decltype(iterate)*>(arg))() >= 0) emscripten_cancel_main_loop();
    }, &iterate, 0, 1);
#endif
    for (;;) {
        const int rc = iterate();
        if (rc >= 0) return rc;
    }
    return 0;
}

#if defined(_WIN32) && defined(PLAY_GUI)
// todi18n.exe: the GUI subsystem's entry point, forwarding to main (the CRT's __argc / __argv are the parsed command
// line). Linking the GUI exe with /ENTRY:mainCRTStartup instead made Windows Defender's heuristics flag it.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return main(__argc, __argv); }
#endif
