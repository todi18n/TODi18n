# Model-id audit (session s14, 2026-11-08)

## Cause
TOD renumbers about 1,100 of the HOTD2 model ids in its pol model lists (same position in the same-named file, other id,
e.g. `kyoukai_garasu.bin` position 0: native 0x123B -> TOD 21124 = 0x5284). Port code derived from the HOTD2 arcade draws
the native id. With the typing reference active only the TOD lists are marked loaded, so `World::Impl::Draw` silently
dropped the draw (Mdl_Draw 0x00418560: slot not loaded). First symptom: the library window in Arcade chapter 1
(TOD-DIFFERENCES row 11) was black until the zombies smashed it.

## Fix (commits 2577df8, 2986e9d, branch tod-parity-s14)
`World::Impl::TodModel` (src/game/world.cpp) builds, once, a map native id -> TOD id from the exe's per-file lists vs the
bank's `typing_<file>.bin` lists: same-length lists only, only ids that no TOD list contains. `Draw` uses it when the
native slot is unloaded and the TOD slot is loaded. Fixed in a 20-minute run: the window, its shards, 75 boss2 models,
a few player3/player4 models.

## Tools
- `HOTD2_SKIPLOG=1 play ...`: prints each skipped model once (`SKIP model N (0xN) frame F fn TASK`) to stderr.
- Grouping a log by TOD/native file and task: see "Reproduce" below (the scripts lived in `~/s14-work`, not committed).
- Native id -> TOD id table offline: zip `pol_parse.pol_files()` lists with `typing_bank_io.read_bank()['resources']`
  (kind 0, name `typing_<file>.bin`, field 4 = model list).
- Original-side gotchas: `local_arcade_capture.py` stalls on the Chapter 1 result NAME ENTRY. Send Return, then
  "Is this name OK?" needs Up then Return (YES), then Return for the next cut scene.

## Remaining skips (577 distinct models, ch.1-3 autotype run)
- Most are one-frame floods (10-30 unrelated models at frames such as 2428, 17026, 7359, 15508, 25491): scene
  transitions, the original skips them too. Harmless.
- Sequences with no TOD equivalent (a TOD list never contains these natives); no defect seen in port screenshots:
  | task | models | scene | observation |
  |---|---|---|---|
  | 0x449910 | zstin.bin 8215.. (100) | leaping zombie (the monkey), ch.1 | **fixed (s17)**: these are the 50-frame morph cycles of the two hands (nodes 8 / 5, native 0x2016 / 0x204A); TOD has one static model per hand (bindings kind 25), so the monkey had stumps. `Actor31Node` now draws the bound hand |
  | 0x432AF0 | char_adv00.bin 2919.. (86) | ch.2 "Need to hurry." cut scene | no missing fire seen; white bar on the agent is the DC keyboard (intended) |
  | 0x43FA60 | logan/curien/... 4679..4732 (type 0x12 animation) | ch.1 woman by the crate | woman drawn and animated |
  | 0x43F5C0 | mouse.bin 4997..5006 (rats) | ch.1 | **not a defect**, see "Rats" below |
  | 0x4668A0 | eff_izumi.bin 4292.. | ch.3 canal | nothing visibly missing |

## Rats (resolved, s14 2026-11-09)
Not a missing-model bug. TOD keeps HOTD2's file number 221 for `mouse.bin` (no `typing_mouse.bin`; the bank only holds files TOD
re-listed), so the event requests it natively: port log (`HOTD2_SKIPLOG=1` now also prints `POLREQ op file frame typing`) shows
`op 52 file 221` at frame 2758 and `op 53 file 221` (unload) at frame 3308. The rat actors (spawned ~2758, 600-frame life) are drawn
the whole time; the skips at 3308..3320 are only their last frames after the script's unload. The original does open
`pol/mouse.bin` in Chapter 1 (strace -f -e trace=openat on the wine process: opened once, after stage start), and the task code is
identical, so it has the same tail. Nothing to fix; a visual rat comparison was not made (they are small).

## Open
1. ~~Rats~~ resolved, see "Rats".
2. Fountain (eff_izumi): compare with the original.
3. "Need to hurry." cut scene: port shows the agent in the street; the original's first frames show an empty street
   with only the caption. May be timing; needs frame-aligned comparison.
