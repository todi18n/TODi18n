# Porting the `tod` build to WebAssembly

Status: plan, 2026-12-02; phases 1 and 2 done (sections 12, 13), phase 3 mostly done (section 14), phase 4 started (sections 15-18). Everything marked **(verify)** is an assumption to check
in the phase named next to it. Facts about the code come from reading CMakeLists.txt, src/port/CMakeLists.txt and
docs/RASPBERRY-PI-1-PORT.md.

## 1. Verdict

Feasible, and cheaper than the Pi 1 port, because the hard part (a GLES2 renderer) already exists.

| Area | Verdict |
|---|---|
| Platform layer | **Easy.** SDL3 has an Emscripten backend. The port already uses SDL3 for window, events, audio and clock. |
| Graphics | **Mostly done.** `--renderer gles2` (src/port/render/gles2_device.cpp) maps to WebGL2 through Emscripten's GLES2 layer. Work: replace the `SDL_GL_GetProcAddress` loader, check the extension strings. |
| CPU | **Fine.** The Pi 1 is 14-57x slower than the laptop, and wasm runs at roughly 0.5-0.8x native. |
| Pointers | **Good.** The build is already 32-bit clean (`TOD_ALLOW_64BIT` is OFF by default), which matches wasm32. |
| Main loop | **Real work.** The game probably has a blocking `while` loop, which a browser forbids (verify, phase 1). |
| Game data | **Biggest decision.** About 611 MB, and the original assets belong to Sega. They cannot be hosted. See section 3. |
| Threads | Optional. `asset_store.cpp` uses a worker pool. It can run single-threaded or use pthreads (section 5). |
| Audio | **Medium.** Music is loaded whole (the Pi plan says this too). The browser needs a user gesture before audio starts. |
| Online code | **None.** The `tod` target already links inert net/update stubs, so no socket code exists to port. |

Scope: the `tod` target only (Typing of the Dead mode, all 31 languages). Not the HOTD2 online build, lightguns,
Wii remotes, DLSS/FSR, D3D, or Keychron LEDs.

## 2. Decisions to make first

1. **Data licensing and delivery. DECIDED 2026-12-02: bring your own files.** The page asks the user to
   select their original TOD install folder (or a zip). The browser copies it into IndexedDB once. The port's
   own content (lang/, 73 MB, plus the bootstrap scene) can be hosted. Hosting the original data is not an option.
   Pick this before any work on packaging.
2. **Which languages ship in the default download.** `lang/` is 73 MB. Loading it lazily per language would
   cut the first download to a few MB. This decides how the loader in section 3 works.
3. **Target browsers.** Assume current Chrome/Firefox/Safari with WebGL2. Safari matters for audio and
   storage quotas.
4. **Hosting. DECIDED 2026-12-02: self-hosted by the owner.** Static files only, and the headers are under our
   control, so pthreads (section 5) are possible: serve `Cross-Origin-Opener-Policy: same-origin` and
   `Cross-Origin-Embedder-Policy: require-corp` on the page and the wasm/js files. The build must then not load
   cross-origin resources (fonts, CDNs) without CORP/CORS headers. Serve `.wasm` as `application/wasm`, and
   precompressed brotli if the server supports it.

## 3. Data and filesystem

The code reads files with `fopen`/`ifstream`/`std::filesystem` in about 68 source files and expects writable
saves, settings and scores next to the game.

- **Read-only data**: Emscripten's virtual FS. The user-supplied original files are loaded from a file picker
  (`<input webkitdirectory>` or a zip) and written to `/data`. Persist them to IndexedDB through
  `-lidbfs.js` (IDBFS) so the user does it once. The loader must work at runtime: **no `--preload-file`**,
  because that would embed Sega data in the build output.
- **Port data (`lang/`, scenes)**: either `--preload-file` into a `.data` bundle, or fetched on demand with
  `emscripten_fetch` into MEMFS/IDBFS. Prefer on-demand, one language at a time.
- **Writable state** (settings ini, scores, profiles, unlock bytes, saves): mount IDBFS at `/home/web_user/state`.
  Call `FS.syncfs(false)` after writes and on `visibilitychange`/`pagehide`. This needs a small hook where the
  port saves files (verify that saves are centralised, phase 1).
- **Case-insensitive paths.** The Linux build already handles case-insensitive game paths, so the same code
  works on Emscripten's case-sensitive FS.
- **Memory**: 611 MB of data in MEMFS plus textures decoded to RGBA8 can exceed the practical wasm32 limit
  (about 2 GB, less on mobile). Keep original data in IDBFS and read on demand where possible, and apply the
  Pi 1 memory work (compressed textures or on-demand decode, streamed music) from RASPBERRY-PI-1-PORT.md.
  Measure peak heap in phase 2.

## 4. Main loop and timing

The browser needs control back every frame. Two routes:

- **A. `SDL_MAIN_USE_CALLBACKS`** (`SDL_AppInit`/`SDL_AppIterate`/`SDL_AppEvent`). SDL3 maps this to
  `emscripten_set_main_loop`. Cleanest, but requires splitting the existing top-level loop into init / iterate /
  quit. Recommended.
- **B. Asyncify** (`-sASYNCIFY`). Leave the blocking loop and let `SDL_Delay`/`SDL_WaitEvent` yield. Quick to
  get running, costs 30-50% code size and some speed, and is fragile around deep call stacks. Use only as the
  phase 1 stepping stone, not the final form.

The game logic is a fixed 60 Hz step. Keep the accumulator, drive it from `requestAnimationFrame`, and cap catch-up
steps (a backgrounded tab will deliver a huge delta). Audio must not be tied to frame time.

## 5. Build system

- Toolchain: Emscripten (`emcmake cmake`), pinned version in the repo docs. Preset `build-wasm`.
- SDL3 is already fetched by FetchContent at the pinned 3.4.18, which supports Emscripten. No system SDL.
- New option `TOD_WASM` that: forces `TOD_SDL_GPU=OFF`, turns off every Windows/D3D/DLSS/FSR/hidapi/Wii/Sinden
  target, and builds only `port_play_tod` as `tod.html`/`tod.js`/`tod.wasm`.
- Flags to try first: `-sUSE_WEBGL2=1 -sFULL_ES2=1 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=2gb -sSTACK_SIZE=...
  -lidbfs.js -sEXPORTED_RUNTIME_METHODS=FS`, `-O2`, later `-O3`/`-flto` and `wasm-opt`.
- `sizeof(void*) == 4` already satisfies the 32-bit check at CMakeLists.txt:7.
- **Threads**: start with `-pthread` off and make the asset worker pool run inline (`hardware_concurrency()`
  returns 1 in that case, verify at asset_store.cpp:683). Add pthreads (`-pthread`, `-sPTHREAD_POOL_SIZE=...`)
  only if loading stalls. They need SharedArrayBuffer, so the self-hosted server must send COOP/COEP (section 2).
  Their benefit is background asset decoding without frame hitches; the cost is a harder build and debugging.
  Phase 1 also has to read the other thread users (update_check.cpp, platform_sdl.cpp, input/net code), since
  only asset_store.cpp is confirmed to run real worker threads.
