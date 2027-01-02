#include <cstdlib>
#include <mutex>
#include "platform.h"

#include <SDL3/SDL.h>
#ifdef __ANDROID__
#include <jni.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <string>
#include <cstdio>
#include <cstring>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// The page's guess of the keyboard layout (src/wasm/index.html detectLayout): SDL's key table is US in a browser, whatever the layout. An xkb-style name ("de", "fr", "us"...).
EM_JS(int, TodBrowserLayoutName, (char* out, int size), { const s = String(Module.todLayout || ''); let n = 0; for (; n < s.length && n < size - 1; n++) HEAPU8[out + n] = s.charCodeAt(n) & 127; HEAPU8[out + n] = 0; return n; });
#endif

#include "audio/sdl_audio_backend.h"
#ifdef TOD_HAVE_X11_KEYBOARDS
#include "platform/x11_keyboards.h"
#endif

#ifdef _WIN32
#include <windows.h>

#include "audio/xaudio_backend.h"
#include "render/d3d11_device.h"
#endif
#ifdef TOD_HAVE_SDL_GPU
#include "render/sdl_gpu_device.h"
#endif
#ifdef TOD_HAVE_GLES2
#include "render/gles2_device.h"
#endif

namespace platform {

Renderer DefaultRenderer() {
#ifdef _WIN32
    return Renderer::D3D11;
#else
    return Renderer::SdlGpu;
#endif
}

bool ParseRenderer(const std::string& s, Renderer* out) {
    if (s == "d3d11") *out = Renderer::D3D11;
    else if (s == "gles2" || s == "gles") *out = Renderer::Gles2;
    else if (s == "sdlgpu" || s == "sdl_gpu" || s == "gpu") *out = Renderer::SdlGpu;
    else return false;
    return true;
}

bool ParseAudio(const std::string& s, Audio* out) {
    if (s == "sdl") *out = Audio::Sdl;
    else if (s == "xaudio2" || s == "xaudio") *out = Audio::XAudio2;
    else return false;
    return true;
}

const char* Name(Renderer r) {
    return r == Renderer::D3D11 ? "d3d11" : r == Renderer::Gles2 ? "gles2" : "sdlgpu";
}

bool ParseCommonArg(int argc, char** argv, int& i, CommonOptions* o) {
    const std::string a = argv[i];
    if (i + 1 >= argc) return false;
    const std::string v = argv[i + 1];
    bool ok = false;
    if (a == "--renderer") ok = ParseRenderer(v, &o->renderer);
    else if (a == "--audio-backend") ok = ParseAudio(v, &o->audio);
    else return false;
    if (!ok) fprintf(stderr, "bad value for %s: %s\n", a.c_str(), v.c_str());
    ++i;
    return true;
}

const char* CommonUsage() { return "[--renderer d3d11|sdlgpu|gles2] [--audio-backend sdl|xaudio2]"; }

namespace {

#ifdef __ANDROID__
// SDL's Android backend reports every key with the same keyboard id; TodActivity (static methods) knows the Android input device.
jclass ActivityClass(JNIEnv* env) {
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!activity) return nullptr;
    jclass cls = env->GetObjectClass(activity);
    env->DeleteLocalRef(activity);
    return cls;
}
uint32_t AndroidKeyboardDevice() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = env ? ActivityClass(env) : nullptr;
    jint id = 0;
    if (cls) {
        if (jmethodID m = env->GetStaticMethodID(cls, "keyboardDevice", "()I")) id = env->CallStaticIntMethod(cls, m);
        env->DeleteLocalRef(cls);
    }
    if (env && env->ExceptionCheck()) env->ExceptionClear();
    return id > 0 ? static_cast<uint32_t>(id) : 0;
}
void AndroidHideSoftKeyboard() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = env ? ActivityClass(env) : nullptr;
    if (cls) {
        if (jmethodID m = env->GetStaticMethodID(cls, "hideSoftKeyboard", "()V")) env->CallStaticVoidMethod(cls, m);
        env->DeleteLocalRef(cls);
    }
    if (env && env->ExceptionCheck()) env->ExceptionClear();
}
int AndroidKeyboardCount() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = env ? ActivityClass(env) : nullptr;
    jint n = 0;
    if (cls) {
        if (jmethodID m = env->GetStaticMethodID(cls, "keyboardCount", "()I")) n = env->CallStaticIntMethod(cls, m);
        env->DeleteLocalRef(cls);
    }
    if (env && env->ExceptionCheck()) env->ExceptionClear();
    return n;
}
std::string AndroidKeyboardName(uint32_t id) {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = env && id ? ActivityClass(env) : nullptr;
    std::string name;
    if (cls) {
        if (jmethodID m = env->GetStaticMethodID(cls, "keyboardName", "(I)Ljava/lang/String;")) {
            jstring js = static_cast<jstring>(env->CallStaticObjectMethod(cls, m, static_cast<jint>(id)));
            if (js) {
                const char* c = env->GetStringUTFChars(js, nullptr);
                if (c) name = c;
                env->ReleaseStringUTFChars(js, c);
                env->DeleteLocalRef(js);
            }
        }
        env->DeleteLocalRef(cls);
    }
    if (env && env->ExceptionCheck()) env->ExceptionClear();
    return name;
}
#endif

