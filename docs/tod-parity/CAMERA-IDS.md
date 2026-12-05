# Camera ids and camera paths: HOTD2 constants against TOD (s61, 2026-11-14)

Why this page exists: s54 / s61 kept finding actors that never appeared or never ended in the TOD Arcade run because the port task compares the
running camera with a **HOTD2 camera id** while the run uses **TOD's**. The first finds were the players' boat, Goldman's desk, the stage 5
skeleton and the chapter 1 barrels. This page is the complete sweep.

## Facts
- In a TOD run **every** script camera runs as `0x4000 + TOD id` (`HOTD2_CAMLOG=1` prints each change: 0x4031 ... 0x40FC in a full Arcade run, no
  plain ids). So a task written for HOTD2 camera `C` must test `0x4000 + (the constant Todus.exe's counterpart tests)`.
- TOD renumbers the cameras, with an offset that is **not** constant: +0x10 for most (0x2F -> 0x3F, 0x84 -> 0x94, 0xBD -> 0xCD), +0x12 / +0x13 later
  (0xCC -> 0xDE, 0xDD -> 0xF0), +0x1C near the end, and a few single cameras moved (stage 4 truck 0xB9 -> 0xDB, 0xC1 -> 0xDC). Never add an offset by
  formula; read it from Todus.exe.
- TOD's camera **paths** are HOTD2's + 0x22 in every task compared (0xFD -> 0x11F, 0x175 -> 0x197, 0x182 -> 0x1A4 ...), keyed `0x4000 + id` in the bank;
  the path end table (HOTD2 `0x00576D38[path]`, Todus `0x00597508[path]`) holds the same numbers one id higher (checked for 0x17A..0x17D, 0x175, 0x182).
- The importer converts the camera fields of the actors in `tools/typing_actor_schemas.py`; records of the others hold the plain TOD id.

