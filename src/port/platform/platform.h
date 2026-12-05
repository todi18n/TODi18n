#pragma once

// Platform layer of the native port, on SDL3 (notes/agents/platform.md): window, event loop, clock, keyboard,
// gun input sources (Windows raw input / SDL mouse / touch), GPU device creation (D3D11 / SDL_GPU), sound output
// (SDL3 / XAudio2) and PNG output. The tools (play, scene_viewer, model_viewer) only talk to this header, the
// renderer (render/model_renderer.h) and the game library; no SDL / Win32 types leak into them.
//
// Headless use (screenshots): Options::window = false creates no window and does not initialise SDL video; the GPU
// device then renders off-screen and ReadPixels + SavePng write the image.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/audio_output.h"
#include "input/aim_map.h"
#include "input/player_state.h"
#include "input/gamepad_guns.h"
#include "input/lightguns.h"
#include "render/gpu_device.h"

namespace platform {

enum class Renderer { D3D11, SdlGpu, D3D12, Gles2 };
enum class Input { Auto, RawInput, Mouse, Touch };  // Auto: raw input on Windows, else mouse (desktop) / touch (mobile)
enum class Audio { Sdl, XAudio2 };

Renderer DefaultRenderer();  // D3D11 on Windows, SDL_GPU elsewhere
bool ParseRenderer(const std::string& s, Renderer* out);  // "d3d11" | "sdlgpu" | "gles2"
bool ParseInput(const std::string& s, Input* out);        // "auto" | "raw" | "mouse" | "touch"
bool ParseAudio(const std::string& s, Audio* out);        // "sdl" | "xaudio2"
const char* Name(Renderer r);

// Common tool options: --renderer R, --input I, --audio-backend A. Returns true (and advances i) if argv[i] was one.
struct CommonOptions {
    Renderer renderer = DefaultRenderer();
    Input input = Input::Auto;
    Audio audio = Audio::Sdl;
};
bool ParseCommonArg(int argc, char** argv, int& i, CommonOptions* o);
const char* CommonUsage();

enum class Key : uint8_t { Unknown, Escape, Enter, Space, Left, Right, Up, Down, PageUp, PageDown, Home, End, A, P, Backspace, F8, G, H, F10, F2 };

struct Event {
    // Focus: the application was activated / deactivated (active). Windows: WM_ACTIVATEAPP, the message Hod2.exe's
    // window callback 0x0049E780 reacts to; elsewhere SDL's window focus events. Only sent on a change.
    enum class Type : uint8_t { Quit, KeyDown, KeyUp, MouseDown, MouseUp, MouseMove, MouseWheel, Focus, Text };
    Type type = Type::Quit;
    bool active = true;    // Focus
    Key key = Key::Unknown;
    char ch = 0;           // KeyDown / KeyUp: the key's printable ASCII (letters lower case, digits), 0 for others
    uint16_t scanCode = 0; // Physical USB keyboard usage, for the typing mode's US/UK layout.
    char layoutChar = 0;   // KeyDown / KeyUp: the character the OS layout gives this key with Shift applied (letters lower case),
                           // 0 if it is not printable ASCII; typing mode's KEYBOARD TYPE: SYSTEM
    char32_t layoutCodepoint = 0; // KeyDown / KeyUp: the same key as a Unicode code point when it is not ASCII (a-umlaut), else 0
    uint32_t keyboardId = 0; // Physical keyboard identity; zero is a merged/virtual device.
    std::string text;      // Text: committed UTF-8 text, ordered as supplied by SDL
    bool shift = false, repeat = false, alt = false;
    int button = 0;        // 1 left, 2 middle, 3 right
    float x = 0, y = 0;    // pointer, window pixels
    float wheel = 0;       // + away from the user
};

struct Options {
    std::string title = "hotd2-re";
    int width = 960, height = 720;  // client size
    bool window = true;             // false: headless (no window, no SDL video)
    bool hidden = false;            // defer visibility until ShowWindow (startup configuration or integration tests)
    bool resizable = true;
    Input input = Input::Auto;      // gun source for the window (play.exe); Input::Auto picks per platform
    bool guns = false;              // create a gun source
    bool gles = false;              // the window carries an OpenGL ES 2.0 context for Renderer::Gles2 (SDL_WINDOW_OPENGL)
};

class Platform {
public:
    Platform();
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    bool Init(const Options& o, std::string* error);

    // Reveal a configured window and finish pending fullscreen/size changes before creating its GPU swap chain.
    // SDL removes window decorations before showing a window with pending fullscreen, avoiding a startup flash.
    bool ShowWindow(std::string* error);