Key MapKey(SDL_Keycode k) {
    switch (k) {
    case SDLK_ESCAPE: return Key::Escape;
    case SDLK_RETURN: case SDLK_KP_ENTER: return Key::Enter;
    case SDLK_SPACE: return Key::Space;
    case SDLK_BACKSPACE: return Key::Backspace;
    case SDLK_LEFT: return Key::Left;
    case SDLK_RIGHT: return Key::Right;
    case SDLK_UP: return Key::Up;
    case SDLK_DOWN: return Key::Down;
    case SDLK_PAGEUP: return Key::PageUp;
    case SDLK_PAGEDOWN: return Key::PageDown;
    case SDLK_HOME: return Key::Home;
    case SDLK_END: return Key::End;
    case SDLK_A: return Key::A;
    case SDLK_P: return Key::P;
    case SDLK_F10: case SDLK_PAUSE: return Key::F10;
    case SDLK_G: return Key::G;
    case SDLK_H: return Key::H;
    default: return Key::Unknown;
    }
}

}  // namespace

struct FileDialogState { std::mutex mutex; bool running = false, done = false; int status = 2; std::string path; };

struct Platform::Impl {
    Options opt;
    Renderer selected = Renderer::SdlGpu;
    bool sdlVideo = false;
    SDL_Window* window = nullptr;
#ifdef TOD_HAVE_X11_KEYBOARDS
    std::unique_ptr<platform::X11Keyboards> x11Keyboards;  // physical keyboard ids on X11 (SDL gives 0 there)
#endif
    // file dialog: the SDL callback (any thread) fills `dialog`, PollFileDialog hands it to the game thread once
    FileDialogState dialog;

    // Application activation (Event::Type::Focus): the last state reported, and the state the platform saw last.
    bool activeReported = true, activeNow = true;
#ifdef _WIN32
    HWND hwnd = nullptr;
    // WM_ACTIVATEAPP is sent (not posted), so it never passes SDL's message hook: the window procedure is subclassed.
    WNDPROC sdlProc = nullptr;
    static Impl* activeImpl;
    static LRESULT CALLBACK ActivateProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        Impl* self = activeImpl;
        if (msg == WM_ACTIVATEAPP && self) self->activeNow = wp != 0;
        return CallWindowProcW(self ? self->sdlProc : DefWindowProcW, h, msg, wp, lp);
    }
#endif

};

#ifdef _WIN32
Platform::Impl* Platform::Impl::activeImpl = nullptr;
#endif