4. Only chapters 1-3 of the autotype run were covered; the remaining ~40 single-model skips were not looked at.

## Reproduce
```sh
cd tools/pi/local/session && HOTD2_SKIPLOG=1 ./start_port.sh --tod-front
python3 -I ../../ctl.py --sock ~/<work>/ctl.sock autotype --seconds 1500   # then grep SKIP ~/<work>/play.log
```

## Pol files the original loads by itself (s54, 2026-11-14)

Found with `HOTD2_SKIPCOUNT=1` (counts how long a model keeps being skipped: a one-frame skip is a load race, thousands of frames
are a missing file) and a Wine `+file` trace of the original's full Arcade run at warp 32 (todi18n `wine/WARP.md`, `warp_launch.sh`).

- The original opens whole stage families (`st1_1`, `st3_08`, `st5_01b`, `st6_01`, ...) and `etc_1_05` (the chapter 3 speedboat) although
  its own event scripts never request them (checked: `st[1-6]evtbl.bin` hold no op 0x52 for `etc_1_05`, `st5_01b`, `st1_1`; they do for
  `komono_boat` and `water_boat`). The engine loads them when a model of the file is first needed.
- The port only loaded what the scripts asked for, so actors drawing such models (the chapter 3 boat vehicle 6711, the chapter 6 table and
  stage props, chapter 1 `st1_1` 6911, ...) drew nothing for the whole chapter.
- Fix: `World::Impl::OnDemandPolFile` (world.cpp): a draw of an unloaded model requests its native pol file once per stage, for the files
  listed there (every persistently skipped file that the original also opens), unless a script requested or released that file in this
  stage (the rats' tail frames after their unload stay as the original has them). `HOTD2_SKIPLOG=1` prints `ONDEMAND pol file N ...`.
- Not covered: files the original does not open (`frog_gold`, `item_dia`, `komono_unga`, `char_adv00..04`, `buyo`, `komono_tokeidai`: HOTD2
  actors that TOD replaces; they stay invisible), and the chapter 2 agents' boat after the script's `komono_boat` unload (13435).
- TOD ids (s54, effa3e0): `OnDemandPolFile` also handles a TOD model id (>= 0x2200). `typingReference.ModelFile(model)` gives its prepared file;
  only `typing_etc_1.bin` (65865) and `typing_etc_2.bin` (65875), the chapter 2 boat vehicles, are loaded this way, and not when a script
  requested that file. This is separate from the native `kFiles` list. Whether it also fixes the agents' boat after the `komono_boat` unload
  (13435, listed above as not covered) was not re-checked.
- Item id 16 (random item roll, Todus.exe 0x004674F0) is a separate fix, see `TypingOriginalRollItem`.

## The players' boat and the chapter 3 cutscene cameras (s54)

Chapter 3's cutscenes put the two agents in the speedboat; in the port they hung in the air (and the boat was missing from the close-ups).
The agents ride the players' boat (`TaskBoat`, 0x0048EAD0), which sits on a camera path chosen by the camera id. Todus.exe 0x00485A80 is the same
task with camera ids 0x10 higher and paths 0x22 higher (0x7C -> 0x8C, path 0x156 -> 0x178; 0xF6..0xF8 -> 0x112..0x114, path 0x199 -> 0x1BB; jump
table 0x00485E5C, byte table 0x00485E84). The importer keeps identical cameras under their HOTD2 ids but gives the changed cutscene cameras
0x4000 + the TOD id, which `TaskBoat` did not know, so the boat stayed where it was last placed. `TaskBoat` now maps those ids back to its cases and
uses the TOD paths. Found by following the actor's removal (`HOTD2_DRAWLOG=<model>` prints the draws of one model and their task).

## Chapter 6: Goldman's room desk (s54)

In the original Goldman sits behind a black marble desk in a leather chair (st5_02 model 3382, with 3366 the chair and 3384 a second
desk piece), on the st6_01 floor. The port drew him crouched in the air. The desk is the "floor bridge" actor (`TaskBridge6`, 0x0048F930
state 6, drawing 0x1915 / 0xD36 = 3382 / 0x9A8). Todus.exe 0x004868D0 is the same task with camera ids 0xF0 / 0xF2 / 0x101..0x103 for HOTD2's
0xDD / 0xDF / 0xE9..0xEB and the camera paths 421 / 422 for 387 / 388 (table 0x00517140). The importer gives the changed cutscene cameras
0x4000 + the TOD id, so the port never recognised them and never placed the actor; it now maps them (`BridgeCam`) and uses the TOD paths.
Found by painting the texture files one colour each in a copy of the original's install (the floor turned red = st6_01, the desk and chair
cyan = st5_02) and rendering the candidate models offline (`tools/pol_render.py`).

