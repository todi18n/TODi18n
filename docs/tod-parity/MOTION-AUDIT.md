# Motion-id audit (2026-12-05/06)

Goal: prove the port's animation motion ids against the original. The port's engine code came from HOTD2, whose motion ids differ from Tod_e's.

## Method
- Static: Tod_e has 344 `AnimBlendTo` (0x474f30) and 68 `AnimSetMotion` (0x474ec0) call sites; 137 distinct literals.
- Dynamic: the US `Todus.exe` was patched with a ring-buffer logger (record `{ret u32, kind s16, motion s16, type|tick<<8}`), the port logs the same fields with `TOD_MOTLOG=<file>`. Actor kind numbers agree 1:1, so per-kind motion sets can be compared (original run at warp 16, six port chapters).
- A diff is only a bug when Tod_e proves the id/logic. Random picks, kill timing, hp-dependent rows and route differences are run-dependent.

## Fixed
| commit | what |
|---|---|
| 2abfed01 | hit reactions 0x3F9/0x3FA: shot function reads the constant difficulty byte, per-letter limb hits in every mode |
| f59840d | boss 4/5 stagger ids 0x71/0x75, 0x8A/0x8B |
| 8244724, 898dd2e | hydra heads: Tod_e ctor 0x403730 motions, `rand() % (n+1)` picks |
| 8123119 | behaviour 23 (Tod_e 0x4464D0: P2 == 0xBC plays 0xBD) and 27 (0x446EA0: 0xBB wait pose, 0xB4 jump) |
| d115df9 | actor 0x31 skeleton 0x18 behaviour 34 (Tod_e 0x43FD60): 0x231/0x226/0x21C/0x22E instead of Hod2 0x25A/0x24F/0x245/0x257 |
| b3f18d9 | hits no longer set flags34 bit 27 (it picks the walk motion row; Tod_e 0x442770 callees never set it) |

## Checked, no bug (run-dependent)
- 7: 0x101-0x119 are the Arcade-ending credits dance (credits_roll.cpp); port logs never reach the ending.
- 10: behaviour 25 matches Tod_e 0x446930; 0x206 needs the zombie to survive, 0x412/0x417/0x419 are random death picks.
- 15/16/17/18/20: 0xBA/0xBF/0x18B/0x18D depend on route segment and behaviour row.
- 22, 25: kill timing / wall-jump record (beh 0xE vs 0xF) differ per run.
- 52: scene-mode byte 0x5EC841 picks 0x278 vs 0x28D (Tod_e 0x403F27), port matches.
- 61 (+57/59/60): scripted NPC data from st*evtbl.bin, same data; original run skipped the cutscene.
- 68: frame-parity pick (DAT_00a0d228 & 1) and boss phase 1.
- 36, 42, 47: scripted civilians on the chapter-3 route fork (closed: both games take the same branch, see below).