namespace {

#if !defined(_WIN32) && defined(TOD_HAVE_SDL_GPU)
// Can SDL_GPU drive a window here? A Vulkan device is created and a hidden window claimed for it, then both are released.
bool ProbeSdlGpu(std::string* why) {
    SDL_Window* window = SDL_CreateWindow("probe", 64, 64, SDL_WINDOW_HIDDEN);
    if (!window) {
        *why = std::string("SDL_CreateWindow: ") + SDL_GetError();
        return false;
    }
    SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    bool ok = false;
    if (!device) {
        *why = std::string("no Vulkan device: ") + SDL_GetError();
    } else {
        // The window must be presentable (a nested X server without DRI3 has a Vulkan device but no surface support).
        ok = SDL_WindowSupportsGPUSwapchainComposition(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR) &&
             SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_VSYNC);
        if (!ok)
            *why = "the window cannot be presented through Vulkan";
        else if (!SDL_ClaimWindowForGPUDevice(device, window))
            { ok = false; *why = std::string("no swap chain: ") + SDL_GetError(); }
        else
            SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyGPUDevice(device);
    }
    SDL_DestroyWindow(window);
    return ok;
}
#endif

// The automatic renderer: D3D11 on Windows; elsewhere SDL_GPU when it works on this machine, else GLES2 (Raspberry Pi 1 / 3, no
// Vulkan), else SDL_GPU anyway so that the failure message names it.
Renderer ChooseRenderer(std::string* reason) {
#ifdef _WIN32
    *reason = "Windows";
    return Renderer::D3D11;
#else
#ifdef TOD_HAVE_SDL_GPU
    std::string why;
    if (ProbeSdlGpu(&why)) {
        *reason = "Vulkan available";
        return Renderer::SdlGpu;
    }
#ifdef TOD_HAVE_GLES2
    *reason = "SDL_GPU unavailable: " + why;
    return Renderer::Gles2;
#else
    *reason = why;
    return Renderer::SdlGpu;
#endif
#else
#ifdef TOD_HAVE_GLES2
    *reason = "built without SDL_GPU";
    return Renderer::Gles2;
#else
    *reason = "no renderer built in";
    return Renderer::SdlGpu;
#endif
#endif
#endif
}

}  // namespace

Renderer Platform::SelectedRenderer() const { return impl_->selected; }

Platform::Platform() : impl_(std::make_unique<Impl>()) {}

Platform::~Platform() {
#ifdef _WIN32
    if (impl_->sdlProc && impl_->hwnd) SetWindowLongPtrW(impl_->hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(impl_->sdlProc));
    if (Impl::activeImpl == impl_.get()) Impl::activeImpl = nullptr;
#endif
    if (impl_->window) SDL_DestroyWindow(impl_->window);
    if (impl_->sdlVideo) SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

bool Platform::Init(const Options& o, std::string* error) {
    Impl& m = *impl_;
    m.opt = o;
    m.selected = o.gles ? Renderer::Gles2 : DefaultRenderer();
    if (!o.window) return true;  // headless: no probe, the device is created off-screen
    std::string autoReason;
#ifdef _WIN32
    // SDL's raw keyboard path supplies distinct device IDs for local two-keyboard play.
    if (o.interactive) SDL_SetHint(SDL_HINT_WINDOWS_RAW_KEYBOARD, "1");
#endif
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
        return false;
    }
    m.sdlVideo = true;
    if (o.autoRenderer) {
        m.selected = ChooseRenderer(&autoReason);
        m.opt.gles = m.selected == Renderer::Gles2;
        std::fprintf(stderr, "renderer: automatic choice %s (%s)\n", Name(m.selected), autoReason.c_str());
    }
    if (m.opt.gles) {  // an OpenGL ES 2.0 window (EGL): the attributes must be set before the window exists
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);  // the GLES2 renderer may draw straight into this window's back buffer
    }
    m.window = SDL_CreateWindow(o.title.c_str(), o.width, o.height,
                                (o.resizable ? SDL_WINDOW_RESIZABLE : 0) | (o.hidden ? SDL_WINDOW_HIDDEN : 0) |
                                    (m.opt.gles ? SDL_WINDOW_OPENGL : 0));
    if (!m.window) {
        if (error) *error = std::string("SDL_CreateWindow: ") + SDL_GetError();
        return false;
    }
    // On the console (SDL's KMS/DRM driver, Raspberry Pi without a desktop) SDL draws its default arrow at the top left corner; the game is
    // keyboard-only and nothing there would move or use it.
    if (const char* driver = SDL_GetCurrentVideoDriver(); driver && std::strcmp(driver, "kmsdrm") == 0) SDL_HideCursor();
