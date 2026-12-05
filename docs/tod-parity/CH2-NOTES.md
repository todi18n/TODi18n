# Chapter 2 (Arcade stage mode 1) parity notes (s80, 2026-11-20)

Worktree `~/projects/hotd2-re-s80`, branch `tod-parity-s80`. Port = `tod` built from this branch with the shipped bank
(`~/dl/hotd2re-1.9-data/hotd2re/game/typing_reference.bank`, already patched by s78: stage mode 1 = 41 bytes). Original = warp-patched
`Todus.exe` (warp=1, autotype=1) under Wine on a private prefix.

## Result in one paragraph

The s78 importer gap (actors 0x25 / 0x18) did **not** leave visible damage in chapter 2: every NPC / rider / civilian scene that the original
showed on the routes I could compare matched. The one real difference found is not an importer problem: the **pub door route sign** (komono
kind 19) was never typed in the port, so scene 7 always went on to scene 8 while the original goes 7 -> 25 (barkeeper with the zombie in the
doorway, Sunset Bridge fly-over, lobby, gargoyle fountain man, LIFE man at the canal). Fixed in `29ee01d` (engine only, **no bank change**).

## Route map of stage mode 1 (event scenes, `HOTD2_EVTRACE=1` prints `ROUTE`)

Routes are decided by `routeBranch` (0x009C88A4 in Hod2, 0x00A395E4 in Todus), written by route signs (komono 14, 19, 25), enemy kills, civilian
scripts (op 0x19) and typing-flow actors. `scene:branch` candidates are the words of the route table (branch 0 / 1 / 2 = candidate 1 / 2 / 3):

| scene | kind | branch 0 | branch 1 | branch 2 |
|---|---|---|---|---|
| 0 | 1 | 11 (alt start) | 1 | |
| 1 | 1 | 2 | | 29 |
| 3 | 1 | 4 | | 30 |
| 5 | 1 | 21 (mansion, worm pit) | 6 (alley) | |
| 6 | 1 | 7 | 17 (clock hall) | |
| 7 | 1 | 8 | 25 (**pub door typed**) | |
| 8 | 1 | 10 | | 32 |

