# Chapter 4 (Arcade stage mode 3, "Despair") parity check against the original (s81, 2026-11-20)

Port = `tod` build of `tod-parity-s81` (from linux-port 55d08a5) with the shipped, ch3-patched bank
(`~/dl/hotd2re-1.9-data/hotd2re/game/typing_reference.bank`). Original = warp-patched Todus.exe under Wine (private prefix).
**No engine or importer difference was found for chapter 4; nothing was changed except the debug switch below.**

## What was checked

1. **Static importer audit** of `st4evtbl.bin` (survey script: walk every scene/variant like `import_typing_events.py`, list actor records).
   Actors present: 0x10 civilians (13), 0x13 trucks (7), 0x19 Strength boss (4), 0x24 background (4), 0x25 NPC agents (24), 0x26/0x2B/0x46/0x52
   (1/1/19/4), 0x30/0x31 enemies (89/13), 0x41 komono (49), 0x44 props (14).
   - All 24 NPC (0x25) scripts, followed through `0xA n ... end ... 0xA -2` markers and `op 0xF` jumps, compared reference vs the shipped bank:
     every op 2 / 3 motion and every op 0 / 1 / 4 / 0xB camera operand is CHANGED (converted); the only unchanged operands are
     `op 1 sub 2 [-1|108]` / `op 4 sub 2 [-1]` (wait for anim tick, not ids). So the ch3 importer fix covers chapter 4 completely.
   - Enemy records: (behaviour, following) pairs in this stage: 1/0, 1/255, 15/0, 17/1, 17/15, 26/0, 30/0, 33/0 (x2: thrower, covered by the
     s78 beh33 -> 26 hand-over), 36/1, actor 0x31 beh 18 / 20. All are in `typing_enemy_schemas` sets (no motion list left unconverted).
   - Scenes the normal Arcade route visits: scene 0 (variants 1..6), 1 (1..3), 2 (1..8), 23 (1, 2: boss + truck). Scenes 3..22 (where most NPC
     and lizard records live) are **not reachable on the Arcade route in either build** (both go (2,8) -> (23,1)).
2. **Unattended runs** (`ctl.py autotype --human`, seeds 1..3, 6-9 cps, 2-5 % typos, `HOTD2_LIVES=9`): scenes 0..2 and the boss (23,1) pass without
   a hang every time. The "stalls" the hunt reported were not hangs: the autotype losing the boss sentence (prompt stays half typed), the Game
   Over result book (mode 7) and a CONTINUE screen after a death in the lizard scene (section 33, second try). No CivWait / camera-tick stall.
3. **Route / scene order, original vs port** (script pointer logging; original: `0xA379E8`, file offset = ptr - 0x9E4980 for st4; port:
   `state.stall.script`, offset = ptr - 0x977400): identical scene sequence (0,1) .. (0,6), (1,1) .. (1,3), (2,1) .. (2,8), (23,1), (23,2)
   (pointer-identified in the original by matching 16 bytes at the pointer against `st1..6evtbl.bin`, see `idptr.py` idea below).
   Scene durations at the same (in-engine autotype, warp 1) speed agree within a few seconds (original 118 s to (23,1), port 110 s).
4. **Screenshots side by side** (scenes 0,2 NPC, 0,4, 1,1, 1,2 agent at the cage, 1,3 "MISSION: repel all zombies in 30 seconds",
   2,1 .. 2,8, 23,1): same cameras, same agent placement and pose, same mission card, same enemy types. The HUD differences in the
   shots (item boxes only in the port, PERFECT counter 99 in the original) are run history: the original run came through chapters 1-3.
5. **Rescued citizens**: original run x3 (450 pts). Port with the in-engine autotype (`HOTD2_AUTOTYPE=1 HOTD2_WARP=4`): 3 per run in every
   repetition (kinds 0x36, 0x48, 0x55, camera ticks ~631 / ~910 / ~640); a slow human-like typist (12 cps ctl autotype) gets only x2, because a
   citizen dies when the attackers are not killed in time (no bug).