#ifdef TOD_HAVE_X11_KEYBOARDS
    if (const char* driver = SDL_GetCurrentVideoDriver(); driver && std::strcmp(driver, "x11") == 0) {
        auto keyboards = std::make_unique<platform::X11Keyboards>();
        if (keyboards->Ok()) m.x11Keyboards = std::move(keyboards);
    }
#endif
#ifdef _WIN32
    m.hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(m.window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (m.hwnd && !Impl::activeImpl) {
        Impl::activeImpl = &m;
        m.sdlProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(m.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Impl::ActivateProc)));
    }
#endif
    return true;
}

bool Platform::ShowWindow(std::string* error) {
    if (!impl_->window) return true;  // headless: do not initialize video or affect another window
#ifdef _WIN32
    const auto flags = SDL_GetWindowFlags(impl_->window);
    const bool pendingFullscreen = (flags & SDL_WINDOW_HIDDEN) && (flags & SDL_WINDOW_FULLSCREEN);
    // SDL temporarily uses its borderless-windowed style before applying pending fullscreen. Its Windows defaults
    // retain WS_CAPTION/WS_THICKFRAME there, which can flash before the first GPU present. Suppress them only during
    // this reveal; ordinary windowed mode keeps its decorations and the caller's effective hints are restored.
    const char* hints[] = {"SDL_BORDERLESS_WINDOWED_STYLE", "SDL_BORDERLESS_RESIZABLE_STYLE"};
    std::string previous[2];
    bool hadPrevious[2] = {};
    if (pendingFullscreen) for (int i = 0; i < 2; ++i) {
        const char* value = SDL_GetHint(hints[i]);
        hadPrevious[i] = value != nullptr;
        if (value) previous[i] = value;
        SDL_SetHintWithPriority(hints[i], "0", SDL_HINT_OVERRIDE);
    }
#endif
    const bool shown = SDL_ShowWindow(impl_->window) && SDL_SyncWindow(impl_->window);
    if (!shown && error) *error = std::string("Show window: ") + SDL_GetError();
#ifdef _WIN32
    if (pendingFullscreen) for (int i = 0; i < 2; ++i) {
        SDL_ResetHint(hints[i]);
        if (hadPrevious[i] && !SDL_SetHint(hints[i], previous[i].c_str()) &&
            previous[i] != (SDL_GetHint(hints[i]) ? SDL_GetHint(hints[i]) : ""))
            SDL_SetHintWithPriority(hints[i], previous[i].c_str(), SDL_HINT_OVERRIDE);
    }
#endif
    return shown;
}