Resulting chains seen: A `5,6,7,8,10,9,28,37` / D `5,6,7,25,27,28,37` (the original's, both runs of the pub) / B `5,21,16,35` / C `5,6,17,18,19,20,35`; the
boss is scene 37 (Hierophant on the bridge) after A and D, scene 35 after B and C.

Debug switch added: `HOTD2_ROUTE=scene:branch[,scene:branch...]` forces the branch where the event runner resolves a kind-1 route (examples:
`HOTD2_ROUTE=7:1` = chain D, `5:0` = B, `6:1` = C). The ctl `state` field `civ` now starts with `sc N v M` (event scene / variant).

## The pub door sign (fixed, 29ee01d)

- Original, read live from the Todus process (`~/s80-work/sign19.py`): the komono-19 object (task fn 0x45B890, shutter with the sign model, `+0x198`
  phase) gets a **typed word** ('Analog', 'Faucet' ... a 6-letter word) while the camera plays path 0x4050 ticks 0x88..0xFA; typing it sets `flags34`
  0x8400000A -> 0xC400000A, the global 0x00A395E4 goes 0 -> 1 and the script leaves scene 7 for scene 25. A RANK A popup appears at the door.
  Every original run (five) took 7 -> 25 (the fast autotype types every word it sees).
- Port: `SetTypingSpawnOrigin` returned early for every komono record with `P0 == 0` ("the constructor's source P0 != 0 check"). That check is real
  (Todus 0x454D9E `cmp WORD [spawn task + 0x1F8], 0`, with `+0x1F8` = sign-extended P0, set by the spawn op 9 handler 0x41FED0 from `[record + 0x24]`) but it
  belongs to the **shared ctor prologue**. Kinds 19, 25 and 56 (the three with flags 8 in the table 0x5B4070 whose case code creates a word post itself,
  `push 0x2AC` at Todus 0x455088 / 0x45512B / 0x45562D) have no such check. The record of the pub door has `P0 = 0`, kind 0x13.
- Kind 19 additionally needs flag 0x200: the camera is in event mode (`modeCur == 1`) during the door shot and the port hides plain flag-8 words
  there (`Describe`, Source 4B1719); the original does not hide this one. (Not checked why; the original camera mode global is unknown.)
- Kinds 25 / 56 only lost the P0 gate; their flags are unchanged and their words were not compared with the original (no chapter-2 scene uses them).
- Not fixed / worth a check: the same P0 gate still applies to kinds 4, 14, 34, 43 (shared prologue, correct) - verified against the ctor code only.

## What was compared with the original (same route, side by side, screenshots every ~1.3 s, warp 1)

Route D (the original's both times) against the port forced with `HOTD2_ROUTE=7:1` (and the natural port run up to scene 7):

| scene | original | port |
|---|---|---|
| Goldman desk, title "The Second Chapter - Muddy", car attack, driver "Thank you for rescuing me" | same | same |
| street / stairs fights, the 10-in-30 corridor mission ("Repel all zombies in 30 seconds") | same | same (zombies bleed green in my original prefix: the original's Blood Color option, not a bug) |
| balloon-head meat, agent on the ground ("What?"), cage cut scene (woman agent over the dead man) | same | same |
| girl "My dad's still inside" | same | same |
| pub: three enemies, bar pan, barkeeper + zombie in the doorway ("My son...", "He's waiting outside"), TV | same | **now same** (before: no barkeeper, scene 8 instead) |
| "We're flying right over the Sunset Bridge" / "Something or someone has... taken... the city" / "Need to hurry" | same | same |
| lobby (rug, green/red blood), hall with the gargoyle fountain man ("What are they?", "What's wrong with this city!!") | same | same |
| canal: man sitting at the door, LIFE case man "Thanks, Sunset Bridge is just ahead" | same | same |
| stairs, square, Amy / Harry / James cut scene ("It seems like Goldman...", "Wait! We'll talk later.") | same | same |
| Hierophant intro: name card, book page | same | same |

Not compared with the original (the original never took them): chain A (scenes 8, 10, 9: tables, Gold Frog, "bridge has been destroyed"
girl / red-jacket woman), B (mansion / worm pit) and C (clock hall). They run unattended in the port (below) but are unverified.

## Open differences found

1. **Boss hint scroll**: in the original, after the Hierophant name card a paper scroll "Only type when the zombie's chest is open." is shown over
   the boss before the fight (frames `oc1/0173`, `oc2/...`). The port goes straight into the fight. The text is not in `word/*.bin` nor in the exe
   (probably baked into a texture / sprite); not found yet. Possibly only shown the first time.
2. Chain A / B / C scenes not compared (see above). Importer report has no unresolved issue in stage mode 1 (`report2.json` issues: one, civilian
   script 67 of mode 6).
3. Hunt (human-like autotype `--human --cps 3 --typo-rate 0.06`, `~/s80-work/hunt2.py ROUTE SEED SECONDS CPS`, 12 runs over the natural routes and
   `HOTD2_ROUTE` = 5:0, 6:1, 7:0, 7:1): no stall in scenes 0..28; seeds 2 / 4 / 6 ended in mode 7 (lives lost). Seeds 5 and 7 (chain B, scene 35) were
   flagged "STALL" (script `98CD58`, camera tick 231, 40 s unchanged) - **a false positive**: the boss fight of scene 35 (Hierophant on the ruined bridge)
   never changes the script pointer or the camera tick, so a slow typist trips the criterion. `HOTD2_BOSSLOG=1` (new, prints the boss state machine every
   30 frames) shows state 5 / 6 / 7 / 9 / 16 cycling and hp falling 210 -> 180 -> 120 in the seed-5 run; with no typing at all the boss kills the player in ~18 s.
   Use hp / boss state as the extra key if the hunt is reused.

## Tools / recipe

- `~/s80-work`: `runport.sh` (private port launch with exit-code log; env passes through), `pcap.py DIR SECS PERIOD` (port screenshots named
  `NNNN_scNNvN_fFRAME`), `ocap.sh DIR SECS PERIOD` (original screenshots), `drive.py 2 2 500 1` (original: pick the chapter on the first select screen,
  cursor starts on 2 after chapter 1), `poke.py N` (original warp), `sign19.py` / `sign19b.py` (poll the original's sign object / word slots),
  `hunt2.py`, `dumprec.py` / `recs2.py` (decode event records from the bank), `HOTD2_BOSSLOG=1` / `HOTD2_CIVLOG=1` (boss state / civilian destruction), `killport.sh` / `killorig.sh` (never `stop.sh` while another half runs).
- Port, route D with the built-in autotyper: `HOTD2_ROUTE=7:1 HOTD2_EVTRACE=1 HOTD2_LIVES=9 HOTD2_WARP=4 HOTD2_AUTOTYPE=1 ~/s80-work/runport.sh --arcade 2`.
- Original: `start_original.sh`, Return x7 (title..mode select..chapter 1), poke warp 8, `drive.py 2 2 500 1` (plays chapter 1 at warp 8, picks chapter 2 on the
  next select screen and sets warp 1), then `ocap.sh`. The original's chapter select cannot pick chapter 2 before chapter 1 is cleared in a fresh prefix.
- Original memory facts: script pointer `0xA379E8` (port address + 0x6D580 in stage 2's scene 7), route `0xA395E4` (s16), word slots `0x8364E4` (14
  pointers), attackers `0xA378C6`.

## Chapter 2 scene 5 key (2026-11-28)
Done: word box (plain flags 8, style 0, 0x200 at frame 0x81, expiry 0xE5), glint light, mesh. The bank was NOT missing barmae: Todus 0x110F maps to HOD2 0x10D2 (typing_model_map identity 4367 -> 4306, same komono_barmae.bin in both games), and 4367 in the port's numbering is an unrelated komono_1 board - drawing 0x110F was the bug. Scale stays 0.4 (verified against an original screenshot: key = ~6% of screen width at the closer camera; looks tiny only while the camera is far). The port requests the komono_barmae file itself at the key (not in the TOD scene list).