- Keep the existing CTest unit tests compiled natively, as now. Optionally build a few with Node (`emcc -sNODERAWFS`)
  to catch wasm-only differences such as `long` size or struct packing.

## 6. Renderer

- `gles2_device.cpp` loads every function with `SDL_GL_GetProcAddress` through the macro at line 283. On
  Emscripten, link against the Emscripten GL layer and resolve through `emscripten_webgl_get_proc_address`, or
  keep SDL's call if the SDL Emscripten backend supports it (verify, phase 2).
- Window: `SDL_WINDOW_OPENGL` with ES attributes, as `platform_sdl.cpp:378` already does. SDL creates the WebGL
  context on the canvas.
- Extensions checked in code: `GL_OES_texture_npot`, `GL_OES_depth24`. WebGL2 includes both as core. Check any
  other optional ones at runtime (line ~292).
- Shaders: GLSL ES 1.00 sources in `gles2_shaders.h` work on WebGL2. WebGL is stricter about
  precision qualifiers and uninitialised variables, so expect some fixes. `shaders_hlsl` and SPIR-V are not
  needed.
- Context loss: handle `webglcontextlost`/`restored` by recreating textures and buffers (the D3D path likely
  has nothing like it). First version may just reload the page, but this must be a conscious choice.
- Performance traps: per-frame `glBufferData` and CPU skinning uploads, `glReadPixels`, and synchronous
  `glGetError` calls are all slow in WebGL. Profile with the browser's performance tab.

## 7. Audio

- `sdl_audio_backend.cpp` opens one logical device per channel (`SDL_OpenAudioDeviceStream`). Check that SDL's
  Emscripten audio backend copes with many streams. The Pi plan already recommends a single mixer stream, and
  the same change is the safer choice here (verify, phase 3).
- Autoplay policy: nothing sounds until a user gesture. Add a "click to start" overlay, which also provides the
  moment to resume the AudioContext. Do this before the logos/title music start.
- Music is loaded whole. Stream it (or decode lazily) to limit heap use.
- Latency: SDL on Emscripten uses AudioWorklet (with `-sAUDIO_WORKLET`) or ScriptProcessor. Typing sounds are
  latency-sensitive, so test both.

## 8. Input

This is a keyboard game, and the keyboard is where the web differs most.

- The port has its own layout and dead-key handling (`key_layout`, `typing_rules`, hook-side dead keys, `TOD_KEYBOARD`).
  On the web, prefer `KeyboardEvent.key` (the produced character) for text, and `code` for physical position.
  Check how `platform_sdl.cpp` consumes `SDL_EVENT_KEY_DOWN` versus text-input events, because SDL3's
  Emscripten backend maps these differently from desktop (verify, phase 4).
- **IME languages** (Chinese, Japanese, Korean, Hindi, Tamil, Vietnamese via Telex...). These need
  `SDL_StartTextInput` and composition events, and the browser only delivers them to a focused text element.
  Plan a hidden `<input>` overlay, or accept the web build supporting direct-key languages first
  (EN, DE, FR, ES, PT, RO, RU, AR...) and add IME languages as a second step.
- Browser-reserved keys: F5, F11, F12, Ctrl+W, Tab, and the F-key bank used by the original mode. Call
  `preventDefault` where allowed, and list the ones that cannot be captured. (The `Shift+F11` style hotkeys used
  for dictation are unrelated to this game.)
- Touch/mobile: no physical keyboard, so out of scope for v1.
- Pointer lock and fullscreen need a user gesture. The existing fullscreen toggle should go through SDL.

## 9. Phases

Each phase ends with something runnable and a note in this file.

1. **Skeleton (1-2 days).** `TOD_WASM` option, Emscripten toolchain file, build only a tiny executable that
   opens an SDL window and clears to a colour, then the lang/ unit tests in Node. Answer the open questions:
   main-loop shape, where saves are written, thread usage. Exit: a page shows the colour.
2. **Renderer and loop (3-5 days).** Convert the loop (route A, or Asyncify as a stopgap), build `port_play_tod`
   for wasm, load a small hard-coded data folder via preload, get the TOD title card on screen with
   `--renderer gles2`. Compare screenshots against the laptop GLES2 output. Measure heap and frame time.
3. **Data and persistence (3-4 days).** File-picker import of the original install into IDBFS, state mount,
   `syncfs` hooks, lazy per-language fetch of `lang/`. Exit: reload the page and keep scores and settings, and
   no re-import needed.
4. **Audio and input (3-4 days).** Click-to-start, stable mixer, text input path, reserved-key handling. Exit:
   Tutorial lesson 1 and a Drill in English and German are playable at 60 fps, with no audio underruns.
5. **Parity sweep (open-ended).** Walk the TOD parity checklist (docs/TOD-PARITY-PLAN.md): Arcade, Boss,
   VS CPU, Password Entry, credits, all languages. Fix per-browser issues (Safari first). Add IME languages.
6. **Release hygiene.** Size budget (compress wasm with brotli, strip the data), COOP/COEP headers in the
   server config (needed only if threads are on), THIRD_PARTY_NOTICES entry for Emscripten/SDL, an in-page notice that the original data must be
   supplied by the user, and a CI job that builds the wasm target.

Rough total to a playable build: 2-3 weeks of focused work. Phase 2 is the main uncertainty.

## 10. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| Heap limit (wasm32, mobile) | 611 MB data + RGBA8 textures | stream, compress textures, measure early in phase 2 |
| Blocking main loop deep in the code | may call sleep/wait in several places | Asyncify as fallback, then refactor |
| IME languages | browser composition model differs | defer; direct-key languages first |
| Safari audio/WebGL quirks | strictest browser | test from phase 2 on, not at the end |
| Legal exposure from hosting data | Sega owns the assets | bring-your-own-files only; never ship originals |
| IndexedDB quota / eviction | saves could be lost | request `navigator.storage.persist()`, offer export/import of the state folder |
| Hot-patching differences | port has `hook` code paths for Windows | `tod` target already excludes the hook; confirm in phase 1 |

## 11. First concrete steps

1. Install and pin Emscripten (`emsdk`) on the laptop; add `cmake/emscripten.cmake` and a `build-wasm` preset.
2. Add `TOD_WASM` to CMakeLists.txt, gating off the Windows/D3D/hidapi/SDL_GPU targets.
3. Grep for the main loop in `src/port/play/` (the `tod` entry point) and write down its structure.
4. Grep for every writer of settings, scores and profile files, and route them through one `SaveState()`.
5. Build the skeleton and record the measurements (build time, wasm size, startup time) in this file.

## 12. Phase 1 log

- **Toolchain**: Emscripten 7.0.5, installed with emsdk in `~/emsdk` (`source ~/emsdk/emsdk_env.sh`). Build:
  `cmake --preset build-wasm && cmake --build build-wasm` (output in `build-wasm/src/wasm`, git-ignored).