bool Platform::PollEvent(Event* e) {
    Impl& m = *impl_;
    if (!m.sdlVideo) return false;
    SDL_Event ev;
    auto focusChange = [&] {
        if (m.activeNow == m.activeReported) return false;
        m.activeReported = m.activeNow;
        *e = Event{};
        e->type = Event::Type::Focus;
        e->active = m.activeNow;
        return true;
    };
    if (focusChange()) return true;
    while (SDL_PollEvent(&ev)) {
        *e = Event{};
        switch (ev.type) {
#ifndef _WIN32
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            m.activeNow = ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
            if (focusChange()) return true;
            continue;
#endif
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            e->type = Event::Type::Quit;
            return true;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const bool down = ev.type == SDL_EVENT_KEY_DOWN;
            // Alt+F4 closes the game even where no window manager does it (the Pi's KMSDRM console).
            if (down && ev.key.key == SDLK_F4 && (ev.key.mod & SDL_KMOD_ALT) && !ev.key.repeat) {
                e->type = Event::Type::Quit;
                return true;
            }
            e->type = down ? Event::Type::KeyDown : Event::Type::KeyUp;
            e->key = MapKey(ev.key.key);
#ifdef __ANDROID__
            // The XGIMI's firmware takes the Escape press before the app sees it (only the release arrives): F9 stands in for Escape.
            if (ev.key.key == SDLK_F9) e->key = Key::Escape;
#endif
            if (ev.key.key == SDLK_F11) e->key = Key::F11;
            SDL_Scancode scancode = ev.key.scancode;
#ifdef __ANDROID__
            // TodActivity re-sends the ISO key (evdev 86) as ZENKAKU_HANKAKU = LANG5, because Android reports it as the backslash key.
            if (scancode == SDL_SCANCODE_LANG5) scancode = SDL_SCANCODE_NONUSBACKSLASH;
#endif
            e->scanCode = static_cast<uint16_t>(scancode);
            e->keyboardId = ev.key.which;
#ifdef __ANDROID__
            e->keyboardId = AndroidKeyboardDevice();  // SDL gives all keys on Android the same id; TodActivity knows the real device
#endif
#ifdef TOD_HAVE_X11_KEYBOARDS
            if (!e->keyboardId && m.x11Keyboards) e->keyboardId = m.x11Keyboards->Lookup(ev.key.raw, down);
#endif
            e->ch = ev.key.key >= 32 && ev.key.key < 127 ? static_cast<char>(ev.key.key) : 0;  // SDL keycodes are ASCII there
            e->shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
            {
                // The text the layout produces for this physical key: German Z / Y, AZERTY A / Q, shifted symbols.
                // AltGr (ISO level 3: @ on German Q, { [ ] } \\ ~ | on the digit row ...) is part of the layout's text: ask for that level,
                // and fall back to the Shift-only one when the layout has nothing there (a US keyboard's right Alt is a plain Alt).
                const SDL_Keymod shiftMod = ev.key.mod & SDL_KMOD_SHIFT;
                SDL_Keycode typed = SDL_GetKeyFromScancode(scancode, shiftMod, false);
                if (ev.key.mod & (SDL_KMOD_MODE | SDL_KMOD_RALT)) {
                    const SDL_Keycode level3 = SDL_GetKeyFromScancode(scancode, shiftMod | SDL_KMOD_MODE, false);
                    if (level3 != SDLK_UNKNOWN) typed = level3;
                }
                e->layoutChar = typed >= 32 && typed < 127 ? static_cast<char>(typed) : 0;
                if (e->layoutChar >= 'A' && e->layoutChar <= 'Z') e->layoutChar += 'a' - 'A';
                e->layoutCodepoint = typed >= 127 && typed < 0x40000000u ? static_cast<char32_t>(typed) : 0;
            }
            e->alt = (ev.key.mod & SDL_KMOD_ALT) != 0;
            e->altGr = (ev.key.mod & (SDL_KMOD_MODE | SDL_KMOD_RALT)) != 0;
            e->repeat = ev.key.repeat;
            return true;
        }
        case SDL_EVENT_TEXT_INPUT:
            e->type = Event::Type::Text;
            e->text = ev.text.text ? ev.text.text : "";
            return true;
        default:
            continue;
        }
    }
    return false;
}

double Platform::Seconds() const {
    return static_cast<double>(SDL_GetPerformanceCounter()) / static_cast<double>(SDL_GetPerformanceFrequency());
}

void Platform::Delay(int ms) { SDL_Delay(static_cast<Uint32>(ms)); }
static void SDLCALL FileDialogDone(void* userdata, const char* const* files, int) {
    auto& d = *static_cast<FileDialogState*>(userdata);
    std::lock_guard<std::mutex> lock(d.mutex);
    d.done = true;
    if (!files) d.status = 2;                         // an error (no portal / desktop)
    else if (!files[0]) d.status = 1;                  // cancelled
    else { d.status = 0; d.path = files[0]; }
}

bool Platform::StartFileDialog(FileDialogKind kind, const std::string& defaultLocation) {
    if (!impl_->window) return false;
    {
        std::lock_guard<std::mutex> lock(impl_->dialog.mutex);
        if (impl_->dialog.running) return false;
        impl_->dialog.running = true; impl_->dialog.done = false; impl_->dialog.path.clear();
    }
    static const SDL_DialogFileFilter kJson[] = {{"Wordlists (*.json)", "json"}, {"All files", "*"}};
    if (kind == FileDialogKind::Open) SDL_ShowOpenFileDialog(FileDialogDone, &impl_->dialog, impl_->window, kJson, 2, defaultLocation.c_str(), false);
    else SDL_ShowSaveFileDialog(FileDialogDone, &impl_->dialog, impl_->window, kJson, 2, defaultLocation.c_str());
    return true;
}