## Open
- **Chapter 3 route fork: CLOSED (2026-12-06, no engine change needed).** Not a route-logic bug and not an autotype artefact of the port: both games take the same branch in the same situations.
  - Branch 1 (scene 0 -> scene 3): civilian 36's rescue script (event data 0x2002790..) runs op 0x19 `routeBranch = 1` once its attackers are dead. Todus 0x48165E does the same (`mov [0xA395E4], cx`); the killed-by-his-enemy script (0x2002720) has no op 0x19, so the branch stays at its scene-start value 0. Original (Todus under Wine, warp 16, built-in autotype), 5 of 5 runs: 0xA395E4 becomes 1 at event script 0x9E52D4, 0.23 s later the scene changes to 0x9E8C1C and the variable is reset; scene lengths 3.4 s / 3.1 s match the port's scene 3 (2957 frames) / scene 4 (2188 frames).
  - Branch 0 (scene 0 -> scene 1 -> 2 -> 11): the civilian dies and the zombies are typed afterwards. Original: autotype off at script 0x9E5298, back on at 0x9E5318 -> route stays 0, scenes at 0x9E61C0 / 0x9E78A8 / 0x9EE33C, chapter ends at script 0x9EEAD8 = `43 0 4F 42960000 43A50000` (wait_7006), Chapter 3 Result with "Rescued Citizens x3". Port (`TOD_AUTOTYPE_STOP_FRAME=2834 TOD_AUTOTYPE_RESUME_FRAME=3150`): alt script runs at frame 3074, `ROUTE scene 0 -> 1`, then 1 -> 2 -> 11, ends in the same `43 wait_7006` op; scene lengths 4605 / 2822 frames vs 4.66 s / 3.06 s.
  - If typing never resumes after the civilian dies, both games wait forever at `47 31 3` (wait_cam_ready, port 0x977D98 / original 0x9E5318): shared behaviour, not a port stall. The earlier "forced `TOD_ROUTE=0:0` stalls in scene 1" is the same thing (the route is forced while the civilian is still alive).
  - The "original took branch 0 (scene 1 -> scene 7)" in the first audit note came from the logger run's menu-walking driver, not from the original's own behaviour; there is no scene 7 on this route.
  - Motion ids on the branch-0 path (logger run, port): kind 42 = 0x1B7, 0x2BD (exactly the original's set), kind 47 = 0x2D7 0x2D6 0x2D8 0x2D2 0x2D5 0x2D0 (the original's four plus 0x2D5/0x2D0, script-ordered tail the original's short log never reached), kind 36 = 0x284 then 0x283 (killed script). All come from the event data.
  - Recipe: `TOD_WARP=16 TOD_AUTOTYPE=1 TOD_AUTOTYPE_STOP_FRAME=2834 TOD_AUTOTYPE_RESUME_FRAME=3150 tod game --typing --tod-front --seed 1 --arcade 3` (add `TOD_EVTRACE=1 TOD_CIVLOG=1` for the route / civilian logs). Original: chapter select shows chapter 3 after Right x4 from chapter 1 (Right goes 1 -> 6 -> 5 -> 4 -> 3); the 10 s select timer needs the whole key sequence in one script; watch `0xA395E4` (s16 route) and `0xA379E8` (event script pointer) through /proc/PID/mem, autotype byte at `0xA43004`, warp at `0xA43000`.
- Kind 0 `0x42B` (kind-5 record 0xb20 vs kind-0 record 0x7568), unproven.
- Port's look-ahead skip of the 0x2BF block in civilian program A (`CivWait` "tickMissed") not checked against the original.
- Rerun the logger over all six chapters (and the credits) with the fixes; the old logs in `~/motaudit/port` predate them. Direct `anim.motion` writes and track-1 flinch calls are not logged on either side.

## Rerun over six chapters with all fixes (2026-12-06 night)
- Port: `~/motaudit/runall2.sh` (logger worktree build, warp 16, autotype, chapter 3 with the STOP/RESUME recipe), logs in `~/motaudit/port4/`. Original: Todus_motlog.exe on ali, new driver `~/motlog/drive2.py` (the old one pressed Up,Return every 6 s, which walked into the Network menu entry and died at the result screen). Arcade chapter results show two paper dialogs: NAME ENTRY (type a letter, Return) and "Is this name OK?" (NO is the default; Up, Return = YES). The driver detects the paper by three near-white pixels and answers both; one run then covers chapters 1-6, the ending, credits and the attract loop (2701 records, `orig6.bin`). Compare: `compare2.py orig6.bin` -> `cmp4.txt`.
- Result: kinds 0-3, 5, 6, 8, 11-14, 17-20, 23, 32-39, 42, 46-50, 52-55, 57, 59-62, 69-72, 74-76 match the original set (or differ only by the random 0x412-0x417 / 0x3F9-0x3FA picks). The 0x3F9/0x3FA gap is closed.
- Still orig-only (not seen in the port run): kind 7 0x101-0x119, kinds 21 (0xF9 0xFB 0xFF), 66/67 (0xE6-0xE9), 85 (0x93), 58 (0x34F), 22 (0xA 0x138 0x14A), 24 (0x21E 0x228 0x230 0x23F), 25 (0x140 0x146 0x155), 36 (0x285 0x292 0x2AA 0x2BF), 16 (0xBA 0x18B 0x18D), kind 73 (0x58/0x65 vs port 0x60/0x66), port-only kind 68 (0x3B4-0x3BF), kind 76 (0x9B 0xA9 0xAA). The original run includes the ending/credits/attract, so 21/66/67/85/58 are probably credits/demo actors: next step is to log the port through the credits.