    // Pumps the platform's events: feeds the gun source and returns the tool-level events one by one (false when empty).
    // A window close request returns Type::Quit.
    bool PollEvent(Event* e);
    void SetTextInput(bool enabled);
    // The system's file dialogs (SDL's open / save dialogs; asynchronous, the answer arrives on another thread). StartFileDialog returns false
    // when no dialog can be shown. PollFileDialog is true once when the dialog is finished: status 0 = a file was chosen (`path`), 1 = cancelled,
    // 2 = the platform has no dialog (no portal / desktop) or it failed.
    enum class FileDialogKind { Open, Save };
    bool StartFileDialog(FileDialogKind kind, const std::string& defaultLocation);
    bool PollFileDialog(int* status, std::string* path);
    // Attached physical keyboards (SDL_GetKeyboards) and the OS name of one, for the typing mode's two-player setup.
    int KeyboardCount() const;
    std::string KeyboardName(uint32_t keyboardId) const;
    // The physical layout family of the OS keyboard layout: 1 German (QWERTZ with ü ö ä on the right of P and L), 2 French (AZERTY: A on the Q key, Z on the W key), 3 Italian (è on the right of P, ò on the right of L), 4 Spanish (ñ right of L, ç right of ñ), 5 Latin American (ñ, no ç), 21 Arabic 101 (ض on Q, ك on the ; key), 40 Romanian Standard (ă right of P, ș right of L), 41 Turkish Q (dotless i on the I key, s-cedilla right of L), 31 Persian (ISIRI 9147: ض on the Q key, ص on W), 20 Bengali InScript (ক on the K key), 0 anything else (US art).
    // HOTD2_KEY_LAYOUT=us|de|fr|it|es|latam|ge|ro|tr|fa|bn|ar overrides it; "language" ties the layout to the in-game language instead (play.cpp).
    int KeyboardLayoutFamily() const;

    double Seconds() const;  // monotonic
    void Delay(int ms);

    input::GunSource* Guns();       // null without a window / guns
    void ClientSize(int* w, int* h) const;
    Input CurrentInput() const;
    bool SetInput(Input mode, std::string* error);
    input::Lightguns& Lightguns();
    input::GamepadGuns& Controllers();
    // Native feedback follows the same local slots as Controllers(). Nonzero
    // requests fail for absent/unsupported pads or while the app is inactive.
    // Zero strengths stop the selected pad; focus loss and teardown stop all.
    bool RumbleGamepad(int localSlot, uint16_t low, uint16_t high, uint32_t milliseconds);
    void StopGamepadRumble();

    // Main thread: the system pointer is separate from the game's HUD sights. Headless/uninitialized instances
    // cannot change SDL's process-wide cursor; their visibility query returns the default visible state.
    bool SetCursorVisible(bool visible);
    bool CursorVisible() const;
    // Confine the desktop pointer to the client area during gameplay. SDL releases
    // the native grab while unfocused; menus and shutdown explicitly clear it.
    // Raw lightgun coordinates remain unclipped, including off-screen reloads.
    bool SetCursorConfined(bool confined);

    // Display settings of play.exe (notes/agents/display.md). Fullscreen = SDL's borderless desktop fullscreen;
    // SetWindowSize sets the windowed client size; UsableDisplaySize = the usable bounds of the window's display (the
    // "fit" window scale). SetGameImage: the rectangle of the client area (pixels) the frame is presented in (the GPU
    // device's PresentParams); Guns()' aim is normalized over it from then on (the bars are off screen), as the touch
    // source's bar taps are.
    bool SetFullscreen(bool on, bool exclusive = false);
    bool IsFullscreen() const;
    struct DisplayInfo { std::string name; int width = 0, height = 0; float refresh = 0; };
    std::vector<DisplayInfo> Displays() const;
    bool MoveToDisplay(int index);
    bool SetWindowSize(int w, int h);
    bool UsableDisplaySize(int* w, int* h) const;
    void SetGameImage(const input::ImageRect& image);

    // Open the public downloads page after the player chooses manual installation.
    bool OpenReleasePage();

    // GPU device for the window (fixed back buffer of width x height scaled to the window, or followWindowSize), or an
    // off-screen device when headless.
    std::unique_ptr<port::GpuDevice> CreateGpu(Renderer r, int width, int height, bool followWindowSize, int syncInterval,
                                               std::string* error);
    std::unique_ptr<port::AudioOutput> CreateAudio(Audio a, const std::string& gameDir, std::string* error);

    // RGBA8 rows, top row first.
    static bool SavePng(const std::string& path, const std::vector<uint8_t>& rgba, int width, int height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace platform
