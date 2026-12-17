# Android port: handover (2026-12-17)

For whoever continues the Android port. Background, measurements and the reasoning are in [ANDROID-PORT.md](ANDROID-PORT.md) (sections 7 and 8);
this file is the short version: how to get going, where things are, what is open, what not to try again.

**Rule: nothing is compiled on the device.** Build on the laptop, copy the finished APK.

## Start here

The test device is an XGIMI projector (XK03H, Android 11 TV, 32-bit only, a `user` build without root), a German ISO Keychron C3 Pro 8K in one of
its USB ports.

    adb connect <device-ip>:5555                       # "No route to host": the device is off or asleep; adb also drops when it sleeps
    tools/android/build-apk.sh                           # NDK + SDK tools, no Gradle; builds in ~/build/todi18n-android (not /tmp: it is cleared)
    adb install -r ~/build/todi18n-android/todi18n.apk
    adb shell am start -n com.todi18n.app/.TodActivity   # or the "todi18n" tile on the TV home screen

`lang/` and `scenes/` are APK assets, unpacked by `TodActivity` into the external files folder at the first start after each install
(`build-apk.sh` stages the git-tracked files, without `icons-src` and the READMEs). The game data is **not** in the APK: at the first start
`src/port/tools/android_data.cpp` finds the user's game folder (`game/` or `TOD/` in the root of the internal storage or of a USB stick; the roots
come from `volumes.txt`, written by `TodActivity`), copies the manifest files (`setup::Manifest()`, ~590 MB) into the app's external files folder
`game/` while hashing them (the copy is the check; a file already there with the right size is skipped, so an interrupted start continues),
copies `voice/` if the source has one, and writes the bank with `setup::MakeBank` last. After that `game/` + bank is what every start uses (the
same layout an `adb push game` gives), and the stick is not needed. Measured on the XGIMI: about 67 s for the copy and check, 3 s for the bank.
Reading the stick (first start only) needs `READ_EXTERNAL_STORAGE` and, on Android 11, **targetSdk 29 with `requestLegacyExternalStorage`** (manifest, `build-apk.sh`
`--target-sdk-version 29`); the app asks with the system dialog. For testing without the dialog: `adb shell pm grant com.todi18n.app android.permission.READ_EXTERNAL_STORAGE` (`pm revoke` to see the dialog again).

Saves and settings are in the app's internal storage (`/data/data/com.todi18n.app/files/user`).

Looking at it:

    adb logcat -s todi18n                                # the game's stdout / stderr (tag todi18n), the Java side logs with the same tag
    adb shell screencap -p /data/local/tmp/s.png; adb pull /data/local/tmp/s.png     # not `exec-out screencap`: the vendor prints a line into the PNG
    adb shell dumpsys media.audio_flinger                # audio path of the app (an MMAP track is the fast one)

The TV screensaver starts after a few idle minutes, moves the app to the background and hides system dialogs: wake it with
`adb shell input keyevent KEYCODE_WAKEUP` and start the app again.

## Where the code is

| What | Where |
|---|---|
| APK: manifest, activity, icons, USB filter | `android/` (`AndroidManifest.xml`, `java/com/todi18n/app/TodActivity.java`, `res/`) |
| Build script (APK from the NDK build of `tod` as `libmain.so` + SDL3 shared) | `tools/android/build-apk.sh`; icons from `todi18n.ico`: `tools/android/make-icons.sh` |
| CMake: SDL shared, SDL_GPU off, the `main` library | root `CMakeLists.txt`, `src/port/CMakeLists.txt` (`if(ANDROID)`) |
| Start-up on Android: data folder, ini, logcat forwarding, `TOD_KEY_LAYOUT=language` default | `src/port/tools/play.cpp` (the `__ANDROID__` blocks near the top of `main`) |
| The ISO key (evdev 86 -> scancode 100) | `TodActivity.dispatchKeyEvent` + `src/port/platform/platform_sdl.cpp` (LANG5 -> NONUSBACKSLASH) |
| Audio at 48 kHz, 256-frame buffers | `src/port/audio/sdl_audio_backend.cpp` |
| Keychron key lights | `src/port/tools/keychron_hid.h` (Android branch) + `TodActivity.keychronOpen / keychronXfer`; protocol: [KEYCHRON-LEDS.md](KEYCHRON-LEDS.md) |
| Renderer | `--renderer gles2` (`render/gles2_device.cpp`), chosen automatically on Android |