- `TOD_WASM` (CMakeLists.txt) currently builds only `src/wasm/skeleton.cpp`: SDL3 3.4.18 (fetched as usual), a GLES2
  context on the canvas, clear to red, driven by `SDL_MAIN_USE_CALLBACKS` (route A). Result: wasm 736 KB, js 197 KB;
  in Chromium it reports `GL_VERSION OpenGL ES 2.0 (WebGL 1.0 ...)` and `sizeof(void*)=4`, and the page shows the colour.
  `-sUSE_WEBGL2=1` did not yield a WebGL 2 context with SDL's ES 2.0 request: WebGL 1 was given (matters for phase 2).
- **Test in a browser**: serve the directory (`python3 -m http.server -d build-wasm/src/wasm`) and run
  `/usr/bin/chromium --headless=new --no-sandbox --use-angle=swiftshader --enable-unsafe-swiftshader
  --enable-logging=stderr --virtual-time-budget=8000 --screenshot=out.png URL`. Page console lines appear on stderr as
  `CONSOLE`. Use `/usr/bin/chromium`: the `~/.local/bin/chromium` wrapper sends plain URL opens to Firefox.
- **Main loop (answered)**: `src/port/tools/play.cpp` `main()` (line 442) holds one `for (;;)` from line 1496 to about
  2884, sharing many locals, with `plat.Delay(1|2)` waits at lines 2070, 2110, 2315. Route A needs that body turned into
  a state struct plus an iterate function; Done in phase 5 (section 25): `main()` now builds an `iterate` lambda, which the browser calls from `requestAnimationFrame`.
- **Threads (answered)**: only `render/asset_store.cpp:577` (`hardware_concurrency`) runs worker threads under `src/port`.
- **Saves (answered)**: there is no single `SaveState()`, and none is needed. About a dozen writers (`std::ofstream`/`fopen`, some
  with temp file + `rename`: `save_data.cpp`, `typing_profile.cpp`, `typing_drill.cpp`, `typing_dictionary.cpp`, `settings.cpp`,
  `world_modes_menu.cpp`, `world_tod_password.cpp`, `world_tod_menu.cpp`, `world_typing_drill_visuals.cpp`) all write under one
  directory: `install.user`, read by `play.cpp:514-523` (`userFile()`) from the install ini (`game::LoadInstallConfig`, keys
  `game=`, `data=`, `user=`). On Linux that ini is `$XDG_CONFIG_HOME/todi18n/todi18n.ini`, else next to the executable.
  So for wasm: at startup write a `todi18n.ini` into the virtual FS with `game=/data`, `data=/port`, `user=/home/web_user/state`,
  mount IDBFS on `user`, `FS.syncfs(true)` before `main` reads it, then `FS.syncfs(false)` on a timer (about 5 s, it only
  copies files whose mtime changed), on `visibilitychange` and on `pagehide`. The rename-based writes work in MEMFS/IDBFS.
  The debug-only writers (`TOD_*LOG`, `TOD_WORDLOG`) and `shader_cache.h` are not state; leave them.
- **Unit tests under Node (done)**: `cmake --preset build-wasm-node && cmake --build build-wasm-node && (cd build-wasm-node && ctest)`.
  The preset links with `-sNODERAWFS` and uses `node` as the ctest emulator. 28 of 30 tests pass, about 80 s. `net_test` (raw
  sockets) and `bake_translations` (a Python script that runs the tool as a native program) are disabled under `TOD_WASM`.
  This includes the lang/ dictionary, NFC, layout and glyph tests, and `dmath_test` (the fdlibm replay of NETWORK-WASM.md).
- **Surprise**: with the full graph enabled, `tod` (`play.cpp` and everything under it) already compiles and links for wasm
  (5.6 MB, 2 source files fixed: a missing `<cstdlib>`, which libc++ does not pull in). No other compile error. It has no
  loop fix, link flags or data yet, so it does not run; that is phase 2.

## 13. Phase 2 log

- **tod runs in Chromium** (stopgap form): `-sASYNCIFY`, the loop yields to `requestAnimationFrame` once per presented frame
  (`WasmNextFrame()` in `play.cpp`, inside `finishFrame`), arguments come from the page URL (`?args=/data,--renderer,gles2`).
  The title screen ("1998, 12, 18 / PRESS ENTER KEY") renders, and Enter moves on to the next scene with its art.
- **Page shell** `src/wasm/shell.html`: fetches `manifest.json` (a list of `{url, path}`) into the virtual FS before `main`. This is the
  development loader. `tools/wasm/dev_site.sh` (later replaced by `make_site.sh`, section 14) built `build-wasm/site` from a file list
  (48 files the native title needs, found with `strace`), all of `lang/` and `scenes/`. Nothing of the game is embedded in the build output.
  Serve and drive: `python3 -m http.server -d build-wasm/site 8765`, then
  `node tools/wasm/browser_run.mjs "http://localhost:8765/tod.html?args=/data,--renderer,gles2&stats=1" 30 out.png Enter@10`
  (real-time console capture, key presses, screenshot; `--virtual-time-budget` is no use for timing).
- **C++ exceptions are needed**: the first Enter aborted in `__Unwind_RaiseException` (Emscripten disables exceptions by default). Now
  `-fwasm-exceptions` for everything (cmake/emscripten.cmake). Full rebuild of tod: about 75 s on 16 cores.
- **WebGL 1 is enough**: the context reports `npot 0, depth24 0` and the game still draws correctly. The `SDL_GL_GetProcAddress` loader needed
  no change.
- **Measured** (software WebGL, SwiftShader, title screen): the page keeps 60 animation frames per second, heap stays at the initial
  256 MB. Not yet measured: a stage, the game's own frame time, peak heap with a real data set.
