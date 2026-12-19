# Porting todi18n to Android (armeabi-v7a)

Continuing the work? Start with [ANDROID-HANDOFF.md](ANDROID-HANDOFF.md) (how to build, install and test, what is open); this file has the background.

Status: feasibility study, 2026-12-13. Numbers marked **(measured)** come from the real device; the rest is **(estimate)**.

**Rule for this project: nothing is compiled on the device.** Everything is cross-compiled on the laptop with the NDK; the device
only receives finished binaries and data (`adb push`).

## 1. Verdict

Feasible. The CPU has plenty of headroom, the GLES2 renderer written for the Raspberry Pi should run unchanged, and the build
needs no source changes so far. What is missing is the Android application around the program (activity, APK, storage, audio).

## 2. Target device

An XGIMI projector (`XK03H`, Android 11 / API 30, Android TV build, `ro.board.platform=m7632`), reached with
`adb connect <device-ip>:5555`.

| | |
|---|---|
| CPU | 4 cores, `armeabi-v7a` only (no 64-bit), NEON, VFPv4, up to 1.5 GHz |
| RAM | 1.7 GB total, about 800 MB available with the system running |
| GPU | Mali-G52, OpenGL ES 3.2, Vulkan 1.1 level (not needed) |
| Display | 1920x1080, 320 dpi |
| Storage | 20 GB free |
| Input | IR and Bluetooth remote only; two USB-A ports for the Keychron keyboard; WiFi/Bluetooth chip |
| ADB | shell user (uid 2000); `/data/local/tmp` is writable and executable |

## 3. Measurements

`tools/logic_bench` (game logic only, no renderer), `game` and the tool built with the NDK for armeabi-v7a, API 24, `-O2 -mfpu=neon
-ffp-contract=off`, static libc++, run on the device against `game/` (646 MB). Stage-1 demo, 1500 frames, two runs:

| | Logic per frame, mean | p99 | Worst |
|---|---|---|---|
| Laptop | 0.051 ms | | |
| Pi 1 (ARMv6) | p50 10.9 ms | 315 ms | 1.9 s |
| **This device** | **0.17-0.21 ms** | 0.28-0.36 ms | 3.5-9 ms |

Boot and attract frames: mean 0.23-0.26 ms, worst 27-29 ms. Peak RSS of the logic alone is 59-60 MB. The 60 Hz budget is 16.7 ms,
so the logic uses about 1 % of it. The Pi 1 spikes do not appear.

`game` builds with `-DTOD_SDL3=OFF -DANDROID_ABI=armeabi-v7a -DANDROID_PLATFORM=android-24` without source changes in 18 s; the
project's own 32-bit check passes.

## 4. Work items

1. **Renderer.** Use `--renderer gles2` (`render/gles2_device.cpp`, GL ES 2.0 functions through `SDL_GL_GetProcAddress`, so no
   link-time GL library). The Pi 3 holds 60 fps at 640x480 (docs/RASPBERRY-PI-1-PORT.md section 4.6); this GPU is faster. Still to
   check: the SDL3 Android window gives an EGL ES 2 context, the depth format (24-bit), and 1080p output (`render=2` or direct).
2. **Application shell.** SDL3 3.4.18 has an Android backend. Needs an `SDLActivity` subclass, `AndroidManifest.xml`
   (leanback launcher intent, landscape, no touch required), `libmain.so` built by CMake from `tools/play.cpp`, and a Gradle or
   manual `aapt2`/`d8`/`apksigner` packaging step. SDL's `main` is `SDL_main` on Android; `play.cpp` has a plain `int main`.
3. **Game data.** 646 MB (`Tod_e.exe` and folders plus the generated `typing_reference.bank`). Android 11 scoped storage forbids
   reading arbitrary folders; use the app's external directory `/sdcard/Android/data/<package>/files/`, filled with `adb push`.
   The data is never modified (project rule); user data goes to the app's internal storage.
4. **Paths.** Replace the `~/.local/share/todi18n` and `std::filesystem` home-directory assumptions with
   `SDL_GetAndroidInternalStoragePath` / `SDL_GetAndroidExternalStoragePath` on Android (25 files use `std::filesystem`; only the
   ones that choose directories need to change).
