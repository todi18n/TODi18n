# Porting HOTD2RE to a Raspberry Pi 1

Status: plan, 2026-11-04, updated the same day with measurements on a real Pi 1. **Phase 1 done the same day: the GLES2 renderer (`--renderer gles2`) exists and matches the Vulkan renderer on the laptop (section 4.1a). First real Pi 1 run: correct but too slow (section 4.6); next step is a measurement on a Pi 3.** Nothing in here has been built for
ARM yet except a CPU benchmark. Numbers marked **(measured)** come from the Linux x86-64 build on the development
laptop or from the Pi 1 (`ssh pi1`); everything marked **(estimate)** or **(verify)** is exactly that.

**Rule for this project: nothing is ever compiled on the Pi.** Everything is cross-compiled on the laptop (section 4.2);
the Pi only receives finished binaries and data.

## 1. Verdict

A Pi 1 can plausibly run the game, in particular the Typing of the Dead mode at 640x480, **but only with a new
OpenGL ES 2.0 renderer**. Nothing else is a blocker, but several things are tight:

| Area | Verdict |
|---|---|
| Graphics | **Blocker, solvable.** The Pi 1 GPU (VideoCore IV) has no Vulkan driver, and SDL_GPU has no OpenGL ES backend. The game's `GpuDevice` interface is small enough to add a GLES2 implementation. This is the main work item. |
| CPU | **Tight.** ARM1176 at 700 MHz, ARMv6, no NEON, one core. The game logic runs at a fixed 60 Hz and does model skinning and sorting on the CPU. **Measured** on the real Pi 1: 14-57x slower than the laptop on game-like kernels (section 4.2). Estimated 8-17 ms of compute per frame against a 16.7 ms budget, before driver overhead; needs a real in-game measurement. |
| Memory | **Tight but fixable.** 256 or 512 MB shared with the GPU. Textures are decoded to RGBA8 and background music is loaded whole; both need changes. |
| Audio | Works with SDL, but the one-device-per-channel design should be replaced by a single mixer stream. |
| ISA / build | Fine in principle (the code is already built for 32-bit Windows). Needs an ARMv6 toolchain/sysroot; Debian's armhf is ARMv7 and will not run. |

Everything done for the Linux x86-64 build carries over: case-insensitive game paths, the Typing `SYSTEM` keyboard
type, `--typing-home`, and the GCC portability fixes.

## 2. Hardware facts

| | Pi 1 Model B | Pi 3 B+ (pi3) | Pi 4 / Pi 5 |
|---|---|---|---|
| CPU | ARM1176JZF-S, ARMv6, 700 MHz, VFPv2, no NEON | Cortex-A53 x4, 1.4 GHz | Cortex-A72 / A76 |
| RAM | 256 / 512 MB (shared with GPU) | 1 GB | 1-8 GB |
| GPU | VideoCore IV | VideoCore IV | VideoCore VI / VII |
| APIs | OpenGL ES 2.0 (Mesa `vc4`; desktop GL 2.1 emulated) | same | OpenGL ES 3.1 and **Vulkan 1.2+** (`v3dv`) |
| OS arch | 32-bit ARMv6 only (Raspberry Pi OS 32-bit) | 32 or 64-bit | 64-bit |

**Measured on the todi18n Pi 1** (Model B Rev 2, Raspbian 13 trixie, kernel 6.18.50+rpt-rpi-v6):
- CPU `ARMv6-compatible rev 7`, features `vfp edsp java tls` (no NEON), 700 MHz, governor `ondemand`, 40 degC idle.
- RAM 426 MB visible (of 512 MB), about 300 MB available when idle; 436 MB compressed swap (zram).
- **256 MB CMA** (contiguous memory the kernel hands to the GPU/DRM), shared dynamically with the page cache, so the
  GPU is not limited to a small fixed slice. `vc4-kms-v3d` is enabled and `/dev/dri/card0` + `renderD128` exist.
- SD card 15 GB with 12 GB free; game data (611 MB) fits easily.
- Userland is **Raspbian ARMv6**: gcc 14 (`armv6+fp`, hard-float), make, python3, gdb present; no cmake/git/perf, and
  **no Mesa, EGL, GLES or GBM packages installed** (only libdrm and ALSA). Installing needs sudo (password required).