bool Platform::PollFileDialog(int* status, std::string* path) {
    std::lock_guard<std::mutex> lock(impl_->dialog.mutex);
    if (!impl_->dialog.running || !impl_->dialog.done) return false;
    impl_->dialog.running = false;
    *status = impl_->dialog.status;
    *path = impl_->dialog.path;
    return true;
}

void Platform::SetTextInput(bool enabled) {
    if (!impl_->window) return;
    const bool active = SDL_TextInputActive(impl_->window);
    if (enabled && !active) {
        SDL_StartTextInput(impl_->window);
#ifdef __ANDROID__
        AndroidHideSoftKeyboard();   // SDL opens the on-screen keyboard; the typing comes from the attached ones
#endif
    }
    else if (!enabled && active) SDL_StopTextInput(impl_->window);
}

int Platform::KeyboardCount() const {
#ifdef __ANDROID__
    return AndroidKeyboardCount();
#endif
    int n = 0;
    SDL_KeyboardID* ids = SDL_GetKeyboards(&n);
    SDL_free(ids);
#ifdef TOD_HAVE_X11_KEYBOARDS
    if (n <= 1 && impl_->x11Keyboards) n = impl_->x11Keyboards->Count();
#endif
    return n;
}
std::string Platform::KeyboardName(uint32_t keyboardId) const {
#ifdef __ANDROID__
    return AndroidKeyboardName(keyboardId);
#endif
    const char* name = keyboardId ? SDL_GetKeyboardNameForID(static_cast<SDL_KeyboardID>(keyboardId)) : nullptr;
#ifdef TOD_HAVE_X11_KEYBOARDS
    if (!name && impl_->x11Keyboards) return impl_->x11Keyboards->Name(keyboardId);
#endif
    return name ? name : "";
}

namespace {
// Layout name (TOD_KEY_LAYOUT, or an xkb / console layout such as "de", "de-latin1", "de_nodeadkeys") -> family of KeyboardLayoutFamily; 0 = US art / unknown.
int FamilyFromLayoutName(std::string n) {
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (const size_t cut = n.find_first_of("-_(:"); cut != std::string::npos && n != "latam") n.resize(cut);
    return n == "de" ? 1 : n == "fr" ? 2 : n == "it" ? 3 : n == "es" ? 4 : n == "latam" ? 5 : n == "ar" ? 21 : n == "tamil" ? 36 : n == "te" ? 35 : n == "jis" || n == "jp" ? 16 :
           n == "ge" ? 70 : n == "ru" ? 60 : n == "ro" ? 40 : n == "tr" ? 41 : n == "fa" ? 31 : n == "ko" || n == "kr" ? 90 : n == "pt" ? 50 : n == "ptbr" || n == "br" ? 51 :
           (n == "deva" || n == "hi" || n == "mr") ? 30 : n == "bn" ? 20 : 0;
}
#ifndef _WIN32
// The system's keyboard layout when SDL cannot tell it: SDL's KMSDRM / console keymap only drives text input, its scancode -> key table stays US.
// XKB_DEFAULT_LAYOUT, then XKBLAYOUT of /etc/default/keyboard (Debian / Raspberry Pi OS), then /etc/vconsole.conf (XKBLAYOUT, else KEYMAP).
int SystemLayoutFamily() {
    static const int family = [] {
        auto first = [](std::string v) {
            v.erase(std::remove_if(v.begin(), v.end(), [](char c) { return c == '"' || c == '\'' || c == '\r' || c == ' '; }), v.end());
            return v.substr(0, v.find(','));
        };
        if (const char* e = std::getenv("XKB_DEFAULT_LAYOUT"); e && *e) return FamilyFromLayoutName(first(e));
        for (const char* path : {"/etc/default/keyboard", "/etc/vconsole.conf"}) {
            std::ifstream in(path);
            std::string line, xkb, keymap;
            while (std::getline(in, line)) {
                if (line.rfind("XKBLAYOUT=", 0) == 0) xkb = first(line.substr(10));
                else if (line.rfind("KEYMAP=", 0) == 0) keymap = first(line.substr(7));
            }
            if (!xkb.empty()) return FamilyFromLayoutName(xkb);
            if (!keymap.empty()) return FamilyFromLayoutName(keymap);
        }
        return 0;
    }();
    return family;
}
#endif
}  // namespace

