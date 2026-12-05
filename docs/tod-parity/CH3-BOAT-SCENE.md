# Chapter 3 (Arcade stage 3 "Darkness"), the boat rescue scene — parity notes (s78, 2026-11-20)

Worktree `~/projects/hotd2-re-s78`, branch `tod-parity-s78`. Commits `c917de2` (scene stall) and `981a0e5` (importer fix + bank patch tool).
Everything below was measured on the port (`tod`/`play`, `--arcade 3`) and on the original (Todus.exe under Wine, private prefix).

## What the user reported

1. After the first skippable scene the agent on the right of the boat should stay seated and turn his head towards the camera; the port
   made him stand up and move.
2. After killing the last zombie of the NPC boat scene the game never advanced (water moved, the camera did not).
3. Original: one zombie stays on the NPC's boat and attacks him; the second jumps onto our boat and attacks from the front. Port: the second
   zombie lands on the boat, then on the shore, and attacks from the shore. After the zombies are cleared our boat moves towards the NPC boat,
   he turns to us and speaks ("Thank you, I'll open the water gate...").
4. The original takes another route when not every zombie was killed.

## 1. The scene stall (fixed, `c917de2`)

Stuck state read from a live game (ctl `state` → `stall` / `civ`, added in this session):
script at `0x977D98` = op 0x47 `wait_cam_ready`; no live enemies, `running 1`, camera state 3 (tracking) with lock-on slot 2 active, `countA0E8` 1.
The holder is the NPC civilian (skeleton kind 0x24, script blocks at `0x20027BC...`):

- His script advances block by block as his child zombies die (`flags 0x4040004` waits for the children, `cnt20 < children`).
- His later blocks wait for ONE exact camera tick: `CivWait` condition 0x80 = `CameraIs(camPath, waitPath) && camTime == waitTime`, here path `0x408C`,
  ticks `0x500` (1280) and `0x53C` (1340).
- The zombies can only be typed once the camera is back in gameplay mode (tick ~1113). If both die after tick 1340 the block is reached after
  its tick, the tick never comes back, the NPC stays a lock-on target for ever, `camera.settled` stays false, `wait_cam_ready` never completes.

Reproduced deterministically with the human-like autotype at 3 cps (`ctl.py autotype --human --cps 3 --seed 1`); a fast typist (8-12 cps) never hits it.
The original runs the same op 0xA / `CivWait` code (Todus 0x479F20 / 0x48B1E0 equivalents), so a very slow typist could stall it too; we do not know
what the original does when the zombies are killed late (see open items).

Fix: `World::Impl::CivWait` (`world_civilian.cpp`): a block that waits for an exact camera tick which is already past runs once the rail has
ended (`tickMissed = camTime > waitTime && ticksRemaining < 1 && modeCur == 2`). This is a guard, not a measured original behaviour.

## 2. The agents and the boat zombies (fixed in the data, `981a0e5`, needs a patched bank)

### Root cause: the importer

`tools/import_typing_reference.py` converts the reference's event programs to the port's namespace (camera ids + 0x4000, motion ids to the native
id of the identical clip or 0x4000 + id, model ids ...). Two gaps:

1. `typing_actor_schemas.npc_script` (actor 0x25, the agents) stopped at the first end command (`-1` / `0x12`). A script with player-count
   branches is laid out `op 0xA n` ... `end` ... `op 0xA -2` ... `end`: `0xA n` runs the block only when `playersInGame == n`
   (identical in Hod2.exe 0x484790 and Todus.exe 0x479F20), otherwise it skips to the next command with sub `-2`. The branch after the marker
   was never converted.
2. Actor 0x18 (the riders of a vehicle: the zombies on the NPC boat) only had its camera converted. Its parameter layout is the generic enemy one
   (`kind, variant, behaviour, following behaviour`, pointers to motion lists at p+4 / p+8), but the lists — and behaviour 48's jump list
   (floats x z vy gravity, then s16 motion, jump tick, flag tick) — kept the reference's own motion ids.

TOD's motion ids are not the native ids for identical clips (examples from the importer's own match table):
`0x3C8 → 0x39D`, `0x3CB → 0x3A0`, `0x2B6 → 0x28D`, `0x2C6 → 0x29D`, `0x31C → 0x2F3`, `0x2E7 → 0x2BE`, `0x31B → 0x431B` (new clip), `0x30B → 0x430B` (new).
An unconverted word therefore plays a different (HOTD2) clip.

### What the player saw, and why

`playersInGame` (`0xA378C0` in Todus, `World::Impl::playersInGame`) is **0** during these scenes in the original too (read from the live process:
`players 1`, player 0 state 5, value 0 for the whole chapter). With one player in state 5 the engine runs the `0xA 0` branches:

| record | kind | `0xA 1` branch (not run) | what runs instead |
|---|---|---|---|
| `0x9786F4` | 0x3A | follows the boat | `0xA 0`: killed (op 0x12) |
| `0x978678` | 0x39 | killed | follows path `0x0178` + seat 6 → the unconverted word: HOTD2 path 0x178 evaluated at the TOD tick = (146, -39, -911): off the map, the grey-suited agent was invisible |
| `0x978798` | 0x3B (woman) | talks, head turn | sits until tick 0x13F |
| `0x97885C` | 0x3C (James, right seat) | sits | wait camera `0x008C` tick ≥ 0xA0, mouth, blend `0x31B`, `0x30B`, `0x31C`, `0x2E7` — unconverted ids = HOTD2's stand-up / walk clips; converted they are TOD's `0x431B`, `0x430B`, `0x2F3`, `0x2BE` = the head turn |

The same applies to the first boat scene (rec `0x9783A8`, kind 0x39, path `0x0176`): the original shows three people in the boat, the port two.

The jumper (record `0x977FB4`, actor 0x18, kind 5): jump list at `0x978080` = target (-1068.2, -2845.4), vy 1.0, gravity -0.04, motion `0x3C8`,
jump tick 40, flag tick 75. Native `0x3C8` has root motion, which added +z / +x drift to the velocity integration (`Beh48`, `world_st3_vehicle.cpp`):
the zombie ended on the shore (-1062, -2830) and then walked off to (-1044, -2825). With motion `0x39D` it jumps in place and lands exactly on the
target and fights from there.

### Fix

- `npc_script` continues across an end command that is followed by an `0xA -2` marker.
- `typing_enemy_schemas.convert_enemy` handles behaviour 48 (`motion(address+0x10, 2)`, listed in `list_behaviors`); actor 0x18 calls `convert_enemy`.
- Stage event programs change by 263 bytes (modes 0..5; mode 2 = chapter 3: 90 bytes).
- **The engine does not need to change, but the bank does.** Banks need not be regenerated: `tools/typing_bank_stage_patch.py OLD NEW TARGET OUT`
  copies the bytes the importer changed (import twice from the same source: `~/tod-en-src` + `~/s78-work/imp/native`, `--extra-stages 6,8,10,11`,
  before / after the fix). A fresh import from the US ISO differs from the UK-built shipped bank in text and a few constants, so patching is safer.
- Patched development bank: `~/tod-work/bank-ext/tut-ch3fix.bank` (`tut.bank` itself untouched). The shipped `typing_reference.bank` in the release
  data is **not** patched yet.
- Test: `TOD_BANK=~/tod-work/bank-ext/tut-ch3fix.bank tools/pi/local/session/start_port_tod.sh --arcade 3` (session start scripts read `$TOD_BANK`).

Visual check against the original (same frames, `ocap4`/`ocap7` captures): scene 3 ("James, back me up!") — James seated at the right, head turning to
the camera; grey agent front-left, woman behind. Matches after the patch.

## 3. The gate throwers hang the game (found by the user, fixed in `5064293`)

After the boat zombies the camera pans up to the water gate where two thrower zombies stand (stage-3 scene 3 variant 2, records `0x0CEBA308` / `0x0CEBA350`: kind 20, variant 7,
behaviour 33 = thrower, following behaviour 26 = jump). The user killed one, typed the other: the game froze with the main thread spinning (167 % CPU, ctl socket silent).

- Located without a debugger: ptrace-attach the hung process, read RIP and scan the stack for return addresses inside the executable, resolve with `nm` (`/home/user/s78-work/sample.py PID N`).
  RIP = `EnemyBeh26`, the loop is `JumpSetup`'s `while (to[1] < y) { v -= g; ++n; y += v; }`.
- Cause: `Beh33` (`world_st2_enemy.cpp`) ends the throwing sequence with `behaviour = 0x1A; sub = 1;` and a Note "(+0x1374..+0x1380 from P words 4, 5, 6, 8) not modelled".
  Behaviour 26 (`world_st1b.cpp`) reads its target from P words 2..5 (the standalone-jump layout: wait, x, y, z, g). In a 33-record those words are
  `P2 = 5, P3 = 0, P4 = x -1084, P5 = y -19.7`: target (0, 0, -1084), gravity -19.7 → the loop never ends. The real layout of the hand-over: target = (P4, P5, P6) = (-1084, -19.7, -2975.1),
  gravity = P8 = 0.0367, matching the standalone jumpers of the same scene (`0x0CEBA254...`: -1079.6, -19.7, -2975.1, 0.0367).