- Packages available from its repositories: Mesa 26.2.2 (`mesa-libgallium`, `libgl1-mesa-dri`), `libgles2`,
  `libegl1`, `libgbm1`, SDL 3.2.10, cmake 3.31, git, ninja. The project pins SDL 3.4.18; it is built from source
  by CMake, so the distro version is not needed.

Consequences:
- **Pi 4 / Pi 5**: the existing Vulkan + SPIR-V path should work with only an aarch64 build. Cheap to try, and
  independent of this document's main work.
- **Pi 3 B+**: same GPU as the Pi 1, so it is the right *development* target for the GLES2 renderer (more RAM,
  4x faster CPU, aarch64 or armhf). `pi3` is one, but it runs services; use a spare SD card.
- **Pi 1**: the final target; only meaningful once the renderer works on a Pi 3.

## 3. What exists today

On branch `linux-port` (`dasrapboard/hotd2-re`):
- GCC-clean Linux x86-64 build of `play`; SDL3 with X11/Wayland/Pulse.
- SDL_GPU renderer on Vulkan with SPIR-V for the six base shaders (model, sprite, present).
  Optional effects (SMAA, FSR, TAA, AO, shadow maps, scene effects) are reported unavailable on Linux.
- Verified: title, HOTD2 gameplay and Typing of the Dead render correctly; audio, keyboard and fullscreen work.

Measured on the laptop **(measured)**, Typing mode, headless, 2,600 game frames:

| | |
|---|---|
| Wall time | 1.2 s (unpaced; includes process start and asset loading) |
| CPU | 0.5 s user + 0.7 s system |
| Peak RSS | 294 MB (64-bit, no audio loaded) |
| Draws per frame in gameplay | roughly 130-240 |

Game data on disk: textures 70 MB, models 80 MB, motions 4.8 MB, SE 31 MB, voices 68 MB, **music 270 MB
(38 files, up to 15 MB each)**, `typing_reference.bank` 86 MB.

## 4. Work items

### 4.1 OpenGL ES 2.0 renderer (the main item)

Add `render/gles2_device.cpp` implementing `GpuDevice` (`render/gpu_device.h`), next to `d3d11_device.cpp` and
`sdl_gpu_device.cpp`. Platform glue creates it for `--renderer gles2`.

The interface the game needs (from `notes/agents/platform.md`): `CreateTexture`, `SetStatic/Dynamic/SpriteVertices`,
`BeginFrame`, `Submit(GpuDrawList)`, `EndFrame`, `ReadPixels`. Two fixed pipelines: Model (triangle list of
`game::ModelVertex`) and Sprite (4-vertex strip of `game::TLVertex`), with a D3D7-style `GpuState` (blend factors,
compare function, z-write, point/linear, address modes).

Details that need deciding or care:
1. **Shaders in GLSL ES 1.00, written by hand.** DXC/SPIR-V is not usable (no Vulkan). **Answered by reading
   `kModelShaderHlsl`: lighting is done in the *vertex* shader.** It computes ambient + one directional diffuse light,
   Blinn specular (`pow`) and a loop over up to N point/spot lights, and passes the result as `lit` / `spec`
   interpolants; the pixel shader mostly multiplies by the texture. That suits VideoCore IV (light fragment work), but
   the light loop needs a *constant* maximum count in GLSL ES 1.00 (guard with `if (k < count)`), and specular
   `pow` per vertex is the expensive part to measure. The other HLSL features (material maps, raster shadow,
   `MaterialNormal` with `ddx/ddy`) are the optional paths that stay off.
2. **Render straight to the window**, not to an offscreen colour + D32 target. Use the default framebuffer at 640x480
   (or 800x600) and let the KMS scaler fill the display. Drop the present/blit pass.
3. **Depth.** GLES2 has 16-bit depth by default (24-bit with `OES_depth24`); depth *textures* are not guaranteed.
   The SDL_GPU backend uses reversed depth (`ReversedDepthCompare`); copy that convention, or use normal depth and flip
   the compare functions. Test for z-fighting on the stage geometry.