- **A stage runs** (`--typing`, English, stage 1: street, three zombies with word tiles, HUD). The files it reads are 60, 48 MB in all
  (recorded in `tools/wasm/dev_files.txt`; data is read lazily, so the virtual FS needs only what a scene opens).
  Measured with `stats=1` (the page logs animation frames, the game's presented frames and the heap every 2 s):
  | GL | animation frames | game presented | heap |
  |---|---|---|---|
  | SwiftShader (software) | about 23 per s | about 23 per s | 256 MB, no growth |
  | hardware (`WASM_GPU=gl node tools/wasm/browser_run.mjs ...`, Intel Arc via ANGLE) | 60 | 60 | 256 MB, no growth |
  So the game keeps 60 fps on a real GPU with the Asyncify form, and the heap did not grow beyond the initial 256 MB over a
  30 s run. Not measured: CPU time per frame (so the headroom on a weaker machine), later stages, a long session.
- **Phase 2 completion** (`ALL=1 tools/wasm/dev_site.sh`: the whole game folder except sound, voice and the `.dec7` debug copy, 1699
  files, about 190 MB, fetched into the virtual FS before `main`):
  | Scene (`--typing`, `--boss N`, `--tutorial 1`, `--drill 1`) | presented/s | CPU in the page per frame |
  |---|---|---|
  | Typing stage 1 | 60 | 3.7-4.1 ms |
  | Boss 1 (Judgment), Boss 10 (boss rush) | 60 | 2.3-2.5 ms |
  | Tutorial, Drill 1 | 60 | 1.2-2.4 ms |
  On this laptop (Intel Arc, Chromium) that leaves a 16.7 ms frame about 75 % idle. The wasm heap stayed at 256 MB with all 190 MB of
  files in the FS (MEMFS keeps file bytes in JS typed arrays, outside the wasm heap, so the browser's total is about 450 MB here).
- **Screenshot comparison** against the laptop's native gles2 build: `--typing --screenshot X --frame N` works in the page too (the
  test driver copies it out of the virtual FS with `READ_FS=/shot.png READ_FS_OUT=out.png`). Frame 300: byte-identical PNG.
  Frame 1500 (the intro cut scene): same world state line (122 draws, 4 sprites), and 0.77 % of the pixels differ (thin rain lines
  and edges, different GPU driver and WebGL 1 against ES 3.2), mean difference 0.6 of 255.
- **Decision** (superseded, see section 25): Asyncify stays for now. The loop costs nothing measurable at 60 fps, so turning `main()` into a state struct (route A)
  is moved to the release hygiene phase, where code size (Asyncify adds to the 5.6 MB wasm) is counted.
- **Phase 2 exit: met.** Open items carried on: the canvas letterboxing in a small window, Safari/Firefox (only Chromium tried).

## 14. Phase 3 log: data import and persistence

What runs (all in `src/wasm/index.html`, no build step for it):

- **Import, once**: "Choose the game folder" (`<input webkitdirectory>`) finds `Tod_e.exe`, takes everything below its folder (not `*.dec7`)
  and writes it into a `setup.js` module (`todi18n-setup`, the installer's tool, built for wasm). That module runs
  `todi18n-setup setup /game`, the same step as the Linux package: it **verifies every file against the pristine manifest** (so a modified
  or incomplete install is refused, and nothing is kept), writes `typing_reference.bank` (byte-identical to the native one, checked under Node)
  and `todi18n.ini` into `$HOME` (`/home/web_user`, the same layout as the .deb).
- **Storage**: the verified files go into IndexedDB database `todi18n-game` (one record per file, batches of about 8 MB). Settings, scores,
  bank and ini live in an IDBFS mount of `/home/web_user`. **IDBFS for the game files did not work**: it writes all 3068 files in one 674 MB
  transaction and Chromium failed that often with `DataError: Failed to write blobs (InvalidBlob)` (about one run in two, and a retry of the same
  transaction kept failing). Small separate batches worked every time. The game files are never written after the import, so the own store costs nothing.
- **Start**: reads the files back into the virtual FS (`/game`), fetches the port's own `lang/` and `scenes/` (lists in `index.json`, eager for now: 27 MB,
  cached by the browser; per-language lazy loading is left for release hygiene), mounts the state, starts `tod.js` with no arguments, so it finds
  everything through the ini. Reload: no picker, straight into the game (60 fps, 2.6 ms CPU per frame).
- **Saves**: `IDBFS.syncfs` on the state mount only, every 5 s, on `visibilitychange` (hidden) and `pagehide`; `navigator.storage.persist()` is requested.
  Tested: a file written into the user data directory survives closing the browser and reopening the same profile. "Remove the imported files" deletes both databases.
- **Bugs found on the way**: Emscripten's default stack is 64 KB and the verify tool has a 64 KB buffer on the stack (it corrupted `ios_base` and died with
  `null function`), now `-sSTACK_SIZE=1048576` for every wasm program. The node test preset had hidden it because it set a bigger stack.
- **Test tools**: `tools/wasm/make_site.sh [--dev]` (replaces `dev_site.sh`; `--dev` adds `manifest.json` from the local `game/` so that
  `/?devimport=1` imports without the picker), `PROFILE=dir` keeps the browser profile between runs of `browser_run.mjs`, `EVAL=expr` prints a page expression.
  The folder-picker's path logic was checked with fake `File` objects (nested install folder, `.dec7` skipped, no `Tod_e.exe` refused);
  the real picker dialog cannot be driven from headless Chromium.
- **Memory**: after an import the page holds the game three times over for a moment (setup module, IndexedDB batch, file bytes). Not measured. At play time
  all 674 MB (sound included) sit in the virtual FS as JS arrays. Sound is not played yet, phase 4.
- Not done in phase 3: zip input, Firefox and Safari (IndexedDB limits differ; Safari may evict), export/import of the state folder, the wasm player's canvas/Fullscreen UI.

## 15. Phase 4 log: audio and input

**Audio**
- **Start button**: after the import (or on a reload) the page shows "Start"; the click starts `tod.js`, so the audio device opens after a user gesture.
  Tested with a real mouse click in headless Chromium under the default autoplay policy: before the click no game and no AudioContext exist;
  after it the context is `running` and produces sound. (`?autostart=1` skips the button for tests.)
