# `[0xA377C8]` = scene/script state (s104, Ghidra + raw byte scan)

Source: Ghidra project `~/ghidra-todus` (Todus.exe sha256 5bc22670...). The project is only partly analysed
(1264 functions, `--no-analyze`): Ghidra's xrefs showed ONE writer; a raw byte scan found five. For callers of
a function use `refbox-tools/xref_calls.py EXE HEXADDR` (E8/E9 rel32 scan) and `refbox-tools/call_args.py EXE ADDRS`
(bytes before each call = pushes). Do not trust Ghidra "no xrefs" in undefined code.

It is NOT a pause flag. It is the current state of the script/scene machine, with sub-state `[0xA377D0]`.
Pending copies: `[0xA377CC]` (state), `[0xA377D4]` (sub).

- `0x40E2B0(state, sub)`: stores pending CC/D4, then `jmp [0x5973E4 + (state*9+sub)*4]` (handler table, 9 subs per state).
- `0x40E2D0(state, sub)`: same but writes the active C8/D0 too (callers: init 0x40C980 -> (0,0); 0x40C9C9 -> (1,1);
  0x40DDD6 keeps the state, sets sub from the player slot (`[0xA12E24 + slot*0x8C]`); 0x49B9A4, 0x4A7D56, 0x4A7E3D -> (1,3)).
- Commit point `0x40C8E8`: end of a frame function copies pending CC/D4 -> C8/D0 (`mov [0xA377C8], eax`).
- `0x44E572`: reset to 0/0 (with the other scene globals).

Writers of **state 2** (gameplay): `0x40DE10(slot)` = "enter gameplay for player slot": queues (2, `[0xA12E24+slot*0x8C]`),
sets `[0xA377E0]=3`, `[0xA0EF90]=0`. Table pointer to it at `0x5A1A24`.

Writers of **state 1** during play: `0x44F3C0` (unconditional) and `0x44F490` (conditional on a script flag test)
= script opcode handlers (`[0xA379E8]` is the script instruction pointer, `[ip+4]` the sub-state). Both also clear
bit 0 of `[0xA12B4C]`/`[0xA12944]`, set `[0xA12DAC]=0x40B310`, `[0xA0EF90]=1`, advance ip by 8 and decrement `[0xA0FCA4]`.
Opcode table entry for 0x44F3C0 at `0x5A1B10`.

Consequence for the CPU brain (task 0x4A5E40): `[0xA377C8]==1` is a scripted scene stretch (a script opcode ran
and gameplay has not been re-entered with 0x40DE10), not a pause. The 186/395 etc. samples with state 1 inside
long word stretches are script-driven, so the port's equivalent is whatever its event/script step does while
an opcode 0x44F3C0/0x44F490 is active; compare when the port's scripts enter/leave that state vs the original.

Superseded by the section below; was open: which script opcodes' events run mid-chapter with state 1 (map the table around 0x5A1A24/0x5A1B10 to opcode
numbers and to the chapter event lists), and how long each stretch lasts in frames.

## s104 part 2: opcode numbers, dispatcher, and the port gap

- Script dispatcher loop `0x44E94E`: `op = [ip]` (`ip = [0xA379E8]`, 8 bytes per instruction), `call [0x5A1A4C + op*4]`,
  repeats until `[0xA39BE0] != 0` (yield). Table 117 entries (index 0 and unused ones = nop `0x40B310`).
- **op 49 = `0x44F3C0`**: unconditional state 1 (sub = `[ip+4]`), continues.
- **op 50 = `0x44F450`** (contains `0x44F490`): sets yield `[0xA39BE0]=1`; if for BOTH player slots
  (`[0x5B8550 + 20*short[0xA12742]]`/`short[0xA12746]>0` and the same with `0xA1294A`/`0xA1294E`) the condition holds, enters state 1
  (sub = `[ip+4]`), clears yield, continues; else keeps yielding and retries next frame.
- Per-frame task `0x40CA10`: calls the state handler `[0x5972E0 + state*4]`, then the per-player callbacks (`0xA12F50`, stride 0x1A4).
- Command ring `0x40CA80` (16 entries at `0xA39DE0`, read idx `0xA0FDE8`, write idx `0xA3CB48`): entry word `+4` = group<<4 | index selects
  the scene tick fn `[ [0x5A1A30 + group*4] + index*4 ]` into `[0xA12DAC]`, 8 args go to `0xA12E24..`. (group 1, index 7) = `0x40DE10`
  = enter gameplay (state 2). So state 1 -> 2 happens when a script op / event queues that command.
- **Port gap (first reading, REFUTED by the measurement below):** the port's brain input `paused` is `World::paused` (`0x009A1A00`, the player's Start pause), NOT `[0xA377C8]==1`
  (`world_typing_vscpu.cpp`: `vsCpu->step(views, frame, paused, ...)`; `typing_vscpu_driver.cpp` passes `slotFlag20=false`).
  The original resets the CPU's WAIT counter (`obj[0x132C]=0`) every frame of state 1; the port never does except through the
  hand-made `SceneFlags` (chapters 2 and 4 only). The s100 stretches with state 1 (186/395, 160/766, 209/209, 359/541 samples,
  chapter 1) therefore have no port counterpart: the port's CPU keeps counting WAIT there and locks more often.