4. **Textures.** **Answered:** the textures are Dreamcast PowerVR formats. `PixelFormat` is `Argb1555`, `Rgb565`,
   `Argb4444` or `Yuv422`; the layouts are twiddled, VQ, 4-bit paletted twiddled (16 entries) and rectangular
   (`game/texture.h`). `DecodeTexels` already produces `uint16_t` texels, and `AssetStore::Decode` then expands them to
   RGBA8. The GLES2 backend should upload the 16-bit texels directly (`GL_UNSIGNED_SHORT_5_5_5_1`, `_4_4_4_4`,
   `_5_6_5`; convert `Yuv422` to 565), which is lossless, halves texture memory and skips the RGBA expansion that
   costs 3.3 ms per 256x256 image on the Pi **(measured)**. ARGB1555 needs its alpha bit moved to the low bit for
   GLES's `5_5_5_1`. Non-power-of-two textures are limited to `CLAMP_TO_EDGE` without mipmaps in GLES2; the Dreamcast
   twiddled and VQ layouts are power-of-two, the rectangular ones are not. Log the sizes that reach `CreateTexture` to
   see which draws need clamping.
5. **Vertex formats.** `TLVertex` colour arrives as `UBYTE4` in BGRA byte order (see `SDLGPU_UBYTE4` in the sprite
   shader); the GLES attribute needs the same swizzle.
6. **State mapping.** D3D blend/compare enums map 1:1 to GL. `alphaToCoverage` and MSAA: not available, ignore.
7. **Dynamic geometry.** Skinned meshes are rebuilt on the CPU each frame and uploaded. Use client-side arrays or
   `glBufferSubData` on a ring of orphaned buffers; measure on VC4, which dislikes stalls.
8. **`ReadPixels`** (screenshots/tests) via `glReadPixels`, so the existing screenshot tooling works unchanged.

Development approach: write and debug it on the x86 laptop against Mesa/NVIDIA GLES2 via EGL (`SDL_GPU` is not
involved), compare screenshots with the Vulkan renderer at the same frame numbers, then move to the Pi 3.

### 4.1a GLES2 renderer: status (2026-11-04)

`render/gles2_device.cpp` + `gles2_shaders.h` + `gles2_api.h`, selected with `--renderer gles2` (CMake option
`HOTD2_GLES2`, default ON). No GL headers or link-time GL library: the ES 2.0 functions are loaded with
`SDL_GL_GetProcAddress`, so the same source builds for the laptop and the ARMv6 cross build. Implemented: model and
sprite pipelines with the full D3D7 state (blend, depth compare, z-write, cull, wrap, point/linear/mip filters), vertex
lighting with up to 8 local lights, fog, alpha test, RGBA8 textures with the mip chains, an off-screen RGBA8 + 24-bit
depth target, a present pass (sharp bilinear + scanline), `ReadPixels`. Not implemented (reported unavailable): all
optional modern graphics.