- Todus: behaviour 26 is `0x4473B0` (same code as Hod2 `0x4581A0`, params at `+0x1394`), behaviour 33 `0x448340` (TOD has an eight-state version of HOTD2's `0x459080`).
  The dispatch table is at `0x5A115C`. The transition's own code in the original was not read; the port copies the words as the old Note described.
- Fix: `Beh33` stores `jumpTo` / `jumpG` / `jumpFromThrower` (EnemyTask), `Beh26` case 1 uses them; `JumpSetup` is capped at 4096 frames and never returns 0 frames.
- Confirmed by the user (2026-11-20): the gate scene passes without hanging. Not reproduced by the autotyper (both throwers die before the sequence ends; with one left the player dies first). Needs a human test: kill one thrower, type the other, or wait
  for the second to finish throwing. **Expected: the second thrower jumps down from the gate towards (-1084, -19.7, -2975.1) (about 57 frames).**

## Camera / path facts worth keeping

- Our boat (`TaskBoat`, path `0x4178`) and the player camera (`0x408C`) both stop at (-1068.5, -2822) / (-1068.5, -2819.8) from tick 1120 in the TOD data (the
  HOTD2 path `0x156` is identical). Only the look-at pans: from (-1110.8, -2842) at 1120 to (-1076, -2983.5) at 1350, following the NPC boat as it sails away.
  So "our boat moves towards the NPC boat" is only true until tick 1120.
- The NPC boat's position over time equals the camera target; it is 34 m away when the zombie jumps.
- Typing is impossible while the camera is in event mode (ticks 1013..1113): `(typingFlags & 0x400) || modeCur == 1` hides the words. Window to kill both zombies
  before the NPC's tick-1340 block: ~227 ticks (3.8 s at 60 fps).
- Original script pointer = global `0xA379E8`; TOD script addresses differ per load (`0x9E4C20` ... `0x9EB3DC` bases), the port's `0x977474` stage start corresponds to the first
  value read after the chapter starts. `0xA378C0` = playersInGame, `0xA39BC0` = players, `0xA12742` = player 0 state.

## Tools added / used

- ctl `state` → `stall` (script pc, running, lives, players, shake, live / attackers / `countA0E8`, camera settled / aimedOnce / state / style / mode / ticksRemaining, lock-on slot mask)
  and `civ` (every civilian task: kind, script block, wait flags, delay, wait path / time, counters, lock slot, camera id / tick). Written to find the stall; kept.
- `~/s78-work/hunt.sh FIRST LAST` (stall hunt with the human-like autotype seeds; must be launched **without** the `s78` tag because `stop.sh` kills tagged processes).
- Original at chapter 3: `$SW/winstall` (symlinks to `~/tod-work/install` + the warp-patched `Todus.exe` + `todi18n.ini` `warp`/`autotype`), `start_original.sh`, four `Return`
  to the chapter select, `poke.py 8` (warp), `drive.py WANT CUR SECS NTH` (name entry + chapter pick on the NTH select screen, which has a 10 s timer), `watch2.py` / `watch4.py`
  (script pointer / players / state / playersInGame from `/proc/PID/mem`), `slowcap.py` (typing capture with a per-key delay).
- Debug switches used during the work (`HOTD2_A25LOG`, `HOTD2_A25POS`, `HOTD2_CIVTRACE`, `HOTD2_JUMPLOG`, `HOTD2_ENMLOG`, `HOTD2_LIVES`, `HOTD2_NOPROPS`, `HOTD2_WAITDBG`) were removed again;
  `HOTD2_SPAWNLOG` / `HOTD2_EVTRACE` / `HOTD2_HITLOG` (existing) are enough to find the same things.

## Verified / not verified

- Verified: stall fix (seed 1 stalled every time before, 15+ seeds pass after, with and without the patched bank); agents and the third agent against the original's frames;
  jump landing = the list target; the importer change touches only stage event programs (a section diff of old / new imports shows no other difference).
- **Not verified / open**
  - The thrower hand-over fix (section 3): the user played the gate scene on 2026-11-20 and it passed without hanging; the second thrower's jump was not compared with the original.
  - What the original does when the zombies are killed late (the user saw "a different route"; the port lets the NPC finish late instead).
  - Where exactly the original's second zombie lands. The data target is 23 m ahead of our (stopped) boat; the user remembers it landing on / at the boat. The jumper's post-landing
    behaviour (`Beh2 → Beh3` approach / attack cycle at z ≈ -2845 .. -2836) was not compared with the original.
  - The same importer gap may exist in other chapters' actor 0x25 / 0x18 scripts: the patch changed 42 / 41 / 90 / 66 / 7 / 17 bytes in modes 0..5. Chapters other than 3 were not compared.
  - The first scene's agents (scene 1 exterior, motions 0x2CD / 0x2CC / 0x2BE idle) were only compared by eye.
  - The shipped `typing_reference.bank` is unpatched.