int Platform::KeyboardLayoutFamily() const {
    if (const char* forced = std::getenv("TOD_KEY_LAYOUT"); forced && std::string(forced) != "language") return FamilyFromLayoutName(forced);
#ifdef __EMSCRIPTEN__
    if (char name[16]; TodBrowserLayoutName(name, sizeof(name)) > 0) return FamilyFromLayoutName(name);
#endif
    // Ask the OS layout what its keys give, so every German variant (de, de-CH, ...) with these letters is covered: Z on the Y position
    // and the umlauts on the keys right of P and L.
    const SDL_Keycode y = SDL_GetKeyFromScancode(SDL_SCANCODE_Y, 0, false), bracket = SDL_GetKeyFromScancode(SDL_SCANCODE_LEFTBRACKET, 0, false);
    const SDL_Keycode semicolon = SDL_GetKeyFromScancode(SDL_SCANCODE_SEMICOLON, 0, false);
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x636 && SDL_GetKeyFromScancode(SDL_SCANCODE_W, 0, false) == 0x635 && semicolon == 0x643) return 21;  // Arabic 101 (ك on the ; key; Persian has ک there)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x636 && SDL_GetKeyFromScancode(SDL_SCANCODE_W, 0, false) == 0x635) return 31;  // Persian (ISIRI 9147)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x3142) return 90;  // Korean layout with Hangul jamo on the keys (ㅂ on Q)
    // Tamil InScript: the K, L and A positions give U+0B95, U+0BA4 and U+0BCB (Tamil 99 and the typewriter layouts put other letters there)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_K, 0, false) == 0x0B95 && SDL_GetKeyFromScancode(SDL_SCANCODE_L, 0, false) == 0x0BA4 && SDL_GetKeyFromScancode(SDL_SCANCODE_A, 0, false) == 0x0BCB) return 36;
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 'a' && SDL_GetKeyFromScancode(SDL_SCANCODE_W, 0, false) == 'z') return 2;  // AZERTY
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x94C) return 30;  // Devanagari InScript (Q = vowel sign au)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x10E5) return 70;  // Georgian (ქ on Q)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_Q, 0, false) == 0x439) return 60;  // Russian (JCUKEN: Q gives Cyrillic Y-short)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_K, 0, false) == 0x0995 && SDL_GetKeyFromScancode(SDL_SCANCODE_D, 0, false) == 0x09CD) return 20;  // Bengali InScript (ক on K, hasanta on D)
    if (bracket == 0xE8 && semicolon == 0xF2) return 3;  // Italian
    if (bracket == '@' && SDL_GetKeyFromScancode(SDL_SCANCODE_APOSTROPHE, 0, false) == ':') return 16;  // Japanese JIS (@ right of P, : right of ;)
    if (bracket == 0x103 && semicolon == 0x219) return 40;  // Romanian Standard (ă right of P, ș right of L)
    if (SDL_GetKeyFromScancode(SDL_SCANCODE_I, 0, false) == 0x131 && semicolon == 0x15F) return 41;  // Turkish Q
    if (semicolon == 0xF1) return SDL_GetKeyFromScancode(SDL_SCANCODE_BACKSLASH, 0, false) == 0xE7 ? 4 : 5;  // Spanish (ç) / Latin American
    if (semicolon == 0xE7) return bracket == '+' ? 50 : 51;  // Portuguese (+ right of P) / Brazilian ABNT2 (dead acute there)
    if (y == 'z' && (bracket == 0xFC || semicolon == 0xF6)) return 1;
#ifndef _WIN32
    // Without X11 / Wayland (Raspberry Pi console) SDL's key table is US whatever the system layout: use the system's own setting.
    if (const char* driver = SDL_GetCurrentVideoDriver(); driver && std::string(driver) != "x11" && std::string(driver) != "wayland") return SystemLayoutFamily();
