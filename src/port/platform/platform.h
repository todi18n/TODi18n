#pragma once

// Platform layer of the native port, on SDL3 (the old platform note (removed)): window, event loop, clock, keyboard,
// GPU device creation (D3D11 / SDL_GPU), sound output
// (SDL3 / XAudio2) and PNG output. The play tool only talks to this header, the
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
#include "render/gpu_device.h"

namespace platform {

enum class Renderer { D3D11, SdlGpu, Gles2 };
enum class Audio { Sdl, XAudio2 };

Renderer DefaultRenderer();  // D3D11 on Windows, SDL_GPU elsewhere
bool ParseRenderer(const std::string& s, Renderer* out);  // "d3d11" | "sdlgpu" | "gles2"
bool ParseAudio(const std::string& s, Audio* out);        // "sdl" | "xaudio2"
const char* Name(Renderer r);

// Common tool options: --renderer R, --audio-backend A. Returns true (and advances i) if argv[i] was one.
struct CommonOptions {
    Renderer renderer = DefaultRenderer();
    Audio audio = Audio::Sdl;
};
bool ParseCommonArg(int argc, char** argv, int& i, CommonOptions* o);
const char* CommonUsage();

enum class Key : uint8_t { Unknown, Escape, Enter, Space, Left, Right, Up, Down, PageUp, PageDown, Home, End, A, P, Backspace, F8, G, H, F10, F2, F11 };

struct Event {
    // Focus: the application was activated / deactivated (active). Windows: WM_ACTIVATEAPP, the message the original's
    // window callback 0x0049E780 reacts to; elsewhere SDL's window focus events. Only sent on a change.
    enum class Type : uint8_t { Quit, KeyDown, KeyUp, Focus, Text };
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
    bool altGr = false;  // KeyDown / KeyUp: AltGr (ISO level 3, right Alt) is held
};

struct Options {
    std::string title = "todi18n";
    int width = 960, height = 720;  // client size
    bool window = true;             // false: headless (no window, no SDL video)
    bool hidden = false;            // defer visibility until ShowWindow (startup configuration or integration tests)
    bool resizable = true;
    bool interactive = false;       // a played window (distinct keyboard ids for two-keyboard typing)
    bool gles = false;              // the window carries an OpenGL ES 2.0 context for Renderer::Gles2 (SDL_WINDOW_OPENGL)
    // Pick the renderer by what this machine supports (SelectedRenderer() after Init): D3D11 on Windows; elsewhere SDL_GPU when a
    // Vulkan device and a window swap chain can be created, else OpenGL ES 2.0 (Raspberry Pi). `gles` is then decided here.
    bool autoRenderer = false;
};

class Platform {
public:
    Platform();
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    bool Init(const Options& o, std::string* error);
    Renderer SelectedRenderer() const;  // after Init: the automatic choice (Options::autoRenderer), else DefaultRenderer() / Gles2 by Options::gles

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
    // TOD_KEY_LAYOUT=us|de|fr|it|es|latam|ge|ro|tr|fa|bn|ar overrides it; "language" ties the layout to the in-game language instead (play.cpp).
    int KeyboardLayoutFamily() const;

    double Seconds() const;  // monotonic
    void Delay(int ms);

    void ClientSize(int* w, int* h) const;
    // Fullscreen = SDL's borderless desktop fullscreen; SetWindowSize sets the windowed client size.
    bool SetFullscreen(bool on, bool exclusive = false);
    bool IsFullscreen() const;
    bool SetWindowSize(int w, int h);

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
