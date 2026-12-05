# Chapters 5 and 6 (Arcade stage modes 4 and 5) after the s78 importer fix — session s82, 2026-11-20

Branch `tod-parity-s82`. Stage mode 4 = chapter 5 "Dawn", mode 5 = chapter 6 "Original Sin" (the final chapter; its end runs into mode 9, the ending
programs, and the result screen). Chapter 6 is locked in a fresh original profile ("CAN'T PLAY" on the select screen), so it was only run in the port.

## Importer gap, second part (important, affects chapters 2, 4, 5, 6)

`typing_actor_schemas.npc_script` followed the `end ... op 0xA -2` marker after s78's fix, but a player-count branch can also end with a
**jump** (op 0xF, target = shared tail) instead of an end op; the code after that jump (`op 0xA -2` marker) was still never converted. 27 such
branches in the reference, in scripts of actor 0x25 in chapters 2 (2), 4 (11), 5 (6) and 6 (8). Fixed in the commit "Importer: an npc script jump
(op 0xF) also ends a player-count branch" (tools/typing_actor_schemas.py, 8 lines).

Effect of the fix (importer old = linux-port 55d08a5, new = this branch, same source data): 96 bytes in stage programs
(mode 1 / chapter 2: 4, mode 3 / chapter 4: 64, mode 4 / chapter 5: 20, mode 5 / chapter 6: 8; no change in chapter 1 and 3). They are:
camera ids (`op 4 sub 1`, `op 0xB`: `0x4000 + id`), motion ids (`op 2 sub -1`: e.g. 916 -> 0x4394, new TOD clips; 858 -> 817 etc., native ids of
the identical clip) and path ids. Before the fix those played the reference's own numbers as HOTD2 ids (wrong clips, waits on other cameras).

Other schemas checked, no further gap found:
* every other end of an NPC script (op -1 / 0x12) is followed by the next record's data, never by a command (walked all 6 chapters + endevtbl);
* civilian programs (`prepare_civilian_bank`, exe-resident, op 0x2D terminator): the bytes not reached by the walk are data tables (floats,
  pointer lists), checked by listing every gap of block 0x50E400..0x512F30 (32 gaps, none looks like a command stream);
* frog (actor 0x11) and the spawner lists (0x1B) have one linear program each; enemy motion lists end at the first value < 1 as in the engine.

## Patching existing banks

```
python3 -I tools/typing_bank_stage_patch.py OLD.bank NEW.bank TARGET.bank OUT.bank
# OLD = import with the linux-port 55d08a5 importer, NEW = import with this branch, both from the same source:
~/tod-work/xvenv/bin/python -I tools/import_typing_reference.py ~/tod-en-src ~/s78-work/imp/native X.bank --model-map ~/tod-en-out/model_map.json --report X.json
```
Done for the shipped bank into scratch only: `~/s82-work/s82.bank` (96 bytes patched, 0 conflicts; `~/s82-work/imp/base.bank` / `new.bank` are OLD / NEW).
The shared banks (`~/dl/hotd2re-1.9-data/.../typing_reference.bank`, `~/tod-work/bank-ext/tut.bank`, `typing_reference.ext.bank`) were NOT touched.
The patches of the other sessions (s79 ch1, s80 ch2, s81 ch4) apply to the same stage programs; chapter 2 and 4 bytes of this fix are in the
same patch, so apply it once after their work, or on top of their patched banks (the tool reports a byte that differs from OLD as conflict).

## Verified

Port, patched bank, `--arcade 5` / `--arcade 6`, autotype at warp 4 (`HOTD2_WARP=4 HOTD2_AUTOTYPE=1 HOTD2_LIVES=5`), poll of `ctl state`
(`~/s82-work/mon.sh`): chapter 5 runs through all sections (1 to 9), chapter 6 runs through to the ending programs and the result screen (stage 9).
No stall in either (one run each; routes are random). Chapter 3 gate/boat scenes were not rerun (s78 verified).

Scene 1 of chapter 5 (opening cutscene, "Our Emperor shall awaken soon, hurry friends", record 0xCEB7510; changed bytes: 0xCEB752C..0xCEB7678):
the original lets the man walk away from the camera toward the sphere (back view in front of the globe) and then shows the title card. Old bank:
he turned to the right and stayed. Patched bank: he walks to the sphere exactly as in the original (frames compared at 0.4 s spacing).

Chapter 6 scene 0 (the door, "At last you've come ... The door of fate shall open"): old and new banks look identical in 0.5 s frames
(the changed bytes there change off-screen / idle clips); not compared with the original (chapter locked).

## Open / not verified against the original

* chapter 5 scene 5 (0xCEB9120 agents' script, camera 229 -> 0x40E5) and scene 7 (0xCEB9ED8, motion 916 -> 0x4394, camera 232): the random route of
  the original run took the other branch (garage + robot boss; the port run took the bridge branch), so these scenes were not seen in the original.
  Scene numbers equal the port's `section` numbers.
* chapter 6 scenes 0, 12, 13, 15: not compared with the original (needs chapter 6 unlocked in the original profile).
* the same fix changes 64 bytes in chapter 4 (s81's lane) and 4 in chapter 2 (s80's lane): not looked at.

## Run recipe

```
cd ~/projects/hotd2-re-s82/tools/pi/local/session; . ./env.sh            # env.local.sh: S=s82 :827 / :828, SW=~/s82-work
export TOD_BANK=$SW/s82.bank HOTD2_WARP=4 HOTD2_AUTOTYPE=1 HOTD2_LIVES=5
./start_port_tod.sh --arcade 5          # or 6; $SW/mon.sh 200 prints section / script changes and "NO CHANGE 60s"
```
Original: `~/s82-work/orig.sh 5 3` restarts Todus on :827 and picks chapter 5 (the select screen starts on chapter 1, Right = previous chapter, 6 is locked;
`drive.py WANT CUR` does `WANT-CUR` Right presses, so CUR = 3 for chapter 5), `ocap.sh DIR SECONDS INTERVAL` takes screenshots.
Scripts `pcap.sh` / `pcap2.sh` (port shots, pcap2 with a section log) take a bank, a DIR (absolute!), seconds, interval, chapter.