#endif
    return 0;
}

void Platform::ClientSize(int* w, int* h) const {
    *w = impl_->opt.width;
    *h = impl_->opt.height;
    if (impl_->window) SDL_GetWindowSize(impl_->window, w, h);
}

bool Platform::SetFullscreen(bool on, bool exclusive) {
    Impl& m = *impl_;
    if (!m.window) return false;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(m.window);
    const SDL_DisplayMode* mode = on && exclusive ? SDL_GetCurrentDisplayMode(display) : nullptr;
    if (on && exclusive && !mode) return false;
    if (!SDL_SetWindowFullscreenMode(m.window, mode)) return false;
    if (!SDL_SetWindowFullscreen(m.window, on)) return false;
    SDL_SyncWindow(m.window);
    return true;
}

bool Platform::IsFullscreen() const {
    return impl_->window && (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0;
}

bool Platform::SetWindowSize(int w, int h) {
    Impl& m = *impl_;
    if (!m.window || w <= 0 || h <= 0) return false;
    if (!SDL_SetWindowSize(m.window, w, h)) return false;
    const SDL_DisplayID d = SDL_GetDisplayForWindow(m.window);  // re-centred on its display (a bigger window may not fit where it was)
    SDL_SetWindowPosition(m.window, SDL_WINDOWPOS_CENTERED_DISPLAY(d), SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    SDL_SyncWindow(m.window);
    return true;
}

std::unique_ptr<port::GpuDevice> Platform::CreateGpu(Renderer r, int width, int height, bool followWindowSize, int syncInterval,
                                                     std::string* error) {
    Impl& m = *impl_;
    port::GpuDeviceDesc d;
    d.width = width;
    d.height = height;
    d.offscreen = m.window == nullptr;
    d.followWindowSize = followWindowSize;
    d.syncInterval = syncInterval;
    if (r == Renderer::D3D11) {
#ifdef _WIN32
        d.nativeWindow = m.hwnd;
        return port::CreateD3D11Device(d, error);
#else
        if (error) *error = "the D3D11 renderer is only available on Windows";
        return nullptr;
#endif
    }
    if (r == Renderer::Gles2) {
#ifdef TOD_HAVE_GLES2
        if (!m.sdlVideo) {
            if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
                if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
                return nullptr;
            }
            m.sdlVideo = true;
        }
        d.nativeWindow = m.window;
        return port::CreateGles2Device(d, error);
#else
        if (error) *error = "built without the OpenGL ES 2.0 renderer (TOD_GLES2=OFF)";
        return nullptr;
#endif
    }
#ifdef TOD_HAVE_SDL_GPU
    if (!m.sdlVideo) {  // SDL_CreateGPUDevice needs the video subsystem, also off-screen
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
            if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
            return nullptr;
        }
        m.sdlVideo = true;
    }
    d.nativeWindow = m.window;
    return port::CreateSdlGpuDevice(d, error);
#else
    if (error) *error = "built without the SDL_GPU renderer (TOD_SDL_GPU=OFF)";
    return nullptr;
#endif
}

std::unique_ptr<port::AudioOutput> Platform::CreateAudio(Audio a, const std::string& gameDir, std::string* error) {
    std::unique_ptr<port::AudioOutput> out;
    if (a == Audio::XAudio2) {
#ifdef _WIN32
        out = std::make_unique<port::XAudioBackend>();
#else
        if (error) *error = "XAudio2 is only available on Windows";
        return nullptr;
#endif
    } else {
        out = port::CreateSdlAudio();
    }
    if (!out->Init(gameDir)) {
        if (error) *error = std::string(out->Name()) + " audio init failed: " + SDL_GetError();
        return nullptr;
    }
    return out;
}

bool Platform::SavePng(const std::string& path, const std::vector<uint8_t>& rgba, int width, int height) {
    if (rgba.size() < static_cast<size_t>(width) * height * 4) return false;
    SDL_Surface* s = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(rgba.data()), width * 4);
    if (!s) return false;
    const bool ok = SDL_SavePNG(s, path.c_str());
    SDL_DestroySurface(s);
    return ok;
}

}  // namespace platform