## Helpers (`src/game/camera_ids.h`)
| helper | use |
|---|---|
| `Cam(tod, native, todId)` | a constant in task code: the running id to compare with (`todId` is Todus.exe's constant) |
| `CameraIs(running, named)` | an id from a record / script operand: equal, or equal to `0x4000 + named` (idempotent for converted fields) |
| `NativeCam(running, {{todId, nativeId}...})` | switch-style tasks: maps the TOD camera back to the HOTD2 case |
| `PathKey(tod, nativePath)` | camera path key (`0x4000 + path + 0x22`) |

## How the table was made: `tools/camdiff.py`
Hod2.exe and Todus.exe are the same code base. The tool disassembles both (capstone), finds every function that reads the running camera id
(`0x009A2D78` / `0x00A0FD98`), pairs it with the Todus function of the same instruction shape (mnemonics and operand kinds; fuzzy for changed code),
and prints the immediates that differ, the camera constants compared, and the jump tables of camera switches with the TOD case of every HOTD2 case.
```sh
python3 -m venv ~/s61-work/venv && ~/s61-work/venv/bin/pip install capstone pefile      # never into the shared ~/tod-work/xvenv
cd ~/dl/hotd2re-1.9-data/hotd2re && ~/s61-work/venv/bin/python -I <repo>/tools/camdiff.py game/Hod2.exe ~/tod-work/install/Todus.exe [wide]
```
77 camera-reading functions: 67 paired directly, 10 rewritten in TOD and traced by hand (below). `HOTD2_RUNLOG=1` prints the first frame every task
function runs; `HOTD2_CAMLOG=1` every running-camera change; `HOTD2_TASKLOG=1` the first spawn of every task function.

## Ledger (every function that reads the camera id)
`ran` = the function's task ran in the full Arcade run at warp 8 (frame 245k, RUNLOG); otherwise the code is only reached in Boss mode or not at all
there, and the fix rests on the Todus comparison alone.

| Hod2 function | port | HOTD2 -> TOD | state |
|---|---|---|---|
| 0x402740 .. 0x403DB0, 0x40C790, 0x40C8B0 (10) | event_runner.cpp | camera director: writes / evaluates the id, no id compare | n/a |
| 0x415BD0 player intro | world_player.cpp | 0x20 / 0x21 / 0x22 -> 0x30 / 0x31 / 0x32; paths 0xFD / 0xFE -> 0x11F / 0x120 | already (`- 0x4010`, `+ 0x4022`), verified |
| 0x426C50 0x426D70 0x428AE0 st6 boss | world_st6_boss.cpp | 0xDF -> 0xF2, 0xE2 -> 0xF5; paths 0x184..0x186 -> 0x1A6..0x1A8 | already, verified |
| 0x432610 sign / 0x46F350 | world_st1b.cpp | 0x2F -> 0x3F, 8 -> 8 | fixed s61 (8 -> 0x4008) |
| 0x432C80 actor 0x29 | world_st1b.cpp | record camera | `CameraIs` |
| 0x438230 0x4383C0 st5 lights | world_st5_actors.cpp | 0xAF -> 0xBF, 0xB2 -> 0xC2, 0xCC -> 0xDE (Todus 0x425C30 / 0x425DA0) | fixed s61 (ran) |
| 0x43A9A0 routes | world_routes.cpp | record camera | `CameraIs` |
| 0x43BEF0 bats | world_st1b_bats.cpp | 0x47 -> 0x57 | fixed s61 (ran) |
| 0x43F010 bat water | world_st2_bats.cpp | 0x47 -> 0x57, 0x40 -> 0x50 | not ported (renderer only), nothing to change |
| 0x43FA60 / 0x4418C0 / 0x43FE90 / 0x45CD90 / 0x45CFC0 | st1b, st2_water, st3_vehicle | record camera | `CameraIs` |
| 0x4408A0 st4 truck mode 2 | world_st4_vehicle.cpp | 0xBD 0xBB 0xB4 0xBC -> 0xCD 0xCB 0xC4 0xCC; path 0x175 -> 0x197 | fixed s61 (not in the Arcade run) |
| 0x440AD0 0x441000 0x4413C0 st4 truck modes 3 .. 8 | world_st4_vehicle.cpp | 0xB9 (tick 0xE7), 0xC1 (tick 0x1C3) camera waits | **done s61**, see "St4 truck" below |
| 0x449020 actor 0x20 | world_actors.cpp | record camera | `CameraIs` |
| 0x451980 0x451D20 0x4521B0 Actor21 | world_st2_actors.cpp | 0x38 0x39 0x3A -> 0x48 0x49 0x4A | already (`Actor21Camera`) |
| 0x45BFD0 enemy behaviour 42 | world_enemy_beh.cpp | record camera | `CameraIs` (replaces the ad hoc 0x4000) |
| 0x465BC0 0x48E600 0x49B280 0x49B5B0 | world_actors.cpp | 0x20..0x22 -> 0x30..0x32 | already (`- 0x4010`) |
| 0x465FB0 breakable props | props.cpp | 0x29 -> 0x39, 0x2F -> 0x3F | fixed s61 (`PropWorld::tod`; ran) |
| 0x467E50 0x46A1C0 0x46A580 0x46C570 0x46DAB0 0x46E3A0 | st1b, st2_komono, st3_actors, world_actors, props | 0x2F -> 0x3F, 0x84 -> 0x94, 0x2F -> 0x3F (barrel, tick 0x96 checked in Todus 0x45D3E0), 0x64 / 0x67 -> 0x74 / 0x77, 0x2A -> 0x3A, 0x6E / 0x7E -> 0x7E / 0x8E | fixed s61 (ran) |
| 0x470750 | world_modes_items.cpp | 0x4E -> 0x5E | fixed s61 |
| 0x473CF0 0x474F30 alt models | st1b, st2_actors, props | 0x46 -> 0x56 | fixed s61 (ran) |
| 0x4755B0 0x4757F0 | world_st6.cpp, world_st5_actors.cpp | 0xDD -> 0xF0 (tick 0x35C) | fixed s61 / already via `BridgeCam` (ran) |
| 0x476150 0x479530 st2c boss | world_st2c_boss.cpp | record; 0x6A / 0x6B -> 0x7A / 0x7B | `CameraIs`, already |
| 0x482EEB .. 0x483410 scene1 actors | world_scene1.cpp | record camera | `CameraIs` |
| 0x483F00 bird | world_scene1.cpp | 0x1A -> 0x2A | fixed s61 |
| 0x4842A0 0x484D40 NPC scripts | world_npc.cpp | record camera; NPC path range 0x156..0x15C -> 0x178..0x17E | `CameraIs`; path range fixed s61 |
| 0x484FF0 | world_st3.cpp, world_npc.cpp | 0x93 -> 0xA3 | fixed s61 |
| 0x48A920 0x48B1E0 civilians | world_civilian.cpp | record / script camera | `CameraIs` (s61) |
| 0x48EAD0 players' boat | world_st3_actors.cpp | 0x7C.. -> 0x8C.., 0xF6.. -> 0x112.. | s54 |
| 0x48F050 (two tasks) | world_st4_actors.cpp / world_st5_car.cpp | st5 car 0xCC..0xD2 -> 0xDE..0xE4, paths 0x17A..0x17D -> 0x19C..0x19F | car fixed s61 (ran); the st4 task (cameras 0xAE..0xB2, path 0x173) has **no Todus counterpart** (no push 0x195, no such switch), not changed |
| 0x48F560 lift | world_st6.cpp | 0xDA 0xDB 0xDC 0xEC -> 0xED 0xEE 0xEF 0x104, path 0x182 -> 0x1A4 | fixed s61 (ran) |
| 0x48F930 0x48FB40 0x48FD00 floor bridge | world_st6.cpp | 0xDD 0xDF 0xE9..0xEB -> 0xF0 0xF2 0x101..0x103; 0xEC -> 0x104 | s54; 0x104 added s61 (ran) |
| 0x48FEB0 0x490C50 0x490D00 st1b boss | world_st1b_boss.cpp | 0x2F -> 0x3F, 0xCE -> 0xE0, records | already / `CameraIs` |
| 0x4919D0 0x4935E0 st4 boss | world_st4_boss.cpp | engine sound cameras 0xB9 / 0xC1 -> 0xDB / 0xDC (ticks identical) | fixed s61 (Boss mode only) |
| 0x49F380 | front end / network | no camera id compare of a task | n/a |

## St4 truck (vehicle modes 2..9, s61)
Todus.exe's dispatcher 0x0042DA60 maps the modes exactly like Hod2.exe's 0x00440190 (2 / 9 -> 0x42E170, 3 -> 0x42E3A0, 4 / 7 -> 0x42E4F0, 5 / 8 -> 0x42E760,
6 -> 0x42E9A0). Compared state by state (jump tables 0x42E4D0 / 0x42E740 / 0x42E980):
- **Mode 2 / 9** (truck on path 0x175 -> 0x197, doors): same code, TOD cameras 0xCD 0xCB 0xC4 0xCC. Confirmed in the Arcade run: state 2 -> 3 happens at camera
  0x40C4, tick 250 (= 0xFA).
- **Mode 3** (fade): identical (tick 0x1DF, hold 0xB9 frames).
- **Modes 4 / 7 and 5 / 8**: the path run with the fire (paths 0x198 / 0x199) is identical; **after it TOD does nothing**: the camera wait (HOTD2 state 2:
  camera 0xB9 / 0xC1) and the crash prop animations (states 3..6, props 0x1CC / 0x1CD) are gone, the state only counts up to 7. `Motion4` / `Motion5` now do the
  same in TOD mode (before, state 2 waited forever for a camera id that never ran). Mode 4 keeps the model change at tick 0x38E (TOD: 0x985 = 0x954 renumbered).
- **Mode 6** (Todus 0x42E9A0, 8 states; Hod2 0x4413C0): not ported in either build and never reached: the Arcade run uses modes 2, 3, 4 (chapter 4) and
  Boss mode 7 (Strength, stage 3 scene 29) modes 3, 8, 9. `HOTD2_RUNLOG=1` prints `VEHMODE mode state` the first time each pair runs.

## Open
1. ~~st4 actor 0x48F050 (cameras 0xAE..0xB2)~~ **closed (s67, 2026-11-16)**: a full Arcade chapter 4 run (`--arcade 4`, warp 16, autotype, `HOTD2_RUNLOG=1`) from the first scene to the boss never spawns it (`ACTOR26ST3` line absent; the run passes stage 3 scenes 12..14 and 23, truck modes 2/3 and the boss at camera 0x40DB). TOD's records do not use it; the port code stays for HOTD2 only.
2. Camera **paths** used by other tasks were checked only where they sit in the functions above. `tools/camdiff.py` lists pushes of 0x22-shifted ids:
   world_actors / world_st6_boss / world_st2_actors / world_npc already handle theirs; nothing else was found (a wider path audit, e.g. the
   drill / lesson paths, was not done).
3a. **Boss mode re-run with the current build (s67, 2026-11-16): all ten bosses reach the BOSS MODE report.**
   - Boss 6 (chapter 4 chainsaw boss) with **human-like typing** (`ctl.py autotype --human --cps 7`, real time): visible and attackable the whole fight, 12 words, 1m26. The
     invisible-boss problem only shows with fast / error-free typing, so this boss must always be tested the human way.
   - Bosses 1-5 and 7-10: in-game `HOTD2_AUTOTYPE=1` at `HOTD2_WARP=8` (4-75 s each; boss rush 10 = 7m32 game time, lives kept). Quiz bosses 4 / 5 need the right answers: ctl state prompts now
     carry `quiz` / `right` and `ctl.py autotype` types only the right head's answer (before it typed wrong heads and was dead after 13 characters). Boss 4 also passed with human typing.
   - Recipes (scratch, not in the repo): `bossrun.sh N` (human typing, real time) and `bossfast.sh N` (warp 8 + autotype), both with `HOTD2_CAMLOG/RUNLOG/SKIPLOG`, polling `report` / `results`.
3. Verification (Boss mode, `--boss N`, warp 8 + autotype, `HOTD2_CAMLOG=1 HOTD2_RUNLOG=1`, all ten bosses run to the end and chain in `--boss 10`):
   - st4 boss (`--boss 6`, stage 3 scene 27): camera 0x40DB; `EngineSound` fires at ticks 395 off, 460 on, 785 off, 810 on, 930 off, 960 on, 1075 off, 1110 on
     = HOTD2's 0x18B / 0x1CC / 0x311 / 0x32A / 0x3A2 / 0x3C0 / 0x433 / 0x456 exactly.
   - st4 truck (`--boss 7`, scene 29): camera 0x40CD at the start (rotation flip of the mode 9 truck), then 0x40DC: engine sound at 240 off, 310 on, 500 off,
     520 on, 700 off, 760 on, 900 off, 960 on = 0xF0 / 0x136 / 500 / 0x208 / 700 / 0x2F8 / 900 / 0x3C0.
   - Emperor (`--boss 9`, stage 5 scene 19): cameras 0x40F2 then 0x40F5, tasks 0x48F930 / 0x48FD00 / 0x426C30 run; the lift (0x48F560) and the end camera 0x104
     are not part of that fight.
   - The Arcade run showed the car (model 0x145D) in chapter 5 (frames 69941..81154); the lift, desk and lights were not looked at frame by frame.
