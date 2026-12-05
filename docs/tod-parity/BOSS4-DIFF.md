# Stage-4 boss: Hod2.exe vs Todus.exe (tools/bossdiff.py)

Run: `python tools/bossdiff.py Hod2.exe Todus.exe` (capstone + pefile). Pairs every function of Hod2 0x4917E0..0x496400 with the Todus function of the same
shape (exact) or the best mnemonic ratio inside 0x48A000..0x499000 (fuzzy); the full instruction diff is the tool's output (not stored).
Data addresses are compared after the boss-table shift 0x58A08 and a learned global map. A count is the number of differing instruction runs; for
fuzzy pairs it also includes alignment noise, so read the diff before trusting it.

## Findings ported

- Main task Hod2 0x4919D0 = Todus 0x48C380: Todus calls the shot handler, `WallClear`, the state function, footsteps, draw, phase check, view position, camera sweep
  and aggression; it has **no** `Relocate`, `WallThreshold` or arena-wall block. Ported in `TaskBoss4` (TOD mode only). (s62)
- Todus camera sweep (0x48D246 typing camera) = port `TypingStrengthCamera`; sweep table rows identical to the port's TOD table; camera path ids 0xB9/0xC1 -> 0xDB/0xDC.

- State table (Hod2 0x597298 = Todus 0x5B8C28), exact: 0/2 = 0x4938B0 / 0x48DB90, 1/3 = 0x493B40 / 0x48DE90, 4 = 0x493DC0 / 0x48E110 (**20 ins vs 175**),
  5 = 0x494010 / 0x48E150, 6 = 0x4943B0 / 0x48E4D0, 7 = 0x4944A0 / 0x48E5A0 (**5 ins vs 75**), 8 = 0x4945A0 / 0x48E5C0, 9 = 0x494610 / 0x48E630,
  10 = 0x494730 / 0x48E750, 11 = 0x4958F0 / 0x48F500, 12 = 0x495A20 / 0x48F630, 13 = 0x495D30 / 0x48F940, 14 = 0x495D90 / 0x48F9A0,
  15..17 = 0x494A80 / 0x494B80 / 0x494C70 -> 0x48EAA0 / 0x48EB90 / 0x48EC70, 18 = 0x494D60 / 0x48ED50 (**18 ins vs 151**), 19 = 0x495070 / 0x48EDA0,
  20 = 0x495340 / 0x48F050, 21 = 0x495570 / 0x48F190, 22 = 0x495770 / 0x48F390, 23 = 0x495E20 / 0x48FA30 (nothing in Todus ever enters state 23).
- Todus state 4 (0x48E110): sub 0 only: `c74 = 0x10; f84 = 70.0` (call 0x48D790), blend to motion 0x6D, sub 1; then nothing: the strength camera
  moves the boss. Port `St4` already has this under `portTyping`.
- Todus state 7 (0x48E5A0) = `state = 4; sub = 0`. Ported 2026-11-15 (TOD mode only): the port ran the HOTD2 "walk at the players" logic and started the chase ~500 frames late.
- Todus state 18 (0x48ED50): `sub 0: players > 0 ? (objects = 0; state = 5) : (state = 6; c74 = 1)`, no object is thrown. Ported 2026-11-15 (TOD mode only).
- Camera function Todus 0x48D246 (typing camera): swing window (yaw 0x7800..0x8800, distance 40..70), trailing tick 25 / 50, step 0.95 / 1.1, wrap 1350 -> 389 / 396,
  target y <= 59: all equal to `typing_boss_rules.cpp`. Todus removed HOTD2 `PickAttack` (0x493F30, inside 0x493DC0).
- Shot handler Todus 0x48C440 vs Hod2 0x491B40: extra calls are TOD's per-player hit statistics (0x484C10 / 0x484D50, counters at 0xA1274C / 0xA12740 + 0x12A..)
  and the poster setup 0x48BE40 (4 posters, camera lock `+0xA4 = -1`); the port skips `Shots` in typing mode and does its own scoring (not compared).

## Findings ported (s63, 2026-11-15)

Measured in the original (Arcade chapter 4 and Boss mode `STRENGTH_A`, warp 8 + autotype, `~/s63-work/mon2.log`: ctl block 0x816028, anim 0x816024,
motion = anim +0x20, camera id / tick 0xA0FD98 / 0xA12DB0) and in the port (`HOTD2_BOSS4_DEBUG=1`, `HOTD2_BOSS4_TRACE=1` per-frame line `b4t`).