## Debug switches added in s54 (2026-11-14)
- `HOTD2_SKIPCOUNT=1`: how long each model keeps being skipped (one frame = load race, thousands = missing file).
- `HOTD2_DRAWLOG=<model>`: draws of one model and their task. `HOTD2_DRAWDUMP=<frame>`: every model drawn in that frame (132ac82).
- `HOTD2_SPAWNLOG`: spawn records read (132ac82). `HOTD2_SKIPLOG=1` also prints `TEXREQ` lines (b90bd5b) and `ONDEMAND pol file` lines.
- `HOTD2_RESLOG`: chapter result draw state (b90bd5b).

## Related, not a model-id issue: chapter result page (s54, 2a7e02c)
Chapter 5's result page showed only the portrait and gauge because the sky dome and stage pieces of the last scene were drawn in front of
the page's far-depth atlas pieces. The page now hides the stage's last scene (`world_typing_results.cpp`, `world.cpp`).

## Open (updated 2026-11-14)
- Items 2-4 above still stand (fountain, "Need to hurry." timing, chapters 4-6 single-model skips; chapter 6 desk/boat were found via
  on-demand loading, so rerun the autotype run past chapter 3 with `HOTD2_SKIPCOUNT=1`).
- HOTD2 actors TOD replaces (`frog_gold`, `item_dia`, `komono_unga`, `char_adv00..04`, `buyo`, `komono_tokeidai`) stay invisible.

## Full autotype re-run at warp 4 (s61, 2026-11-14, linux-port 5d0f9bb)
`--arcade` with `HOTD2_WARP=4 HOTD2_AUTOTYPE=1 HOTD2_SKIPLOG=1 HOTD2_SKIPCOUNT=1`; ran through all chapters to the final report (frame ~249k,
about 1011 distinct skipped models, 445 skipped >= 64 times). `SKIPN` lines print at powers of two, so n is a lower bound.
Persistent skips (thousands of frames) that need a look; file = HOTD2 pol file of the native id (`game/Hod2.exe` tables):
| models | file | frames | note |
|---|---|---|---|
| 6086 | garasu.bin (79) | 1295..36105, n >= 65536 | chapter 1 glass. `ONDEMAND pol file 79` ran at frame 1295 and again at 76584, yet the model keeps being skipped: the load does not help (TOD id renumber, or the file is not what the draw needs). Worth checking first |
| 1937, 1968..2022 | boss6.bin (209) | 69941..86324, n >= 16384 | boss 6, fn 0x428CD0, 56 models (a morph cycle); file 209 is in `kFiles` but no `ONDEMAND` line for it, so the on-demand path never fires (script-requested earlier and released?) |
| 6710 | komono_boat.bin (100) | 26340..34394, n >= 4096 | chapter 2 boat; on demand at 26340 but still skipped 8000 frames |
| 6630, 6632 | komono_2.bin (90) | 25758..27977 | on demand at 25758, skipped about 2000 frames |
| 4277..4290, 4276 | frog_gold / item_dia | 6388..56476 | known, TOD replaces these actors |
| 2640 / 3056 / 2278..2295 | dolam / owl / cat | 9240..23543 | chapter 1-2 props, not looked at |
| 54, 55, 6035..6038, 43 | char_adv04 / car_1 (32 / 71) | 11085..81411 | shared ids; car_1 is the chapter 1 car |
| 655..712 | boss1q / boss1z (201/202) | 13745..14768 and 2386..2641 | boss 1 pieces, short bursts |
Everything else is bursts below 1024 frames at scene transitions (the original skips them too). Not yet compared against the original
(`HOTD2_DRAWLOG=<model>` and a frame-aligned shot per entry is the next step).

