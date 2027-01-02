# Determinism for lock-step network play

The Network screen's session layer (todi18n clients only) will be lock-step like the original: each frame both machines exchange their
`WorldInput` and run the same `World::Step`. That only works if the simulation is a function of the inputs, so it is measured first.

## The harness (play.cpp, env variables)

| Variable | Does |
|---|---|
| `TOD_INPUT_LOG=file` | writes every `SetInput` call: `frame player held pressed cancel items mods hex(typingText)` |
| `TOD_INPUT_REPLAY=file` | feeds such a recording back instead of the live input |
| `TOD_STATE_LOG=file` | after every `Step`: frame, game mode, CRT rand state, both players' state / lives / score, and three FNV hashes: the task list, the draw list with **every bit of every matrix**, the HUD sprites |

`tools/check_determinism.sh GAME_DIR RECORD_BIN [REPLAY_BIN ...] [-- FRAMES]` records a two-typist Arcade game (`TOD_AUTOTYPE=2`,
`--arcade 1 --seed 7`, 20,000 frames, both players score, about 16,000 frames of play) with RECORD_BIN, replays it with every REPLAY_BIN
and prints the first frame whose digest differs.

## Results (2026-12-28, x86-64 Linux, GCC)

| Replayed with | Result |
|---|---|
| the same binary | identical, all 19,870 frames |
| `-march=native` (FMA instructions, GCC's default `-ffp-contract=fast`) | draw matrices differ from frame 136; **the task list differs at frame 4678** (an object is created / destroyed a frame earlier), then the rand state and scores follow: **not lock-step compatible** |
| `-march=native -ffp-contract=off` | identical, all frames, every matrix bit |

So the same source built so that `a * b + c` is fused on one machine and not on the other cannot play together. Fusing happens on
ARM64 (Android, Pi 4/5) for GCC and Clang by default, and on x86-64 with `-march=haswell` or newer. The project build now passes
`-ffp-contract=off` for GCC and Clang (`CMakeLists.txt`); no target uses `-ffast-math`.

## libm (2026-12-28, later the same day)

A replay on the Android TV (ARM32, clang, bionic, `-ffp-contract=off` already) diverged from x86-64: draw matrices from frame 2497, task
list / rand state / scores from frame 3470. A probe that evaluates the libm functions on 200,000 fixed inputs showed why: bionic and glibc
disagree in 3 to 35 % of the results of `atan2`, `atan`, `acos`, `tan` and `hypot` (float and double), and in 3 % of the double `sin` /
`cos`; `sinf`, `cosf` and the float-rounded `sin` / `cos` agreed on every input.

Fix (`src/game/dmath.h`): `game::dm::sin / cos / tan / atan / atan2 / acos / hypot` for the whole simulation (192 `std::` and 23 unqualified
call sites in `src/game`), Sun's fdlibm taken from SDL (`src/game/fdlibm`, plain IEEE double arithmetic); `acos` and `hypot` are built from
`atan2` and `sqrt`. `sqrt`, `floor`, `fabs` are exact by definition and stay the system's. `tests/dmath_test` checks the accuracy against
`long double` (at most 1.7 ulp) and prints a golden hash of 2.1 million results:

| Platform | golden hash | two-player replay (19,870 frames, every draw matrix bit) |
|---|---|---|
| x86-64 Linux (Intel), glibc, GCC | `67c63cba27d1fd2b` | identical |
| x86-64 Linux (AMD), glibc, GCC | `67c63cba27d1fd2b` | identical |
| Windows 10 x64, MSVC | `67c63cba27d1fd2b` | identical |
| Android TV box, ARM32 NEON, clang, bionic | `67c63cba27d1fd2b` | **not run** (the replay on the device was not run for this table) |

| **WebAssembly** (Emscripten 7.0.5, Chromium 1xx headless, wasm32, `-ffp-contract=off` is moot: no FMA in wasm) | not run (no native binary; the check is the replay below) | **identical, all 19,870 frames** (2027-01-02) |

The wasm row is `tools/wasm/check_determinism.sh`: the recording made by the native `tod` on the laptop (x86-64 Linux, GCC, Intel) is replayed by the wasm build in headless Chromium
(`TOD_INPUT_REPLAY`, `TOD_STATE_LOG` in the virtual FS; the page compares the two logs line by line): **every line is equal**, that is the game mode, the rand state, both players' state / lives / score,
and the hashes of the task list, of every bit of every draw matrix, and of the HUD sprites, for all 19,870 frames of a two-player Arcade game (final score 12971, as natively).
WebAssembly has no fused multiply-add and no extended precision, and `dmath` supplies the transcendental functions, which is why it is expected; now it is measured.

On x86-64 the portable functions reproduce the glibc results exactly in this run: the whole recording is byte-identical before and after.

## Still open

- **The ARM32 replay.** The hash covers the math, which the probe pinned down as the cause; other ARM differences (NEON flushing
  denormals to zero, for one) are not excluded until `tools/check_determinism.sh`'s recording has been replayed on the device: put
  `tod-det.txt` and `det/inputs.txt` into the app's files folder (the Android build reads `tod-det.txt` for its environment and options, see
  `play.cpp`) with `TOD_INPUT_REPLAY`, `TOD_STATE_LOG` and `--arcade 1 --seed 7 --renderer gles2 --run-frames 19870`. Pi 1 (ARMv6, VFP)
  and Android arm64 are untested too.
- **A real second human.** The recording has two autotyped players; a network game adds nothing to the simulation beyond the input timing,
  which lock-step makes irrelevant.

Whatever the result, the session layer must detect a desync (an exchanged digest every few seconds) and end the session with a message
instead of letting the games drift apart silently.