- **TOD numbers the boss motions two above the port's bank** (`0x6B..0x7C` -> `0x6D..0x7E`; every motion constant of the exact pairs differs by +2:
  state 0 `0x6B` -> `0x6D`, flinch `0x73` -> `0x75`, death `0x69` -> `0x6B`, spawn `0x7C` -> `0x7E`, node-5 model `0x444` -> `0x475` is the model renumbering).
  The original's chase motion is Todus `0x6D` = port `0x6B`; `St4` blended to the port's `0x6D` (= Todus 0x6F, the phase-8 run), so the boss
  ran faster than the original's. Fixed. Port constants stay native: never copy a Todus motion id without subtracting 2 in this block.
  Check: boss x against the strength camera tick without a flinch, original vs port: slope 1.78 / tick in both (x = -180 at tick 29, -4..-6 at tick 127).
- Spawn 0x48BC00 vs 0x4917E0: only the renumbered ids (0x7E / 0x475), the 0xA8-byte control block (extra +0xA4: the typing deadline, port: `storyDeadline`),
  the poster setup 0x48BE40 and the clear of the poster slots 0x879CF0. Nothing else to port.
- State 6 (0x48E4D0): only phases 8 / 0x11 roar (Todus 0x7F = port 0x7D, sound 0x271BA9); other phases keep the motion and are silent;
  `+0x74 += 0x48BB90` (4 while the hp is above `hpMax * thr[phase]`, else 1), then `-1`. Ported (TOD mode).
- State 17 (0x48EC70) ends in state 5, states 15 / 16 in state 4 (Todus 0x48EB42 / 0x48EC28). Ported. (Unreachable in the typing fight: `PickAttack` is gone
  and state 4 always asks for state 16.)
- Typed-hit flinch (Todus 0x48C8A7 = Hod2 0x491F6E): state 0x14 when node 15 or node 12 (matrix y at anim +0x910 / +0x760) is below ground + 10, else 0x15
  (thrown back). The port always entered 20. Ported in `CompleteTypingStoryLine`.
- Head model by the damage (Todus 0x48C79C): `bossBar < 1` -> `nodes[2].model = table[ftol(bar * 0x570A44)]`; the port only did this in the HOTD2 `Shots`. Ported.
- State 22 (0x48F390): the death spot is set at the **start** of the state (phase <= 8: 270 / 42.6 / -1789.4, rot 0; else -515.1 / 42.6 / -1718.4, rot 0x8000),
  not at motion tick 0x46; tick 0x46 keeps only flag 0x10000 / 0x10 / event 0x20. Original: 270 / -1787 at the first death sample. Ported.
- State 20 (0x48F030): turns toward point 0 (or away from the players for motion 0x6F) while it plays, and at the motion's end blends the walk (0x6B), sets
  state 4 sub 0 and clears 0x40000000. Ported (the typing shortcut had none of the turn).
- Aggression (Todus 0x48D7B0) is identical to Hod2's (only the player-record stride 0x208 vs 0x130). Engine sound (0x48D8C0) was ported in s62.

### Not a difference / not reachable

- Phase 0x11 and camera path 0xDC: the typing camera (0x48D246) forces `phase = 8` (path 0xDB) or `0x11` (path 0xDC) every frame, and a row >= 9 (path 0xDC) is only
  requested by `PhaseCheck` (needs `camStep == 0`, i.e. no sweep running) and the states 11 / 12 / 19 (not entered). In both the original (Arcade and Boss mode,
  `path 219` throughout, `camT` up to 1343) and the port the fight stays on 0xDB until the boss dies, so the second chase is dead code in the typing fight.
- Boss mode (`--boss 6` = `STRENGTH_A`, stage 3 scene 27 -> state 2 at camera 0xC5): the original reaches state 4 about 0.75 s (warp 8) after the spawn, the port at frame 319-320;
  the chase and the death spot match the Arcade run.
- Typed kill score: Todus gives **both** players 900 (0x484D50, bucket 0) and calls 0x484C10 (a no-op unless the 2nd argument is 1); the port credits the typing player only
  (as the other TOD bosses do). Left as is.
- Todus 0x48D5F0 / 0x4928A8 / 0x494F70 pairs: 0x4928A8 is a jump table (data), 0x493330 pairs the first half of the HOTD2 aggression function with a different Todus function.
- Visual (chase, port vs original): boss visible and running with the same animation; their positions differ only by where the typed hits (flinches, which freeze the camera and push
  the boss back about 10 units each) fall, which depends on the autotype timing.

## Pairs (Hod2 = Todus, diff runs)