- **It works as it is.** `sdl_audio_backend.cpp` needed no change: one physical device, a logical stream per channel, mixed by SDL in a ScriptProcessor
  callback (48 kHz, 1024 frames, about 21 ms per block, so 40-100 ms end to end with the browser's own 40 ms output latency). Title music,
  typing sounds and stage sound play; a page-side meter (`AUDIO_PROBE=1` in `browser_run.mjs`) shows nonzero output, no silent gaps in music.
  SDL's Emscripten backend fixes the buffer size itself (`SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES` is ignored there); a smaller one needs an SDL patch or AudioWorklet (not in SDL 3.4.18).
- **Open problem: stalls at scene changes.** Per 60 s run 5-11 audio callbacks come late, up to 100-170 ms (tutorial, drill, stage). They line up with scene
  loads (the time after a key press that starts a scene, demo to next scene): assets are decoded on the main thread, because `asset_store.cpp` has no worker
  pool without pthreads, and the ScriptProcessor callback runs on that same thread. Audible as a short hiccup in the music at each scene change. The
  fix the plan names is `-pthread` for the asset pool (needs COOP/COEP on the server, which we control), not started.
- The CPU cost of sound itself is not measurable: 3.1 ms per frame in the stage with or without `--audio`.

**Input** (tested by key events through the DevTools protocol)
- **Direct keys work**: typing "be" killed the tile "Be" in stage 1 (`PERFECT 01`); Enter and arrows work in the menus.
- **Text input works**: in Configuration Mode, German editor, the keys ö ü ß x typed through the page arrive as `öüßx`. German QWERTZ keyboard is drawn.
  Language setting `language=de` in the state directory is honoured by the wasm build (the page reads `lang/` and the state).
- **Held keys**: menus sample key state once per frame, so a press shorter than a frame can be lost (the test driver holds keys 120 ms, `KEY_HOLD_MS`).
  Human presses last 50 ms or more; not a problem in practice, but worth remembering for any automated input.
- **Reserved keys**: SDL calls `preventDefault` for F1-F12, Tab, Backspace, Space and the arrows (checked with `window.__keys` in the driver), so the browser does
  not reload on F5 or open its menus on F10. Escape and letters are not prevented (no browser action). Ctrl+W, Ctrl+T, Ctrl+N, Alt+F4 and F11 as fullscreen are the browser's own and cannot be blocked.
- **Not tested**: dead keys and IME composition (needs a real browser with an input method), AltGr combinations, Firefox and Safari, touch.
- Test helpers added to `browser_run.mjs`: `NO_AUTOPLAY`, `CLICK=#sel`, `AUDIO_PROBE`, `KEY_HOLD_MS`, named keys and `key@seconds@code`; the page takes `?env=A=B`
  (sets environment variables such as `TOD_WORDLOG` in the wasm program) and `?args=...`.

## 16. The scene-change stalls: profile, and what it means for pthreads

`cmake -DTOD_WASM_PROFILING=ON` keeps the function names; `CPU_PROFILE=18-26,out.json node tools/wasm/browser_run.mjs ...` records V8's sampling profiler over
a time window (the result loads in Chromium's DevTools, or summarise it with a script). Tutorial lesson 1, Enter at 20 s, a scene change of about 125 ms
on the main thread, in two chunks (two frames):

| Part | ms | Note |
|---|---|---|
| `AssetStore::File`: reading the file with `std::istreambuf_iterator` | about 50 | one character at a time through the stream buffer. **Fixed** (`game::ReadRest`, one `read()`); about 10 ms now, and faster natively too |
| `ResolvedTexture`: palette to RGBA decode of the game's textures | 18-22 | CPU only, could run in a worker |
| `Gles2Device::CreateTexture` self time: `BuildTextureMips` on the CPU | 17 | CPU only (the `glTexImage2D` calls themselves are small) |
| `DecompressPrsSafe` | 6 | CPU only |
| the rest of `BuildMeshes` / `SetScene` | small | |

After the read fix the audio gaps at the scene change went from 133 + 146 ms to 71 + 92 ms.

**The existing worker pool does not cover this.** `AssetStore::WorkerLoop` only decodes the optional asset-pack PNG overrides (`LoadOverride`); the game's own
textures are decoded on the calling thread in `ResolvedTexture`, and the mip chain is built in `CreateTexture`. So switching on `-pthread` alone changes nothing.
Moving the decode and the mips to workers needs a prefetch stage that knows which texture files the next scene will use, which is new code in the renderer
shared with the native builds (and `AssetStore` is not thread-safe outside the override queue). GL calls stay on the main thread in any case.

## 17. Prefetch design (pthreads for asset loading)

Status: design only, nothing built. Facts checked for it:

- **Asyncify and pthreads can be combined**: a test program with `-pthread -sASYNCIFY=1`, a `std::thread` and `emscripten_sleep` links and runs (Emscripten 7.0.5, under
  Node). Not yet tried with the real program, SDL3 and the browser. This is the first thing to verify in step 1 below.
- **There is already a prefetch mechanism, but it is for the asset pack only.** `play.cpp` calls `AssetStore::PrefetchFile / PrefetchPolFile / PrefetchTexFile` when the
  game asks for a texture or pol file (`WorldHud::texFiles`, `polFileLoads`, the section objects of a stage) and for two predicted cases: the title's files during the boot
  logos, and stage 1 while the mode select is open. Workers decode the pack's PNG overrides (`LoadOverride`), `DrainPrefetched(4)` hands four per frame to
  `ModelRenderer::WarmTexture` (GPU upload). All of it is switched off without a pack (`AssetDirSet()`).
- **The game's own textures have no prefetch**: `Decode()` (`File()`, palette, `DecodeTexels`, `TexelsToRgba`) and `BuildTextureMips` in `CreateTexture` run on the main thread at first use.
- **The native build hitches in the same places.** `TOD_PLAY_TIMING=1` on the laptop, tutorial: `slow frame` 44, 34, 92, 53, 45, 39, 81, 57 ms, each with 28-118 GPU textures created in that one frame
  ("gpu textures +79"). So this is not wasm-only, and a fix helps every build.
- **The lead time is the problem.** At most transitions the game's load request and the first draw of those textures are in the same frame (`pol load frame 1556 ...` followed by `slow frame 1556`).
  A prefetch that starts at the request has nothing to overlap with. It only helps where the next scene is known earlier (boot, mode select; the code already does this for the pack).

### What could be done, in order of what it buys

1. **Parallel decode on request (main thread waits).** A worker task per texture file (not per texture: one read, all its textures, and their mips), started at the request; the main
   thread takes whatever is ready and waits for the rest. With four workers the 45 ms of decode and mips becomes roughly 12-15 ms plus a wait; no scene knowledge needed. Does not remove the
   stall, shortens it by about three. Also helps native.
2. **Predicted prefetch, lead time of seconds.** Extend what the code does for stage 1 to the other transitions whose next scene is fixed: tutorial lesson to lesson, stage to stage (the order is
   in the tables), drill to its result, menu to mode. The lists come from the same tables the game reads at load. Removes the stall for those transitions on wasm and native.
3. **Upload pacing.** GPU texture creation is the part that must stay on the main thread: spread it over frames with the existing `DrainPrefetched(n)` (4 per frame), so that ~80 textures take 20
   frames, with the scene shown as soon as what it needs first is there. Needs a rule for a draw whose texture is not ready (wait, or a 1x1 stand-in for one frame).
4. **Audio independent of the main thread** (a different fix for the same symptom). Whatever shortens the loads, any stall on the main thread stops the ScriptProcessor that mixes the sound.
   With pthreads available, mixing could move to an AudioWorklet (`-sAUDIO_WORKLET`, shared memory): the game thread then only writes PCM and commands into a ring buffer. That needs a wasm
   backend of its own (our mixing is SDL streams now: per-channel gain, loop regions, resampling 44.1 to 48 kHz), a real piece of work, but it makes sound immune to both scene loads and
   slow frames, which decoding faster cannot.

### Thread-safety rules for 1 and 2 (what a worker may touch)

- Workers call only new *pure* functions: `ReadAndDecompress(path)` (no `files_` cache write), `DecodeOriginal(TexRef, const bytes&)` (returns a new `RgbaImage`), `BuildTextureMips(img, weighted)`.
- Read-only from workers: `exe_`, `banks_`, `typing_`, `byFile_`, `dir_`. They are written in `Open()` / `LoadTypingReference()` only; `ClearCache()` stops the workers first (it already does).
- Results go to workers' own `RgbaImage` (with the mip levels attached), published under `mu_` into `ready_`. `textures_`, `files_`, `normalRoughness_`, `generated_` stay main-thread only, as now.
- To check before starting: statics or scratch buffers in `DecodeTexels` / `TexelsToRgba` (`src/game/texture.cpp`: a grep for `static` finds none at file scope, but the functions are not read through yet).
- Mips: `alphaWeighted` is chosen by the mesh (`m.translucent`), after the prefetch. It only changes the result for textures with non-opaque pixels, so the worker builds the unweighted chain and,
  for a texture that has any alpha below 255, the weighted one too; an all-opaque texture needs one.
- wasm: a worker's file read goes through the main thread's virtual FS, which answers once per frame. Read the file on the main thread at request time (about 1 ms per file after the
  `ReadRest` fix) and hand the bytes to the worker.

### Proposed order

1. Threads build: `-pthread` for all wasm targets, `-sPTHREAD_POOL_SIZE`, COOP/COEP headers in the dev server, `?` check that `tod` still runs and that 60 fps holds. Gate: Asyncify + SDL3 + pthreads works in Chromium.
2. Step 1 above (parallel per-file decode with mips, for the game's own textures too), measured with the scene-change profile and the audio gap list. Gate: stall per scene change, audio late blocks.
3. Step 2 (predicted lists) for the tutorial and stage transitions, guided by `TOD_PLAY_TIMING` on the laptop.
4. Decide on 4 (AudioWorklet) from the numbers after step 3: if late blocks are gone, leave it.

Open decision: whether to do 4 earlier, because it is the only option that makes the audio safe whatever the main thread does.

## 18. Prefetch step 1 built and measured

Built (design step 1, section 17): the prefetch workers now also decode **the game's own textures**, and build their mip chains.

- `AssetStore::DecodeOriginal` (pure, const) is the old `Decode` body; `PrefetchTexName` reads and decompresses the texture file on the calling thread (`File()`), queues one job per texture
  with a pointer to those bytes, and a worker does `LoadOverride` (pack) or `DecodeOriginal`, then `PrecomputeMips` (plain chain always, alpha-weighted one only for a texture with a non-opaque pixel).
  `RgbaImage::mips` carries the chains (a copy of an image starts without them, because `RecolorBlood` edits a copy's pixels); the GLES2, SDL_GPU and D3D11 uploads take them through
  `TextureMipsFor` and build only what is missing. `DrainPrefetched` still warms only the pack's pictures, not the game's own (those would upload textures that are never drawn).
  The pack-only guards in `play.cpp` and `PrefetchFile / PrefetchPolFile / PrefetchTexFile` are gone. `TOD_NO_PREFETCH=1` switches it off for A/B runs; the `TOD_PLAY_TIMING` line now counts
  mip chains taken from a worker and built on the spot.
- **Thread safety**: checked, not assumed. Reading `src/game/texture.cpp` and `palette_bank.cpp`: no statics, only const reads of the exe image. A ThreadSanitizer build of the native `tod`
  (`build-tsan`, 60 s of the tutorial) found **one real race**, now fixed: `AssetDir()` initialised its cache with a plain `static bool` and the workers call it (`LoadOverride`), as the main thread does.
  The other 26 reports are inside Mesa's driver threads, SDL's signal handler and teardown; none involves the asset code.
- **Output unchanged**: `--typing --screenshot --frame 1500` is byte-identical with and without the prefetch, and identical to the pre-change capture. 31 of 31 native tests pass. The SDL_GPU
  backend compiles; the D3D11 edit is the same three lines and has **not been compiled** (no Windows build here).

Measured:

| | without | with prefetch |
|---|---|---|
| native, tutorial, worst slow frames (TOD_PLAY_TIMING) | 114, 64, 66, 59 ms | 54, 40, 44, 31 ms (and two of the 36-48 ms ones gone) |
| wasm, audio blocks late at the Enter scene change (3 runs each) | [85,79] [79,82] [38,72,74] | [37,89,43] [96,47] [100,85] |

So **native improves a lot, wasm does not (yet)**. In the wasm profile the main thread still spends, at the scene change: about 13 ms in `DecompressPrsSafe` (the file is decompressed at the request,
on the main thread), 5 ms in `texImage2D`, and then waits for the workers for most of the rest; the decode and the mips are no longer on it (3 chains built on the spot instead of ~190).
What is left is the critical path: decompress, then decode in parallel, then upload; with no lead time (the request and the first draw are in the same frame) the main thread waits for all of it.

Next steps, by what the numbers say: (a) the PRS decompression into the worker (the main thread would only read the raw bytes), (b) predicted lists with real lead time (design step 2), and
(c) the audio on its own thread (design step 4), because after (a) and (b) any remaining main-thread work still stops the sound.

## 19. Prefetch step 2: decompression on the workers, prefetched data survives the scene change

Built:

- **(a) Decompression on the workers.** The main thread only reads the raw bytes (`ReadRaw`); a per-file `FileState` (raw bytes, `std::once_flag`, decompressed bytes) is shared with the jobs,
  and whoever needs the file first (a worker, or the main thread decoding a texture it took back from the queue) decompresses it once. `Decode()` uses the state directly, so there is no second copy.
  Screenshot at frame 1500 byte-identical with and without the prefetch; 31 of 31 native tests pass.
- **Prefetched data survives a scene change.** `AssetStore::ClearCache()` (called on every scene change) used to stop and join the workers and throw away everything decoded, so the prefetch
  started during the mode select for stage 1 was discarded at the very change it was meant to help. It now leaves the workers running and keeps what was prefetched and not yet taken for one
  scene change (`carriedReady_`, `carriedFiles_`), dropping it at the next one. Only the main-thread caches (`textures_`, `files_`, ...) are cleared as before.

Measured (wasm, tutorial, `TOD_PLAY_TIMING`, 3 runs, late audio blocks): 6, 9, 10 late blocks in 36 s, worst 152 ms; at the Enter scene changes 83/67, 97, 56/37 ms: **no improvement over step 1**.
The slow-frame log says why: decode is no longer the cost (0 inline decodes, 341-476 of ~500 mip chains precomputed); the 134 ms frame is `gpu textures +118`, 118 textures **uploaded to the GPU
in one frame** (and ~30 ms frames with `texImage2D` on the main thread). That upload has to happen on the main thread, after the scene change has cleared the renderer's GPU textures.

So the remaining cost is the GPU upload, and predicted lists with lead time (design step 2b, a learned plan per scene) would not shorten it: what is decoded ahead is still uploaded in the
frame of the change. Not built, on purpose. What would help, by size of change:

1. Upload pacing (design option 3): spread uploads over frames, drawing with a placeholder or skipping draws for textures not yet uploaded (visible pop-in, has to be looked at).
2. Keep the renderer's GPU textures across a scene change when the same texture is used again (the renderer's cache is cleared together with the assets' because it holds pointers into them).
3. The audio on its own thread (AudioWorklet, design option 4): immune to any main-thread work; the only fix that does not depend on the above.

## 20. Upload pacing (GLES2 device)

`GpuDevice::CreateTextureDeferred` (default: `CreateTexture`); the GLES2 device, when `TOD_UPLOAD_BUDGET_MS` > 0 (default 4 ms on wasm, 0 = off elsewhere), only records the image and uploads
at the first draw that uses the handle, as many per frame as fit in the budget (always at least one). Draws whose texture is still pending are skipped for that frame (pop-in of textures,
not of models). Only the model textures built in `BuildMeshes` are deferred (the AssetStore owns their images until after the renderer's `ClearCache`); sprites and the warmed pack pictures
upload at once. Headless (own hidden window) devices never defer, so screenshots are byte-identical (checked, frame 1500); 31 of 31 native tests pass.

Measured (wasm, tutorial, late audio blocks, 3 runs): Enter@20: 83/67, 84/67... before; **56/52, 65/49, 60/60 ms** after; the automatic change at 28.8 s: 97 -> 64-76 ms; Enter@30: 56/37 -> 56/45.
A modest gain, not a fix. A CPU profile of the scene change afterwards shows what is left on the main thread in the 2 s window: `DecodeOriginal` 30 ms and `DecompressPrsSafe` 13 ms (textures
of files requested in that very frame: no lead time, so the main thread does the work itself), `DrawGame` 36 ms, `memory.grow` views 10 ms, `SetScene` 9 ms. The next step is therefore the predicted
lists with lead time (design step 2b) after all, and then the AudioWorklet for whatever stays.

## 21. Predicted prefetch: the learned plan (built, no measurable gain yet)

`src/port/render/prefetch_plan.{h,cpp}` (pure, unit-tested by `tests/prefetch_plan_test.cpp`): per scene the texture files it asked for in its first 240 frames, and per scene the
successors seen (count). A scene is `(game mode, chapter, which texture files are loaded)` hashed, so that a lesson page or a stage section counts as a scene, not only a mode change.
On entering a scene, the early files of its (at most two) successors seen at least twice are prefetched on the workers, minus the scene's own. `AssetStore::TakeRequestedTexFiles()` is the log of
what the game asked for (predictions are not logged). The plan is saved next to the save file (`<save>.prefetch`, text, rewritten at a scene change when it learned something) and loaded
at start; headless screenshot runs and `TOD_NO_PREFETCH` do not use it. It works mechanically: in the tutorial, after two runs the log shows 16/10/1 files predicted at the transitions.

Measured (wasm, tutorial, 5 consecutive runs with the plan learned from run 2 on): late audio blocks at 20.1 s 65-86 ms, 28.8 s 74-82 ms, 30.1 s 50-63 ms; **no change** from section 20.
A CPU profile of the 28.8 s change still shows on the main thread `DecompressPrsSafe` 17 ms, `DecodeOriginal` 14 ms, `BuildTextureMips` 12 ms, so not everything the change needs is ready.
Suspects, not yet checked: (1) pol files are still read and decompressed on the main thread (`LoadPolFile` -> `File("pol/...")`) and are not covered by the plan at all; (2) `TakePrefetched`
takes a queued job back and decodes it on the main thread when a worker has not started it, and the queue is long (1000+ jobs at a scene change), so a request for a file late in the queue is
decoded by the main thread; (3) the plan only knows texture files, not which of them the next scene draws first. The next thing to do is to count, per scene change, how many textures
were taken from the queue vs. were ready vs. were not prefetched at all, before changing anything else. The AudioWorklet remains the only fix that does not depend on any of this.

## 22. Where a scene change's main-thread time goes (measurement)

`AssetStore::takeStats` counts how each texture the main thread asked for was served, and `TOD_PLAY_TIMING=1` prints the deltas at every scene change (`take stats before the change`).
Tutorial, wasm, plan learned. Per scene (the numbers cover the scene that just ended):

| | ready from workers | waited for a worker | stolen (still queued, decoded on main) | never prefetched | main-thread `Decode` total |
|---|---|---|---|---|---|
| first scene change (554 textures) | 554 | 0 | 0-3 | 0 | 3-5 ms |
| second (title/menu screens) | 1 | 0 | 137-163 | 163 (before the fix below) | 25-32 ms |
| third / fourth | 140-193 | 0-18 (<= 7 ms) | 0-95 | 0-78 | 0-30 ms |

Findings: (1) **Waiting for workers is not the cost** (<= 7 ms in a scene). (2) **Pol files are not the cost here** (0 pol files loaded on the main thread in these scenes; suspect 1 of section 21 is refuted for
this scenario). (3) Textures never prefetched (163 in the screens scene: bitmaps of a screen the game loads without a load event) are now prefetched by file at the first miss (and recorded
for the plan), which turned "missed" into "stolen": they sit in a queue of hundreds of jobs behind the rest, so the main thread takes them back. The queue is FIFO; a request from the main thread does not
jump it. (4) **All of main-thread decoding in a scene change adds up to 25-32 ms at worst**, against frames of 45-60 ms and audio gaps of 55-90 ms: decoding is about half of the worst one and nothing in the
others; the rest is spread over `DrawGame` (10-25 ms), mips built on the main thread for stolen jobs (`BuildTextureMips` ~12 ms), paced uploads (`texImage2D`, Gles2Device::Run), `SetScene`, `MakeSpriteDraws`.
Late blocks after the change: 20 s 54-90 ms, 28.8 s 57-73 ms, 30 s 42-62 ms: unchanged within the noise.

So there is no single remaining cause to remove; the scene change is a sum of 10-25 ms items, each one worth a separate and small gain. The one fix that does not depend on any of them is
the audio on its own thread (AudioWorklet, design option 4).

## 23. Audio in an AudioWorklet (design option 4, built)

`src/port/audio/worklet_audio_backend.cpp` (wasm only; `CreateSdlAudio()` returns it, `TOD_SDL_AUDIO=1` (page `env=`) gives the old SDL ScriptProcessor path for comparison).
The mixer is a plain-JS `AudioWorkletProcessor` (a string in the C++ file, loaded from a Blob), so no `-sAUDIO_WORKLET` / Wasm Workers are needed and nothing changes in the link. The game
thread sends commands with `postMessage` (open: a copy of the PCM bytes, transferred; duplicate, release, play, pause, stop, gain, loop region); the worklet mixes every playing channel in
float with linear resampling from the file's rate to the context's (44.1 kHz, as the SDL device was opened) and loops/ends exactly as `sdl_audio_backend.cpp` does (prefix once, then the region;
rewind on Play, resume after Pause). A one-shot that ends writes the sequence number of its start into a `SharedArrayBuffer`, which `IsPlaying()` reads (so it is correct between the
command and the worklet seeing it). A stall on the page's main thread now only delays the *sending* of commands; what is playing, the music above all, goes on.

Checked:
- `node tests/wasm/worklet_mixer_test.mjs`: the processor run against a mocked worklet scope: gain, one-shot end and its report, loop region with prefix, pause/resume/stop positions, 22.05 kHz
  stereo 8-bit resampling and channel separation, duplicate sharing the data. Passes.
- In Chromium (tutorial): the mixer reports its own peak/silence (`Module.todAudio.stats`: peak, `maxZeroRun` = longest run of silent 128-frame quanta while something was playing). With 130 ms
  scene-change frames and with **500 ms busy-loops on the main thread at 8 s and 14 s (`STALL=8,500;14,500` in `browser_run.mjs`) `maxZeroRun` stays 0**; the peak (0.04 in 38 s with the Enters)
  equals the SDL path's. With SDL the same stalls gave 500 ms gaps (late blocks 506, 524 ms).
- The old `AUDIO_PROBE` tap (a ScriptProcessor on the main thread) cannot see a worklet's output (it reports silence); use `Module.todAudio.stats` for the worklet path.

Not checked: by ear in a real browser (headless Chromium has no sound device), Firefox and Safari (AudioWorklet and `SharedArrayBuffer` are there, but not tried), the XAudio-style gain
settings (`SetGain` is forwarded, not listened to), key-to-sound latency (the worklet's quantum is 128 frames; the context's `latencyHint` is `interactive`), and one run in which the mixer
reported `open 0` for the whole 20 s (the channels were never opened; 9 runs since, with and without stalls, all fine; not reproduced, cause not found).

## 24. Parity sweep, first pass, and release hygiene started

- **Modes that start without an abort or exception in wasm** (18 s each, headless Chromium, hardware GL): `--vscpu 1` (intro movie with "Press the Enter key to skip"), `--password`,
  `--rankings`, `--boss 10`, `--drill 13`, `--tutorial 5` (Free Words Training page), `--vscpu-select`, `--network` (the menu draws; there are no sockets in a browser, see NETWORK-WASM.md).
  Only looked at the captures of three of them; a real walk through each mode (keys, results screens, saving) against the parity checklist is still to do, and German/other languages
  are not yet run in the drill on wasm (the phase 4 exit criterion lists it).
- **Size**: `tod.wasm` 8.75 MB (2.78 MB gzip), `tod.js` 0.29 MB, `setup.wasm` 0.6 MB. `lang/` and `scenes/` are fetched as they are (27 MB, not compressed by the page). The original
  data (674 MB) is never part of the site. A server that serves `.wasm` with brotli or gzip brings the first visit to about 3.5 MB plus the language files.
- **CI**: `.github/workflows/wasm.yml` (new, **not run yet**: it takes effect only when pushed): emsdk 7.0.5, `build-wasm` preset, `make_site.sh`, the Node unit tests (`build-wasm-node`),
  the mixer test, sizes in the log, and the site as a workflow artifact. Nothing is published. It uses `actions/setup-node@v4` by tag, where the release workflow pins actions by SHA:
  pin it before pushing.
- **THIRD_PARTY_NOTICES.txt**: entry for Emscripten's runtime and system libraries (MIT; musl MIT; libc++ Apache-2.0 with LLVM exceptions).
- Still open for hygiene: COOP/COEP headers in the real server's configuration (the page needs `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`
  for the pthreads and the worklet's `SharedArrayBuffer`; `tools/wasm/serve.py` sets them for development), the in-page notice that the original data must be supplied by the user,
  per-language lazy loading of `lang/`, zip input, export/import of the state folder.

## 25. Asyncify removed

`tod` no longer links with `-sASYNCIFY`. Two things needed it:

- **The main loop.** The body of `main()`'s `for (;;)` in `play.cpp` is now a lambda `iterate` (returns -1 to go on, else the exit code). Native builds call it in a loop; the browser
  build passes it to `emscripten_set_main_loop_arg(..., fps 0, simulate_infinite_loop 1)`, so it runs once per animation frame. The waits (`plat.Delay` in the retry paths) became `Idle()`,
  which does nothing in the browser (the next frame is the wait). `main`'s locals stay valid for `iterate` because the unwind that leaves `main` keeps its stack frame, **but** with
  `-fwasm-exceptions` that unwind runs the destructors of `main`'s locals (tried in a small test program: the destructor ran at once). So `play.cpp` is compiled with `-fno-exceptions` for
  the browser build (`src/port/CMakeLists.txt`); it has no `try`/`catch`, and exceptions thrown by the code it calls still propagate and end the program as before. Keep it that way:
  a `try` in `play.cpp` would not compile, and moving the loop into a function with destructors of its own would run them at the unwind.
- **Audio start.** `TodAudioInit` was an `EM_ASYNC_JS` that awaited `audioWorklet.addModule`. It is now synchronous: the module loads in the background and the messages posted until the node
  exists are queued (`Module.todAudio.post`).

The page's `stats=1` counters (`Module.presented`, `Module.busyMs`) are kept by `WasmFrameBegin` / `WasmFramePresented`. Result: `tod.wasm` 8.17 MB -> 5.82 MB (the build before this change,
with Asyncify, against the same tree without it). Chromium with hardware GL, `--typing` stage 1: 60 animation frames/s, 60 presented/s, 2.7 ms CPU per frame, heap 256 MB, the stage draws.
Not rechecked: the other modes of section 24, the network panel (NETWORK-WASM.md), and audio by ear. `webrtc_transport_test` no longer uses Asyncify either: it is a state machine stepped by `emscripten_set_main_loop_arg` (timer ticks of about 1 ms), and the page's signalling promises report through `Module.swapResult`; it passes in headless Chromium as before (`offer+answer codes`, reliable, datagrams, 300 lock-step frames, close). No Asyncify is left in the tree.

## 26. Translated voice lines in the browser

The generated voice lines (`game/voice/<lang>/`, docs/VOICE-TRANSLATION.md; not in git, not original game data) are published with the site. `tools/wasm/make_site.sh` copies each
language folder of `VOICE_DIR` (default `game/voice`) to `voice/<lang>/` and writes a `voice/<lang>/index.json`. The page (`fetchVoice` in `index.html`) reads `language=` from the
state folder's `*.typing.ini` at start and every 2 s, and the first time a language other than English shows up it fetches that folder into `/lang/<lang>/voice/`, six files at a time in
the background (the fallback path `TypingVoiceOverride` already searches, so no ini change). Choosing German in the game therefore gets its voices a few seconds later, and a saved German
setting gets them at start. Other languages are not downloaded. German: 256 files, 49 MB (Cloudflare's asset limits are 20,000 files and 25 MiB per file; the largest is 1.4 MB).
Checked in Chromium: with `language=de` saved, 256 files are in `/lang/de/voice/org` after 25 s. Not checked: that a lesson plays them (by ear or in a log), Firefox, the time to fetch 49 MB
from Cloudflare on a slow connection (the tutorial can start before all files are there and then plays the English recording for a line whose file is still missing).


## 27. Keyboard layout detection in the browser

SDL's key table is US in a browser, so `Platform::KeyboardLayoutFamily()` (the game's "auto-detected" layout) could not see a German or French keyboard: Y and Z were typed wrong until the
layout was chosen in Keyboard Setup. The page now sets `Module.todLayout` (an xkb-style name) and `platform_sdl.cpp` reads it under Emscripten (`TOD_KEY_LAYOUT` still wins, and the
layout chosen in Keyboard Setup wins over the detected one as before). `detectLayout()` in `index.html`: (1) the Keyboard Layout Map (`navigator.keyboard.getLayoutMap()`, Chromium only), with
the same tests as the native code (Y giving z and ü/ö keys: de; Q/W giving a/z: fr; è/ò: it; ñ, ç: es/latam/pt/ptbr; Cyrillic Q: ru; ...); (2) without it (Firefox, Safari) the first entry of
`navigator.languages`, which is the browser's Accept-Language list (a guess: the browser's language is not the keyboard's); (3) the first keys typed correct either
(`layoutSniff`: Y giving z means QWERTZ, Q giving a means AZERTY, and the reverse undoes a wrong guess). Checked: the fallback table for `en-US`, `de-DE`, `es-MX`, and that the game
runs with the new code; not checked with a real German keyboard.
