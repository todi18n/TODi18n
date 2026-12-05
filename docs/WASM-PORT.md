# Porting the `tod` build to WebAssembly

Status: plan, 2026-12-02. Nothing has been built yet. Everything marked **(verify)** is an assumption to check
in the phase named next to it. Facts about the code come from reading CMakeLists.txt, src/port/CMakeLists.txt and
docs/RASPBERRY-PI-1-PORT.md.

## 1. Verdict

Feasible, and cheaper than the Pi 1 port, because the hard part (a GLES2 renderer) already exists.

| Area | Verdict |
|---|---|
| Platform layer | **Easy.** SDL3 has an Emscripten backend. The port already uses SDL3 for window, events, audio and clock. |
| Graphics | **Mostly done.** `--renderer gles2` (src/port/render/gles2_device.cpp) maps to WebGL2 through Emscripten's GLES2 layer. Work: replace the `SDL_GL_GetProcAddress` loader, check the extension strings. |
| CPU | **Fine.** The Pi 1 is 14-57x slower than the laptop, and wasm runs at roughly 0.5-0.8x native. |
| Pointers | **Good.** The build is already 32-bit clean (`HOTD2_ALLOW_64BIT` is OFF by default), which matches wasm32. |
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
- New option `HOTD2_WASM` that: forces `HOTD2_SDL_GPU=OFF`, turns off every Windows/D3D/DLSS/FSR/hidapi/Wii/Sinden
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

1. **Skeleton (1-2 days).** `HOTD2_WASM` option, Emscripten toolchain file, build only a tiny executable that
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
2. Add `HOTD2_WASM` to CMakeLists.txt, gating off the Windows/D3D/hidapi/SDL_GPU targets.
3. Grep for the main loop in `src/port/play/` (the `tod` entry point) and write down its structure.
4. Grep for every writer of settings, scores and profile files, and route them through one `SaveState()`.
5. Build the skeleton and record the measurements (build time, wasm size, startup time) in this file.