Decisions: the frame is rendered with the *original* (non-reversed) depth: the shaders convert the D3D reversed clip z
(`z_gl = w - 2 z`), so the D3D compare functions map straight to GL and 24-bit fixed-point depth works. Matrices are
uploaded as they are (row-major data is the transpose in GL's column-major view, which is exactly `mul(v, M)`).
Uniforms are cached per program and skipped when unchanged.

**Verification (laptop, Mesa GLES 3.2 on Intel Arc, 960x720 headless):** screenshots at frames 300, 1200, 3100, 6000,
14300 in HOTD2 mode and Typing mode against the SDL_GPU/Vulkan renderer: 0 to 0.014 % of the pixels differ by more
than 32/255 (mean absolute difference 0 to 0.17), the rest identical. Typing frame 2300: 1 pixel.

Still to do for the Pi: texture upload as 16-bit texels (4.1.4), rendering straight to the window without the
off-screen target and present pass (4.1.2), NPOT/mip handling without `OES_texture_npot` (coded, untested), and
measuring on a VideoCore IV (vertex-light loop, uniform upload cost).

### 4.2 CPU and 32-bit ARMv6 build

**Done 2026-11-04: `play` cross-builds for ARMv6 unchanged** (SDL3 with KMSDRM + OpenGL ES, no SDL_GPU); recipe in `tools/pi/README.md`. The Bootlin glibc is newer than the Pi's, so the link target is the Pi's own glibc sysroot.
- **Cross-compile on the laptop only.** Debian's `gcc-arm-linux-gnueabihf` and its libc/libstdc++ target ARMv7-A
  (Thumb-2) and crash with `Illegal instruction` on a Pi 1. Set up and verified on 2026-11-04: Bootlin's prebuilt
  **`armv6-eabihf--glibc--stable-2026.08-1`** (GCC 15.3, `-march=armv6kz+fp -mfpu=vfp -mfloat-abi=hard`, SHA-256
  checked; glibc, to match the Pi's userland), unpacked in `~/dl/bootlin-armv6-2026.08/x`; a test binary was confirmed `Tag_CPU_arch: v6KZ`, VFPv2, and ran
  correctly on the Pi 1. Link-time headers and stub libraries for DRM/GBM/EGL/GLES come from armhf `.deb` files
  unpacked locally with `dpkg -x` into a sysroot (no install on the Pi); only the finished binary and the game
  data are copied over, and the runtime libraries are the ones the Pi itself has installed.
- **Determinism.** The game logic is compared exactly across platforms. Build `src/game` with `-ffp-contract=off`
  (ARMv6 VFP has no fused multiply-add, but be explicit). Acceptance test: `world_test` output and headless
  screenshots at frames 2000, 2300, 3100 and 14300 must match the x86 build byte for byte / pixel for pixel, as the
  x64 Windows build already did.
- **Word size.** The Win32 build is the project's main target, so the code is already 32-bit clean. Check `size_t`
  / `long` use in the asset code and `std::filesystem` (needs libstdc++ 9+; Raspberry Pi OS has it).
- **Performance, measured.** The same micro-benchmark (`-O2`) on the laptop and on the Pi 1, cross-built binary on
  the Pi:

  | Work | Laptop | Pi 1 | Pi slower by |
  |---|---|---|---|
  | Skin 3,000 vertices (2 bones, position + normal) | 0.033 ms | 1.18 ms | ~36x |
  | Sort 400 items (`qsort`) | 0.031 ms | 0.51 ms | ~17x |
  | Palette -> 32-bit image, 256x256 | 0.23 ms | 3.3 ms | ~14x |
  | Double-precision sin x cos | 19 ns | 908 ns | ~48x |
  | Copy 32 MB (RAM bandwidth) | 15,400 MB/s | 270 MB/s | ~57x |

  The laptop spent about 0.46 ms per game frame including start-up **(measured, upper bound)**; times 14-48 that is
  roughly 6-22 ms, so the logic fits the 16.7 ms frame only marginally. Memory bandwidth is the worst ratio: per-frame
  vertex and texture uploads must stay small (a few hundred KB). Profile the real game with `perf` is not possible
  on the Pi (not installed and no tools there), so time sections inside `play` (`HOTD2_PLAY_TIMING`) instead.
  Hot spots to expect: model skinning, `crt_qsort` ordering, per-draw constants, PVR texture decode (`AssetStore`,
  on prefetch threads; one core means threads only add overhead, so make the count configurable).
- **Fallback for CPU shortfall**: keep the logic at exactly 60 Hz (changing it breaks determinism) but render every
  second frame (30 fps display). `FixedClock` already separates the two.

### 4.3 Memory
- **Textures**: store the decoded 16-bit texels instead of `RgbaImage` (RGBA8): half the memory, no conversion
  (see 4.1.4). VC4 also supports ETC1 (no alpha) for opaque surfaces if more is needed.
- **Music**: `ReadSoundBytes` reads the whole WAV (up to 15 MB per track, and `AudioOutput::Open` is given a
  `streamed` flag). Stream music from disk in chunks; keep only short effects resident.
- **`typing_reference.bank`** (86 MB): **answered:** `TypingReference::Load` reads the whole file into a vector and
  then *copies* every blob into its members, so the peak is about twice the file (roughly 170 MB) and about 90 MB
  stay resident afterwards (mostly sound data returned by `SoundData`). On a Pi 1 with about 300 MB free that is too
  much: parse straight from an `mmap` and keep the sound blobs as views into it.
- **GPU memory**: with KMS the GPU takes buffers from the 256 MB CMA pool dynamically, so no `gpu_mem` tuning is
  needed; textures and buffers still count against what the CPU side can use. Budget: about 300 MB free minus the
  bank (90 MB) minus streamed-audio buffers leaves roughly 150 MB for models, textures and the engine.

### 4.4 Audio
The SDL backend opens one logical device and one `SDL_AudioStream` per channel. That is fine on a laptop but costs
a callback per channel on a single 700 MHz core. Replace it on small devices with one software mixer feeding a single
stream (mix at the sample rate of the sources, resample once). Use ALSA directly (`SDL_AUDIODRIVER=alsa`) to skip
PulseAudio/PipeWire.

### 4.5 System integration
- **OS**: the Pi already runs Raspbian 13 (trixie) for ARMv6, which answers the availability question. No desktop. SDL3 built with `-DSDL_KMSDRM=ON -DSDL_X11=OFF -DSDL_WAYLAND=OFF` plus `libdrm`, `libgbm`, `libegl`,
  `libgles2` and `libasound2` dev packages. Enable `dtoverlay=vc4-kms-v3d`.
- **Input**: keyboard through evdev. `KEYBOARD TYPE: SYSTEM` uses SDL's layout translation; on KMSDRM that comes
  from xkbcommon, so set the layout (`XKB_DEFAULT_LAYOUT=de`, or the console keymap) in the service environment.
- **Start-up**: a systemd service running `play game --renderer gles2 --audio --typing-home` with the lobby pointed
  at a dead port, as the desktop launcher does. `performance` CPU governor; consider the standard modest overclock
  profile for the Pi 1 (`arm_freq=900`) only after checking thermals and stability.
- **Storage**: 611 MB of game data; use a class-10 SD card and `noatime`.
- **Updates**: the in-game updater is Windows-oriented; disable it (`--no-update-check` if present, otherwise stub it).

## 4.6 First run on a real Pi 1 (2026-11-04) and decision

`play --renderer gles2` cross-built for ARMv6 (`tools/pi/README.md`) runs on the todi18n Pi 1 (Raspbian 13, Mesa 26.2.2
`vc4`, KMSDRM from the console, no desktop; the 1080p HDMI monitor is attached). Shaders compile and render correctly.

**Correctness** (headless 960x720 screenshots at frames 300, 1200, 3100 vs the laptop's Vulkan renderer): 0 / 0.19 % /
0.13 % of the pixels differ by more than 32/255. Visually identical.

**Speed (interactive, `--run-frames 3700`, ideal 61.7 s at 60 Hz):**

| Window | Game frames/s | Frames presented |
|---|---|---|
| 1920x1080 (default on KMSDRM) | 52 | 829 of 3702 (about 12 fps on screen) |
| `--width 640 --height 480` | 55 | 1567 of 3700 (about 23 fps) |

The logic keeps up; the renderer does not. Per frame in the stage demo (about 150 draws, 640x480, `HOTD2_GLES2_STATS=1`):
logic about 11 ms (p50, `logic_bench`) + GL submit CPU 10-16 ms (of which `glDrawArrays` itself 10 ms, uniforms 0.8,
textures 1.8, state 0.7) + GPU about 7 ms + present pass 3.7 ms GPU + 0.8 CPU + swap 1.4 ms. All CPU work is on the one
core, so about 22 ms of CPU per frame caps the Pi 1 near 45 fps even with a free GPU.

**Deterministic A/B (`HOTD2_GLES2_BENCH=1`: the first list with 140+ draws, re-drawn 60 times; draw-call CPU per frame):**

| Model program | `glDrawArrays` CPU |
|---|---|
| original, `local[40]` light array in every draw | 26.2 ms (`HOTD2_GLES2_FORCE_LOCAL=1`) |
| second program without the array for draws with no local lights (now the default) | 15.3 ms |
| trivial one-matrix constant-colour shader (`HOTD2_GLES2_TINY=1`, the Mesa floor) | 6.1 ms |

So a dynamically indexed uniform array costs about 11 ms of CPU per frame on this driver/CPU, and the remaining model
shader uniforms about 9 ms more. (Bench GPU times are not meaningful: the repeats do not clear.)

**Verdict (user, 2026-11-04):** the Pi 1 does not look playable. Not worth more work until a Pi 3 shows what the
renderer can do. A Pi 3 B+ has 4x Cortex-A53 at 1.4 GHz (about 4-5x the single-thread speed, which covers both the logic
and Mesa's draw-call cost) and the same VideoCore IV at about 400 MHz instead of 250 MHz (about 1.5x on the GPU).
Estimate (not measured): logic 2.5 ms + draw calls 3 ms + GPU 5 ms, so a 640x480 frame in about 10-12 ms.

**Next session: measure on pi3 (Pi 3 B+, 64-bit Debian 13, aarch64, runs Docker services - ask before loading it):**
1. aarch64 cross build: Bootlin `aarch64--glibc--stable` toolchain (or Debian's `gcc-aarch64-linux-gnu`, which targets
   the right ISA) plus an arm64 sysroot from Debian trixie `.deb`s (same list as `tools/pi/README.md`, arm64 variants;
   check the Pi's glibc with `ssh pi3 dpkg -l libc6`), `CMAKE_SYSTEM_PROCESSOR aarch64`.
2. The user installs the Mesa libraries on pi3 (`sudo apt install --no-install-recommends libgbm1 libegl1 libgles2
   libgl1-mesa-dri`; no sudo for Claude there).
3. pi3 may have no monitor: use `SDL_VIDEODRIVER=offscreen` (built into SDL) with the render node for
   `HOTD2_GLES2_BENCH=1`, or `--screenshot` runs; interactive `--run-frames` needs a connected display.
4. Compare with the Pi 1 table above. If a Pi 3 holds 60 fps at 640x480, the work items below pay off; if not, stop.

**Pi 3 B+ (pi3) measurement, 2026-11-04** (aarch64 cross build, `tools/pi/aarch64-pi.cmake`, needs `-DHOTD2_ALLOW_64BIT=ON`;
`SDL_VIDEODRIVER=offscreen`, no monitor; stage-1 attract demo only): 640x480 holds 60 fps (1797/1800 presented), 1280x720 about
54 fps. Per frame at 640x480: submit CPU 2.5 ms (draw calls 1.75 ms, vs 10-15 ms on the Pi 1), GPU 12.7 ms + present pass 2.8 ms,
so the VC4 GPU is now the limit. Untested: real KMSDRM scanout, busier scenes, audio.

**Correction and direct rendering (2026-11-04, later):** `play` defaults to `render=2` in `hotd2re_settings.ini` (internal
frame 2x = 1280x960), so *every* Pi measurement above, including the Pi 1 ones, rendered 1280x960 and downscaled in the
present pass, whatever `--width/--height` said. With `render=1` (640x480) on the Pi 3 B+ the scene GPU time falls from
12.7 ms to 3.6 ms. New: when the frame fills the window 1:1 and crt is off (so render=1 with a 640x480 window), the GLES2
backend draws straight into the window's back buffer and skips the present pass (-2.6 ms GPU); `HOTD2_GLES2_DIRECT=0`
turns it off, `HOTD2_GLES2_DUMP=file.ppm` writes frame 300 of the back buffer (verified identical orientation/content).
Pi 3 640x480 render=1 direct: submit CPU 1.6 ms + GPU 3.6 ms per frame, 60 fps with large headroom. **The Pi 1 verdict
must be re-measured with `render=1`.**

Optimisations still open, in order of expected payoff (all measured/plausible on the Pi 1 numbers above):
render straight to the window (no off-screen target and present pass: about 4.5 ms at 640x480, much more at 1080p),
fewer model-shader uniforms (precompute `world * viewProj` on the CPU; a variant for unlit draws; about 9 ms available),
16-bit texture upload (memory), render every second frame (logic stays 60 Hz), find the 1 % logic spikes (300 ms-1.9 s).
Run `play` with `--width 640 --height 480` on KMSDRM; the default window is the 1080p desktop mode.

Debug switches in the GLES2 backend: `HOTD2_GLES2_STATS=1` (per-120-frame stage timing with glFinish; changes pacing),
`HOTD2_GLES2_BENCH=1` (repeat bench), `HOTD2_GLES2_FORCE_LOCAL=1`, `HOTD2_GLES2_TINY=1`.

## 5. Phases

| Phase | Goal | Done when |
|---|---|---|
| 0 (optional) | Prove the ARM build on a Pi 4/5 with the existing Vulkan path | Typing menu and a stage render and play |
| 1 | GLES2 renderer on x86 Linux | Screenshots at the reference frames match the Vulkan renderer within a small tolerance; Typing playable |
| 2 | Run on a Pi 3 B+ (spare SD card, armhf) | Playable at 60 Hz; driver quirks (depth precision, NPOT, state bugs) fixed |
| 3 | ARMv6 build for the Pi 1 | `world_test` and screenshot checks identical to x86; boots and runs |
| 4 | Memory and audio reductions | Stays below the RAM limit through a full chapter; no audio underruns |
| 5 | Polish | Boots straight into the Typing menu from power-on; settings survive reboots |

Rough effort **(estimate)**: phase 1 is the bulk (about 1-2 weeks of focused work), phases 2-4 a few days each
depending on how fast the Pi turns out to be, phase 5 a day.

## 6. Risks and fallbacks

| Risk | Likelihood | Mitigation |
|---|---|---|
| CPU too slow at 60 Hz logic | Medium-high | Render at 30 Hz, trim optional per-frame work, profile and optimise skinning/sorting |
| VC4 fragment shader too heavy for the model pass | Medium | Simplify to a vertex-lit, single-texture shader (what the Dreamcast did) |
| 256 MB model out of memory | Medium | 16-bit textures, streamed music, target the 512 MB board |
| VC4 driver bugs (depth, blending) | Medium | Develop on a Pi 3 first; keep the renderer simple |
| ARMv6 toolchain mistakes (illegal instruction) | Low once known | Always build against a Raspberry Pi OS armhf sysroot |
| Upstream changes the `GpuDevice` interface | Low-medium | Keep the backend small; rebase on release tags |
| All of the above too much | - | Use a Pi 4/5 (phase 0 already works) or stream from a PC with Moonlight to the Pi 1 |

## 7. Licensing and data

The project code is MIT. The game assets belong to Sega and are not part of the repository; a Pi build needs the
user's own copy of the data (as on Windows and Linux today). Do not distribute images that bundle it.

## 8. Open questions

Answered: (1) texture formats -> 4.1.4; (2) where lighting happens -> 4.1.1 (vertex shader); (4) ARMv6 OS -> section 2
(Raspbian 13 on the Pi 1); (5) Typing bank cost -> 4.3.

Still open:
1. Whether the Typing mode is lighter on the CPU than the HOTD2 shooting modes (fewer enemies, simpler effects).
2. The true per-frame cost of the game logic on the Pi 1. The benchmark only calibrates; the real answer needs the
   game logic cross-built for ARMv6 and run headless on the Pi (a logic-only test such as `world_test` with the
   game data copied over; no GPU needed).
2a. **First real measurement (2026-11-04, `tools/logic_bench`, ARMv6 static build, game logic only, no renderer; attract demo of
   stage 1, 1500 frames, warm cache, repeated twice with identical results):** laptop 0.051 ms/frame mean; Pi 1
   **p50 10.9 ms, p95 14.7 ms** against the 16.7 ms budget, but p99 315 ms and worst 1.9 s. About 1 % of frames are
   huge CPU-bound spikes (identical on a warm cache, so not SD-card I/O) - presumably asset decode / resource-queue
   work at stage and scene changes. The typical frame fits with ~2-6 ms to spare for rendering, which is thin;
   the spikes must be found and moved off the frame (prefetch / spread over frames). Boot/title/attract-menu frames
   average 0.6 ms (p50). Peak RSS of the logic alone is only ~9 MB on the Pi (lazy asset loading).
3. Whether Mesa's `vc4` driver compiles the vertex-light loop without falling back to slow paths.
4. How much the Pi's memory bandwidth (270 MB/s measured copy) limits dynamic vertex and texture uploads.

## 9. First concrete steps

1. Finish the cross sysroot on the laptop (armhf headers + stub libraries via `dpkg -x`, no install on the Pi).
2. Cross-build the logic-only test for ARMv6, copy it and the game data to the Pi, and measure real frames per second
   of the game logic (closes open question 2).
3. Log every texture size/format reaching `CreateTexture` during a Typing chapter.
4. Write the GLES2 backend skeleton behind `--renderer gles2` and get the title screen rendering on the laptop.
5. Port the base model shader and compare against Vulkan screenshots frame by frame; then move to the Pi.