The APK is signed with a throw-away key in `~/.android/todi18n-debug.keystore`. Sideloaded only.

## State

Works: boot, intro, title, menus, Arcade, the tutorials (also the free words), typing with the German layout including the umlauts and the ISO
key, sound without noticeable delay, the home-screen tile, the Keychron key lights, and (2026-12-17) installing from a USB stick: the APK from the
file manager, the game folder copied and checked on the device at the first start ([ANDROID-INSTALL.md](ANDROID-INSTALL.md)).

Not measured yet: frame rate in a busy stage, input latency (the user finds it small), determinism against the x86 build.

## Open

1. **Black tutorial after F10.** Leave a tutorial with F10, start any tutorial again: black screen, F10 still returns to the menu. Not reproduced
   under logging and no error in the log. Next: reproduce with `adb logcat -s todi18n` open, and check whether the laptop does the same
   (`todi18n --real`, tutorial, F10, tutorial). `PortTutorialActive()` is `eventMode == 8 && gameMode == 6` (`world_typing.cpp`): look at what F10
   leaves behind in the tutorial state (`world_front.cpp`, `world_tutorial.cpp`).
2. **Escape rarely defocuses a zombie on Android.** In one logged session Java saw an Escape *release* and no press. Next: log `KeyEvent` for
   `KEYCODE_ESCAPE` in `dispatchKeyEvent` and the Escape key events in `platform_sdl.cpp`, have the user press Escape ten times with a zombie
   focused, compare the counts. If the press never reaches the app, the system takes it and only another key can be offered. (On desktop,
   Escape queues the cancel code 0x1B at `play.cpp` `TypingEscapeDropped`.)
3. ~~Bundling `lang/` and `scenes/`, importing the game folder on the device~~ **Done 2026-12-17** (see "Start here"). Still untested: a game folder in the
   shared storage (`/sdcard/TOD`) instead of a stick, an exFAT stick, a stick unplugged during the first copy (it should continue at the next start), a full
   device (the message exists, not triggered), the install from the file manager on a device other than the XGIMI (it worked there, with no consent
   dialog). The app only offers `game`, `TOD`, `tod` and the volume root.
4. A release APK script (a real signing key, version numbers), a frame-rate and latency measurement, the determinism check
   (headless screenshots at the reference frames against x86).

## Do not repeat

- **No system keyboard layout on this device.** `SET_KEYBOARD_LAYOUT` is a signature permission, the build has no root, Gboard's language does
  nothing for a hardware keyboard. The app types by key position with the language's own layout instead.
- **No document picker or all-files-access screen exists on this TV** (probed 2026-12-17: `OPEN_DOCUMENT(_TREE)` and
  `MANAGE_ALL_FILES_ACCESS_PERMISSION` resolve to nothing), and an app cannot list `/storage`. The legacy-storage route above is what works; do not go back to SAF.
- **Do not put build state in `/tmp`.** It was cleared between sessions once, and the lost signing key forced an uninstall.
- **An uninstall deletes the game data and the saves** (the data sits under `/sdcard/Android/data/<package>`). Ask first, push again after.
- **Android reports the ISO key and the backslash as the same key**: any new key handling must go through the activity's re-send, not SDL's scancode.
- **Free-words drill (tutorial lesson 5) is the normal typing engine**; the other lessons read keys by US position on purpose. Dead keys in the
  lessons need SDL text input off (an input method such as ibus swallows them): see `play.cpp` `SetTextInput`.
- Pushing: ask first (AGENTS.md). The GitHub mirror only gets squashed snapshots, never branches.