## Debug switch added

`HOTD2_RESCUELOG=1` prints `RESCUE total N kind K tick T` to stderr on each rescue (`world_civilian.cpp`, civilian script op 0x2C).

## Open / not verified

- Boss (23,1) and the truck scene (23,2) were only compared for scene order / duration, not frame by frame (see BOSS4-DIFF.md, CAMERA-IDS.md).
- Scenes 3..22 (alternate route) were not reached by the original's autotype; the port has them but a compare needs a forced route.
- `--arcade 4` in the port restarts chapter 4 after the result screen (observed 6 repeats at warp 4); not looked at (outside the lane).

## Recipe

```
# port
cd ~/projects/hotd2-re-s81/tools/pi/local/session
HOTD2_LIVES=9 HOTD2_AUTOTYPE=1 ./start_port_tod.sh --arcade 4        # in-engine autotype; add HOTD2_WARP=4 for speed
python3 -I ../../ctl.py --sock ~/s81-work/ctl.sock state              # section, stall.script, civ (camera id / tick)
# original: ./start_original.sh, 4x Return (3 s apart) to the chapter select, Return on chapter 1, poke warp 16 ($SW/poke.py), let chapters 1..3
# run, poke warp 1 when chapter 4 starts (chain3.py detects it from the script pointer), log the pointer (omap2.py) + screenshots.
```
Scratch scripts: `~/s81-work` (hunt4.sh stall hunt, survey.py static audit, chain3.py/run_orig.sh original driver, ppoll.py port poller, sheet.py montages).

## s85: do the 64 bytes of 1be504c (op 0xF branch continuation) matter? (2026-11-21)

**Answer: only with BOTH players in the game (2P). In 1 player (P1 or P2 alone) not one of the 64 bytes is ever executed, so s81's claim
"chapter 4 fully converted" was right for everything it could see and the normal 1P route is unchanged.**

- s81's audit (`survey.py`) stopped at `op 0xF` (`if op==0xF: break`) and so never looked at the tail after the following `0xA -2` marker. It
  used the right bank (shipped, ch3-patched = "old"). s82's fix converts exactly that tail.
- The 64 bytes sit in 9 actor-0x25 (NPC agent) records: scene (0,2) x2 (13 bytes), (3,1), (4,2) x2, (23,1) x2 (boss scene, 18 bytes), (25,1) x2
  (3, 4, 25 are the alternate route). Reachable on the normal route: scene (0,2) and the boss scene (23,1).
- Engine semantics (`world_npc.cpp` op 0xA: unless `playersInGame` == sub skip past the next `0xA -2`; 0 = P1 only, 1 = P2 only, 2 = both):
  record layout is `0xA 1: end` / `0xA 0: jump to the shared script` / tail (or the mirror image). The tail with the changed ids runs only for
  `playersInGame == 2`. `tools/layout-probe/ch4_npc_branch_walk.py` walks every 0x25 script per player count: players 0 -> 0 changed commands,
  1 -> 0, 2 -> 58 (needs pefile stub: it sets `sys.modules["pefile"]`).
- Visible with both players: scene (0,2) opening cutscene. Old bank keeps the TOD camera id 180 / motion ids 910-914 unconverted, so the camera
  looks at the agents' legs and the arm motions are wrong; new bank frames both agents like the original's 1P shot (same camera angle, same wall).
  Port 2P (`ctl enter2` right after start, `--arcade 4`, same autotype, shots at matching camera ticks):
  `ch4-2p-scene02-old-vs-new.png` (left old, right new) vs original `ch4-original-1p-scene02.png`.
  The original in 2P was NOT run (needs two Wine keyboards); the claim "new matches the original" rests on the 1P original framing plus the
  fact that the new ids are the importer's conversion of the original's own ids (`ref` = TOD's `st4evtbl.bin`).
- Boss scene (23,1) tail (camera 198/199/200/211, motions 747..892) is the same class of change; not screenshotted.
- Same change affects 2P in chapters 2 (4 bytes), 5 (20), 6 (8) only.