5. **Audio.** `audio/sdl_audio_backend.cpp` opens one stream per channel; SDL3 maps it to AAudio. **Latency (measured 2026-12-13):**
   at 44.1 kHz and SDL's default buffer the track ran on AudioFlinger's normal mixer with 6372 frames (reported latency 306 ms; sound
   clearly lagged keystrokes). The hardware runs at 48 kHz with an 864-frame (18 ms) HAL period, so the Android build opens the
   device at 48 kHz with `SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES=256`; the stream is then an MMAP track (flags 0x100). Check with
   `adb shell dumpsys media.audio_flinger` (the app's row under the `AudioMmapOut` thread). The single-mixer idea of the Pi doc
   (section 4.4) stays the fallback.
6. **Input.** A USB keyboard arrives as a normal key device. Check: the layout (`KEYBOARD TYPE: SYSTEM`), per-keyboard identity
   for the two-player mode, the Back key (Android sends it for Escape), and that the TV build's input method does not swallow keys.
7. **Memory.** About 800 MB available. The 86 MB `typing_reference.bank` is read whole and then copied (peak about 170 MB,
   docs/RASPBERRY-PI-1-PORT.md section 4.3); fine here, but `mmap` is cheap insurance. Music is loaded whole (up to 15 MB per track).
8. **Launching.** The vendor launcher may not list a normal app. Sideload with `adb install`, start with
   `adb shell am start -n <package>/.<Activity>`; add a leanback launcher category so it shows on the TV home screen.

## 5. Phases

| Phase | Goal | Done when |
|---|---|---|
| 0 | Prove the NDK build and the CPU | **Done 2026-12-13** (section 3) |
| 1 | APK shell | an APK installs, starts, shows a cleared GLES2 frame and receives keys. **Done 2026-12-13** |
| 2 | Renderer and data | the title and a Typing stage render from `/sdcard/Android/data/.../files`. **Done 2026-12-13** (Arcade mode plays) |
| 3 | Audio and input | sound without underruns; Keychron types into menus and a stage. **Audio and keyboard done** (section 7); Escape and the Keychron lights open (section 8) |
| 4 | Determinism | headless screenshots at the reference frames match the x86 build |
| 5 | Packaging | a signed release APK from a script; settings survive restarts |

## 6. Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Vendor Android TV build restricts sideloaded apps or key input | Low-medium | test early (phase 1) with a trivial activity |
| Scoped storage blocks the data folder | Low | the app's external directory is always readable by the app |
| Memory pressure from the system (130 MB free at idle) | Low-medium | stream music, `mmap` the bank |
| `armeabi-v7a` only: Play Store would require 64-bit | n/a | not a goal; the APK is sideloaded |

## 7. Status 2026-12-15: what works and what was learned

Works on the XGIMI: boot, intro, title, menus, Arcade mode, tutorials, typing, sound at low latency, the German ISO Keychron, a TV home-screen
banner and icon (`tools/android/make-icons.sh`).

**Build and install (all on the laptop):** `tools/android/build-apk.sh [BUILD_DIR]` (default `~/build/todi18n-android`; `/tmp` is cleared between sessions), then `adb connect <device-ip>:5555`, `adb install -r
BUILD_DIR/todi18n.apk`, `adb shell am start -n com.todi18n.app/.TodActivity`. The APK is signed with a debug key kept in
`~/.android/todi18n-debug.keystore` (a key in `/tmp` was lost once; Android then refuses the update and only an uninstall helps).
**Voice lines:** `build-apk.sh` bundles `game/voice/<lang>` (git-ignored, generated; `VOICE_DIR` to point elsewhere, `NO_VOICE=1` to skip) as `assets/lang/<lang>/voice`; `TodActivity` unpacks it with `lang/` into the external files dir, where the game finds it after `GAME/voice`. The APK is about 64 MB with them, 14 MB without; each installed APK unpacks them again on its first start.
**Release key:** `~/.android/todi18n-release.keystore` (PKCS12, alias `todi18n`, one password for store and key, valid until 2054-05-05; kept
outside the repository and backed up off the laptop). Certificate SHA-256:
`60:A4:C4:26:89:34:62:C6:45:A6:26:61:78:7A:2F:8A:C3:12:92:DA:46:48:A0:9F:AD:90:3E:D6:0C:82:9E:86`. Build with it:
`KEYSTORE=~/.android/todi18n-release.keystore KS_ALIAS=todi18n KS_PASS=... tools/android/build-apk.sh`; check an APK with
`apksigner verify --print-certs todi18n.apk`. Switching from the debug key needs one uninstall on every device (see above).
**An uninstall deletes the game data** in `/sdcard/Android/data/com.todi18n.app/files/` (and the saves): push `game`, `lang` and `scenes` again
(`adb push game /sdcard/Android/data/com.todi18n.app/files/`, about 40 s). The adb connection drops when the device sleeps: reconnect first.
The device is a `user` build, no root: system keyboard layouts (`SET_KEYBOARD_LAYOUT`, signature permission) cannot be changed, and Gboard's
language does not affect a hardware keyboard.

- **Audio latency.** At 44.1 kHz the track ran on AudioFlinger's normal mixer (306 ms). 48 kHz with 256-frame buffers gives an MMAP track (section 4.5).
- **The ISO key.** Android maps evdev 86 (ISO key) and 43 (backslash) to the same key code, so SDL never reports scancode 100. `TodActivity`
  re-sends evdev 86 as `KEYCODE_ZENKAKU_HANKAKU` (SDL: `LANG5`), `platform_sdl.cpp` turns it back into `SDL_SCANCODE_NONUSBACKSLASH`.
- **Layout.** Android always reports a US layout, so the game's "ISO layout on an ANSI keyboard" note is a wrong guess there. On Android
  `TOD_KEY_LAYOUT=language` is set by default (`play.cpp`): keys are read by position and typed as the language's layout (ö, ä, ü, ß).
- **Free-words drill (tutorial lesson 5)** is the normal typing engine, but the host read it by key position (US `Y` for `z`, no `ö`), on
  every platform. Fixed: `World::PortTutorialFreeWords()`, the host types it like the arcade.
- **Dead keys in the lessons (`´`)** failed on a real X session: ibus/XIM takes the key once SDL text input is on. The position-based
  lessons ignore text events, so text input is off there now.
- **Escape.** The log of one session showed a single Escape *release* reaching the Java layer and no press at all. The system's window manager takes the press (section 8, item 2): F9 stands in for Escape.

## 8. Open

2. ~~Escape on Android~~ **Explained 2026-12-17.** Only the Escape *release* reaches the app (ten presses, ten `action=1`, no `action=0`, device = the
   Keychron). The XGIMI's `XgimiWindowManager` ("interceptKeyBeforeDispatching Have to intercept for Factory adjust", `KEYCODE_ENVELOPE->KEYCODE_BACK`
   in the system log) takes the press first; an app cannot stop that. **F9 is Escape on Android** (`platform_sdl.cpp`), Backspace also cancels the
   Keyboard setup wait. In-game hints still say "Esc".
3. ~~Keychron key lights on Android~~ **Done 2026-12-17.** `KeychronHid` has an Android branch: `TodActivity.keychronOpen()` finds the keyboard (USB
   `3434:0531`), asks for the USB permission once (system dialog; a device filter offers "use by default") and claims the Raw HID interface 1
   (`claimInterface(.., true)`: only that interface loses the kernel driver, typing keeps working); `keychronXfer(byte[32])` writes the command to
   the interrupt OUT endpoint and reads the answer. The native worker thread calls both over JNI and retries every 2 s until the keyboard and
   the permission are there, so a dialog that comes late or a keyboard plugged in later still works. Confirmed on the XGIMI: tutorial keys glow
   and the keyboard's own colours come back. If the app is killed (not closed), the colours stay until the keyboard is replugged.
4. Bundle `lang/` and `scenes/` in the APK (today they are pushed by hand), a release APK script, the determinism check against x86,
   frame-rate measurement in a Typing stage, input latency.