### Follow-up on the three top entries (s61, from the same play.log, POLREQ lines)
All three are tails after a script's own unload, not missing files, so nothing was changed:
- **6086 garasu (file 79)**: the script loads it at 1295/1296, unloads at 4736, reloads at 9121, unloads at 15263, reloads at 17193 / 26466,
  unloads at 31753, ... The 65k skipped draws (about 6 per frame) fall in the unloaded windows (4736..9121, 15263..17193, 31753..36105 are about
  10.7k frames). The on-demand load at 1295 is correct; later windows are the script's decision, like the rats.
- **komono_boat 6710 (file 100)**: loaded 26340, unloaded 30300, skipped until 34394 (the chapter 2 boat drawn after its unload; this is the
  known 13435 tail, listed under "Not covered"). **komono_2 6630/6632 (file 90)**: unloaded 27466, tail until 27977.
- **boss6 1937/1968..2022 (file 209)**: loaded 69467, unloaded 69762 (a 300-frame boss 6 cut scene), skipped 69941..86324. The drawing task is
  `TaskActor2D` (0x00428CD0, the stage 5 opening skeleton 0x4C, `world_st5_actors.cpp`). It kills itself when `camera.camId == P s16 6` and
  `tick >= P s16 8`. The port keeps it alive about 16k frames, i.e. that condition probably never matches: **hypothesis, not checked** that the
  record's camera id is one of the cut scene cameras TOD renumbered (importer: 0x4000 + the TOD id), the same class of bug as the boat and the
  bridge desk. It draws nothing while file 209 is unloaded, but would draw a ghost if the file is loaded again (103781, the real boss) before the
  task dies. Check: log `a.record.ParamS16(6)` and the camera ids seen at 69762..86324; the Todus.exe counterpart of 0x00428CD0 shows which id it tests.

### s60's open items, answered (s61, 2026-11-14; see MODEL-ID-SKIP-SURVEY.md and CH2-BOSS-BRIDGE.md)
s60 fixed the chapter 2 boss bridge planks (raft record carries TOD id 6036, `SourceModel` maps it) and listed garasu, dolam and the
0x1F02 draw as unchecked. The warp-4 run on top of that fix shows:
- **garasu (0x17C6)**: the skips are the script's unload windows, see above. s60 saw "first frame 575, chapter 2" only because the first skip log
  line of a model is global; the model is chapter 1's glass.
- **dolam 0xA50 / 0xA55 (task 0x46A580 / 0x46AD20, a barrel and its pieces)**: the script unloads file 75 (and 94) at frame 9240, the end of the
  chapter 1 boss cut scene (TOD cameras 0x403A / 0x403F, variant 1). A barrel task from the street (fixed at -646 -8 -478) is still alive and draws
  once per frame for 4000+ frames, invisibly. The camera (-636 0 -512 and later further away) does not show that spot in the screenshots taken
  (frames 9262 and 9914), so nothing visibly missing. The original's trace opens `dolam.bin` once in chapter 1 and not again before chapter 2,
  consistent with a script-controlled unload. Not compared frame by frame.
- Debug switch added: `HOTD2_SKIPPOS=<model>` prints, every 120th frame, the world position, task fn, camera position/id/tick and variant of a
  skipped model's draw (this is how the barrel was located).
- Still unchecked from s60's list: 0x4533F0 / znsam2 0x1F02 (frame 136 on), komono_7 at 0x46D850.

### boss6 skeleton actor: hypothesis confirmed and fixed (s61)
`HOTD2_ACTOR2DLOG=1` (prints, once a second, the camera id the kill condition sees) showed `wantCam DE wantTick 0` while the cameras ran 0x40DD,
0x40DE, 0x40DF, ... 0x40E5: the record names TOD's camera 0xDE, the importer's id for it is 0x4000 + 0xDE, so `cam == P s16 6` never matched and
the stage 5 opening skeleton (`TaskActor2D`) lived to the end of the stage (frames 69762..~88000). `TaskActor2D` now also accepts 0x4000 + the id.
Re-run at warp 8: the actor dies at camera 0x40DE and the 56 boss6 models (1937, 1968..2022) no longer appear in the skip counts (they were
16384+ skipped draws each). Same bug class as the players' boat and the bridge desk: any actor that tests a camera id from a TOD-imported record
should be checked for it; `grep -n "camera.camId" src/game` lists the candidates (not done).