| Hod2 function | Todus | match | diff runs |
|---|---|---|---|
| 004917E0 (112) | 0048BC00 (128) | fuzzy 0.92 | 116 |
| 004919D0 (104) | 0048C380 (50) | fuzzy 0.65 | 66 |
| 00491B40 (375) | 0048C440 (338) | fuzzy 0.86 | 269 |
| 004920C0 (94) | 0048C920 (94) | exact 1.00 | 2 |
| 00492210 (54) | 0048CA70 (54) | exact 1.00 | 3 |
| 004922C0 (48) | 0048CB20 (48) | exact 1.00 | 0 |
| 00492350 (78) | 0048CB20 (48) | fuzzy 0.56 (dup) | 89 |
| 00492460 (126) | 0048CBB0 (126) | exact 1.00 | 4 |
| 00492620 (111) | 0048CD70 (111) | exact 1.00 | 3 |
| 00492790 (77) | 0048CEE0 (77) | exact 1.00 | 0 |
| 004928A8 (13) | 0048CFF8 (14) | fuzzy 0.81 | 9 |
| 004928D0 (444 ins) | - | **no match** | - |
| 0049304C (165 ins) | - | **no match** | - |
| 004932A0 (8) | 0048D5D0 (8) | exact 1.00 | 0 |
| 004932C0 (29) | 0048DE20 (29) | exact 1.00 | 0 |
| 00493330 (208) | 0048D5F0 (137) | fuzzy 0.79 | 73 |
| 004935E0 (55 ins) | - | **no match** | - |
| 004936A0 (225) | 0048D8C0 (279) | fuzzy 0.87 | 292 |
| 00493870 (211) | 0048DB50 (211) | exact 1.00 | 6 |
| 00493B40 (183) | 0048DE90 (183) | exact 1.00 | 6 |
| 00493DC0 (175 ins) | - | **no match** | - |
| 00494010 (287) | 0048E150 (273) | fuzzy 0.95 | 71 |
| 004943B0 (71) | 0048E4D0 (65) | fuzzy 0.81 | 29 |
| 004944A0 (75) | 0048E630 (91) | fuzzy 0.69 | 72 |
| 004945A0 (31) | 0048E5C0 (31) | exact 1.00 | 3 |
| 00494610 (91) | 0048E630 (91) | exact 1.00 (dup) | 2 |
| 00494730 (219) | 0048E750 (219) | exact 1.00 | 4 |
| 00494A80 (77) | 0048EAA0 (72) | fuzzy 0.97 | 8 |
| 00494B80 (76) | 0048EB90 (71) | fuzzy 0.97 | 8 |
| 00494C70 (76) | 0048EB90 (71) | fuzzy 0.97 (dup) | 12 |
| 00494D60 (151 ins) | - | **no match** | - |
| 00494F70 (61) | 0048C920 (94) | fuzzy 0.54 (dup) | 131 |
| 00495070 (153) | 0048EDA0 (145) | fuzzy 0.95 | 44 |
| 004952A0 (37) | 0048EFB0 (37) | exact 1.00 | 1 |
| 00495321 (207) | 0048F030 (118) | fuzzy 0.66 | 163 |
| 00495570 (137) | 0048F190 (137) | exact 1.00 | 2 |
| 00495770 (88) | 0048F390 (87) | fuzzy 0.78 | 61 |
| 004958F0 (94) | 0048F500 (94) | exact 1.00 | 2 |
| 00495A20 (243) | 0048F630 (243) | exact 1.00 | 9 |
| 00495D20 (34) | 0048F930 (30) | fuzzy 0.81 | 18 |
| 00495D90 (40) | 0048F9A0 (40) | fuzzy 0.95 | 14 |
| 00495E20 (55 ins) | - | **no match** | - |
| 00495ED0 (40) | 00498100 (37) | fuzzy 0.62 | 46 |
| 00495F90 (61 ins) | - | **no match** | - |
| 00496060 (7) | 00497A30 (8) | fuzzy 0.93 | 1 |
| 00496090 (65) | 00498610 (64) | fuzzy 0.68 | 61 |
| 00496180 (7) | 00497C50 (9) | fuzzy 0.88 | 3 |
| 004961A0 (23) | 00495FE0 (13) | fuzzy 0.61 | 27 |
| 00496200 (8) | 00497860 (8) | exact 1.00 | 1 |
| 00496220 (27) | 00498100 (37) | fuzzy 0.72 (dup) | 24 |
| 004962A0 (7) | 00493C90 (6) | fuzzy 0.77 | 7 |
| 004962C0 (6) | 004981A0 (6) | exact 1.00 | 0 |
| 004962E0 (339 ins) | - | **no match** | - |

## Not yet reviewed

Hod2 functions without a Todus match (0x4928D0 relocation, 0x49304C, 0x4935E0 engine sound, 0x493DC0, 0x494D60, 0x495E20, 0x495F90, 0x4962E0), the fuzzy pairs with many
runs (0x4917E0 spawn, 0x491B40 shots, 0x493330, 0x4936A0, 0x4944A0 state 7, 0x494F70, 0x495321, 0x495770), and the duplicate pairings (0x492350, 0x494610/0x4944A0, 0x494C70).
Todus rewrote the camera sweep (0x48D020) and the truck (0x42E3A0, being ported separately). The port's HOTD2-only `Shots` is skipped in typing mode.