- Next: (a) find which TOD event-script ops 49/50 sit in each chapter's event list (importer data, port event_runner uses HOTD2 op
  numbering, TOD ops map through the importer) to derive a per-scene "state 1" flag; or (b) measure on the original per chapter
  when state 1 starts/ends relative to event frames (`poll_s100c.py` already logs it) and feed that to `SceneFlags`.

## s104 part 3: measurement, the state-1 hypothesis does not explain the lock gap

Original on refbox, THOMAS, chapter 1, autotype human, warp 4, `refbox-tools/poll_s104.py` (log: `refbox-tools/s104_ch1_state_log.txt`,
every change of state/sub/word-present/CPU-lock with the frame counter). Window = first gameplay frame to the last word, 12798 frames:

| state | word present | frames | share |
|---|---|---|---|
| 1 (sub 3, scripted walk between encounters) | no | 4949 | 38.7 % |
| 1 (sub 3) | yes | 448 | 3.5 % |
| 2 (gameplay; sub 4/6/7) | no | 5025 | 39.3 % |
| 2 | yes | 2376 | 18.6 % |

- 9 CPU locks, all in state 2 with a word = **3.8 per 1000 eligible frames** (earlier runs: 3.0). Lock stretches are short (2-6 frames, one ~35).
- State 1 starts right after a kill (sub 3). The 8 stretches with state 1 AND a word (7-103 frames) are the dead zombie's ghost word
  (lives ~90 frames, see s103). So the original brain is paused during exactly the frames a port ghost word would exist, and the port's
  "no word" reset is equivalent. This also explains why the s103 ghost rule RAISED the port's locks (it gave the port a ghost without the pause).
  Do NOT retry the ghost rule unless it also pauses the brain for those frames.
- Port (s103 logs, THOMAS ch1, `vscpu eligible` lower bounds 1100-2100 frames, 15-35 CPU selects per run) => roughly 10-16 per 1000
  eligible frames, i.e. 3-4x the original's rate **per eligible frame**, while the port's eligible frames are not more numerous than the
  original's 2376. So the gap is in how often an eligible frame yields a lock, not in missing pause time.
- Open: (1) count port locks and eligible frames exactly like `poll_s104.py` (same definition: CPU slot `0x836040 != -1` rising edge, word present
  in state 2) so the ratio is not a lower bound; (2) the raise rate: original raises every `200/P3` frames of `obj[0x1324]` but only while
  the WAIT counter runs, check whether the port's counter also stops during the original's slot-flag 0x20 stretches (the port passes
  `slotFlag20=false` always; s100 saw flag 0x20 in 364 of 1368 samples of one long stretch) - this is now the best remaining candidate.

## s104 part 4: the port now models state 1 (`camera.modeCur == 1`); no effect on locks

No importer work was needed: the port's event runner uses the original's op numbers (0x31 = `camera.StartEvent`, 0x32 = `StartEventReady`
with `PlayersReady()`), and `runner->camera.modeCur/subCur` ARE `[0xA377C8]/[0xA377D0]`. `world_typing_vscpu.cpp` now passes
`paused || camera.modeCur == 1` to the brain (as 0x4A5E40 does) and, with `HOTD2_VSCPU_TRACE=1`, prints `vscpu state fN state= sub= word=`
(same fields as `poll_s104.py`; port log in `refbox-tools/s104_port_thomas_ch1_state_log.txt`).

- The port's timeline matches the original's: state 1 sub 3 between encounters, gameplay 2/4, 2/6, 2/7.
- THOMAS chapter 1, 3 runs, CPU selects: **24 / 28 / 25** vs s103 (no pause) 15-35 (mean ~28). No change. Original: 6-9 locks per chapter.
- So the gap is still ~3x and is not the scene state. Remaining candidate: slot flag 0x20 (port passes `slotFlag20=false`), then the raise cadence itself.

## s105: what sets slot flag 0x20 (`[0x836BCC + 4*slot] & 0x20`, read by `0x4B2980`) - it is NOT the cause of the lock gap

Static (raw E8 scan + objdump of `Todus.exe`; Ghidra was locked, so not used). Only `0x4B2950(slot, value)` writes bit 0x20 (value 0 clears, nonzero sets); no direct writes elsewhere (`0x4B2A1B` clears 0x4C bits only). Args are pushed value first, slot last.

| site | action | context |
|---|---|---|
| `0x4AEC7A/83` | set both slots | stage init `0x4AEC40` (reset at start) |
| `0x497823/2C` | set both slots | state handler `0x4977C0` of the stage-controller task (state table at `0x496EE2`; `0x497790` counts 180 frames then state 6): needs `[0xA39BC0] != 0`, `0x4B2A30(slot)` true (60 calls with no target), `[0xA39BD8]` 5/6, `[0xA39E28] != 4`; it also clears `[0xA39E40] & 0x104`, zeroes `[0xA39E4C]`, decrements `[0xA378C6]` and ends the task (`0x4C0D20`) |
| clears | `0x4B2AAF` (per-slot task creator `0x4B2A90`, callers `0x483813`, `0x4AE6BD`), `0x404415/1E`, `0x404AE4/ED`, `0x4AF25C/65`, state resets in `0x496FBC..0x4975B8` |