## Camera ids (s61): the same-class sweep
Moved to `CAMERA-IDS.md` (complete ledger of every function that reads the camera id, how it was derived from Todus.exe, what is fixed and what is open).
The first pass of this sweep (CameraIs for record cameras, the 0x2F barrel) is part of it.

## Skip review against Todus.exe (s67, 2026-11-16)
Full Arcade warp-16 autotype run of the current build (`HOTD2_SKIPLOG/SKIPCOUNT`, first pass < frame 260k), top sustained skips, each drawing task paired with its
Todus.exe function by mnemonic shape (a throwaway script on top of `tools/bossdiff.py`'s `load` / `functions`; ratio of the best Todus match in brackets):
| skipped models (file) | task | Todus counterpart | finding |
|---|---|---|---|
| 6826 (file 100), 6710 (100) | 0x467290 lamp pieces / 0x467080 lamp (kind 8, chapter 2) | 0x459DB0 / 0x459BA0 (0.97 / 0.99, only epilogues differ) | identical code. File 100 is loaded 9813, unloaded 12338, loaded again later; the lamp tasks outlive the unload (they die after 12 variant changes, same in Todus) and draw invisibly, and **after the next load of file 100 the stale pieces draw again at their old spot** (-134 -20 -1517, seen with `HOTD2_DRAWLOG=6826`, now printing the position). Same in the original by code; not seen on screen (spot is off camera). No change |
| 6174 (file 99) | 0x473CF0 hanging prop (stage 2 scene 14) | 0x465850 (0.95) | file 99 unloaded at 24458, tail 8192 skipped draws. **Checked, no difference that matters:** Todus keeps both hit sounds (`0x2116A9`, `0x361BA9`, via 0x495920 instead of HOTD2's 0x41CFD0; `props.cpp` already pushes both); what the mnemonic diff showed as "deleted" are the pad-rumble calls `0x420810(3 / 4, 0x14)` (an empty function in the PC build, "not ported" in `props.cpp`) and HOTD2's extra draw behind the global 0x9CA08C (a HOTD2-only mode). So the earlier worry about a sound the original lacks is void |
| 3056 (file 222, owl) | 0x448A80 | 0x436440 (0.98) | same code, script unload tail |
| 6035 / 54 / 55 (file 32, car_1 / char_adv04) | 0x433A10 (actor 0x33 state 2, static model) | 0x4222A0 (0.90) | Todus kills the task through `0x4371D0` (the port: `0x409CC0`) on the same condition; only the kill helper differs, fine |
| 0x467E50 (6036 / 6037 ...), 0x46C570 (garasu), 0x4533F0 (znsam2 0x1F02), 0x48FE90 | | 0x45A940 (0.99), 0x45F240 (0.95), 0x4425A0 (1.0), 0x48B330 (1.0) | same shape: tails after script unloads |
| 0x46D850 (komono kind 44, pots) | | 0x45FFD0 (0.95) | **Todus has no variant-change lifetime** (the `cmp [0x9A2BB0]` / `+0x197` counter of Hod2 is gone). **Fixed s67**: in TOD mode (`typingReferenceActive`) `TaskKomono44` skips `AreaLife`; the pots now live until the stage ends (before: killed after `life` = 4 variant changes, chapter 1 frame ~3556..4114+). Checked with `HOTD2_DRAWLOG=4196`: drawn from frame 135 to the end; from frame 4086 the model's file is unloaded by the script, so the pots are not visible any more either way (only a reload would show them), no visible change expected |
| 4277..4290 (frog_gold / item_dia) | 0x471FA0 | none | HOTD2-only actors, TOD replaces them (known) |
Conclusion: the persistent skips of the Arcade run are script unload tails of code that matches Todus; no missing model file. The hanging-prop hit effects match; the pots' lifetime (0x46D850 vs 0x45FFD0) is aligned with Todus.
