#pragma once

namespace game {

// The key the on-screen hints name for "Escape". The XGIMI's firmware takes the Escape press before an Android app sees it, so the port
// maps F9 to Escape there (platform_sdl.cpp, docs/ANDROID-PORT.md section 8): every hint says F9 instead.
#ifdef __ANDROID__
inline constexpr const char* kEscapeName = "F9";
inline constexpr const char* kEscapeOrBackspace = "F9 / Backspace";
#else
inline constexpr const char* kEscapeName = "Esc";
inline constexpr const char* kEscapeOrBackspace = "Esc / Backspace";
#endif

}  // namespace game