Live (`refbox-tools/poll_s105.py`, log `refbox-tools/s105_ch1_flag20_log.txt`, THOMAS chapter 1, original, typing human): in the whole chapter the flag was set ONCE, for BOTH slots, for 241 frame-counter units (t=6287..6528, from `[0xA39E4C]` reaching 10 until the next scene's controller task is created and state 1 starts); only 89 of those units had a word on screen, and no CPU lock fell inside. 7 locks in the chapter, all with the flag clear.
Conclusion: the flag means "this scene's controller has finished, wait for the next scene"; it removes ~90 eligible frames per scene end, i.e. at most about one lock per chapter. It cannot explain the port's 3x lock rate (24-28 vs 6-9). The port has no equivalent signal yet; passing it would change at most 1 lock, so `slotFlag20=false` stays for now.
Remaining candidates: the brain's raise cadence itself (`200/P3` frames of `obj[0x1324]`), and who finishes words first.

## s105: port now passes a slot-flag-0x20 stand-in
`World::Impl::vsCpuSceneCleared` is set by `TypingSceneClear` (event ops 0x43/0x44 with no enemies left, the port's "scene cleared") and cleared on scene change or scene state 1 (next controller task). It is passed as `StepContext::sceneCleared` -> `Brain::tick(slotFlag20)`.
Measured (`refbox-tools/run_s105.sh 4 N`, THOMAS chapter 1, autotype 25 cps, count of trace lines with `select=` non-zero): s104 24 / 28 / 25, s105 20 / 18 / 22. The original has 6-9 locks per chapter, so a ~3x gap remains; the flag is only a partial contributor in the port (the trigger is approximate: it starts at the script's clear, not at `[0xA39E4C]` == 10).

## s105 (continued): raise cadence checked; where the lock gap really is (Ghidra MCP works; `0x4A5E40` itself is not a Ghidra function, `0x4AE410`/`0x4AEB50`/`0x4B32D0` are)
- `0x4AE410` (gameRunning) confirmed in Ghidra: loops the 14 prompt-task pointers `0xA39600..0xA39638`, `0x4AEB50` = tag `0xDC`, returns the byte `[[task+0x24]+0x98]` (word length) of the first non-empty one. The port's `wordExists` and the raise limit `200/P3` match.
- Port locks counted exactly (trace line `vscpu LOCK`, from no target): 19 / 21 per THOMAS ch1 run; retargets are negligible (selects were 20 / 22). So the gap to the original's 6-9 is real, not a counting artefact.
- Original word stretches (`s104_ch1_state_log.txt`, word=1): 34 stretches, 2824 frames, 19 of them >= 40 frames (the lock threshold, `200/5`). Port ch1: 47 stretches, 1583 frames, 15 >= 40. The original has MORE eligible time and still only 7 locks: e.g. stretches of 65, 77, 104 frames in state 2 pass with no lock. A lock in the original is a 1-frame blip of `[0x836040]` exactly 40 frames after the stretch starts.
- So most original brain presses of bit 4 do not result in a lock. Gate found in `0x4B32D0(prompt, slot)` (bit 4 path, game type `[0xA39BD8] != 5`, i.e. the stage): `if [owner(slot)+0x194] & 0x800000: return 0` (before the lock-on routine `0x4B4500(.., mode 1/2)`); flag 0x20 also makes it do nothing. Game type 5 instead compares the prompt's `+0x3C` with the other slot's target `0x496A00(1-slot)`.
- Next: find what sets player-state bit `0x800000` (`[0xA12740+0x208*slot+0x194]`?; poll it with the stretches), and replicate it in the port's CPU lock gate.

## s105: owner-flag 0x800000 hypothesis REFUTED (`refbox-tools/poll_s105b.py`, log `s105b_harry_ch1_owner_flags.txt`)
Original on refbox, HARRY chapter 1 (the 4th opponent = `run.sh 4`, P3=5, lock threshold 40), typing human (autotype), polled `[[[0xA39600+4k]+0x24]+0x20]+0x194` for every live prompt next to both targets. Owner flag values seen: `0x30000001` (274 samples), `0x30000004`, `0x34000804`, `0x30000804`, `0x3000001c`, `0x00400018`, `0x30000025`, `0x38000c12`, `0x38000a12`, `0x0040003c` - **bit 0x800000 is never set**, so the `0x4B32D0` gate is not what blocks the CPU's lock presses. 10 CPU locks in the ~66 s chapter (6-9 expected; same order as the original numbers), long no-lock stretches again with all prompts at `0x30000001`.
Still open: why a 40-frame brain press does not lock in those stretches. Needs a breakpoint view on refbox (gdb on `0x4B29A0`/`0x4B2990` bit-4 writers vs `0x4B4500` return value), counting brain presses vs successful locks per stretch.
