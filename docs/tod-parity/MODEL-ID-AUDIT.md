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
- `TOD_SKIPLOG=1 play ...`: prints each skipped model once (`SKIP model N (0xN) frame F fn TASK`) to stderr.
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
  | 0x4668A0 | eff_izumi.bin (HOTD2 ids 4292.., Tod 4353..) | ch.2 plaza fountain (not ch.3) | **resolved (2026-12-08)**: drawn in stage 2 scene 14, see "Fountain water effect" |

## Rats (resolved, s14 2026-11-09)
Not a missing-model bug. TOD keeps HOTD2's file number 221 for `mouse.bin` (no `typing_mouse.bin`; the bank only holds files TOD
re-listed), so the event requests it natively: port log (`TOD_SKIPLOG=1` now also prints `POLREQ op file frame typing`) shows
`op 52 file 221` at frame 2758 and `op 53 file 221` (unload) at frame 3308. The rat actors (spawned ~2758, 600-frame life) are drawn
the whole time; the skips at 3308..3320 are only their last frames after the script's unload. The original does open
`pol/mouse.bin` in Chapter 1 (strace -f -e trace=openat on the wine process: opened once, after stage start), and the task code is
identical, so it has the same tail. Nothing to fix; a visual rat comparison was not made (they are small).

## Open
1. ~~Rats~~ resolved, see "Rats".
2. ~~Fountain (eff_izumi)~~ resolved 2026-12-08, see "Fountain water effect": the chapter 1 fountain water is `eff_funsui.bin`, not
   `eff_izumi.bin`, and the port draws it like the original. The frog scene's model-id defect (`Actor11Init`, motion 0x141 instead of 0x165) was
   fixed in 39fef2d. Reproduce: `--arcade 1`, type until scene 1 variant 9, stop typing until the first life is lost (the woman is dead by
   then), type again.
3. ~~"Need to hurry." cut scene~~ timing only (user, 2026-12-08); the chapter 2 agents' boat is fine too.
4. ~~Chapters 4-6 / remaining skips~~ resolved 2026-12-08, see "Skip survey".

## Open (updated 2026-12-08)
Nothing in this audit is open ("Skip survey > Left" only lists the known invisible actors). The old "Open (updated 2026-11-14)" list that followed
the s54 sections is answered by the survey below.

## Reproduce
```sh
cd tools/pi/local/session && TOD_SKIPLOG=1 ./start_port.sh --tod-front
python3 -I ../../ctl.py --sock ~/<work>/ctl.sock autotype --seconds 1500   # then grep SKIP ~/<work>/play.log
```

## Pol files the original loads by itself (s54, 2026-11-14)

Found with `TOD_SKIPCOUNT=1` (counts how long a model keeps being skipped: a one-frame skip is a load race, thousands of frames
are a missing file) and a Wine `+file` trace of the original's full Arcade run at warp 32 (todi18n `wine/WARP.md`, `warp_launch.sh`).

- The original opens whole stage families (`st1_1`, `st3_08`, `st5_01b`, `st6_01`, ...) and `etc_1_05` (the chapter 3 speedboat) although
  its own event scripts never request them (checked: `st[1-6]evtbl.bin` hold no op 0x52 for `etc_1_05`, `st5_01b`, `st1_1`; they do for
  `komono_boat` and `water_boat`). The engine loads them when a model of the file is first needed.
- The port only loaded what the scripts asked for, so actors drawing such models (the chapter 3 boat vehicle 6711, the chapter 6 table and
  stage props, chapter 1 `st1_1` 6911, ...) drew nothing for the whole chapter.
- Fix: `World::Impl::OnDemandPolFile` (world.cpp): a draw of an unloaded model requests its native pol file once per stage, for the files
  listed there (every persistently skipped file that the original also opens), unless a script requested or released that file in this
  stage (the rats' tail frames after their unload stay as the original has them). `TOD_SKIPLOG=1` prints `ONDEMAND pol file N ...`.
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
uses the TOD paths. Found by following the actor's removal (`TOD_DRAWLOG=<model>` prints the draws of one model and their task).

## Chapter 6: Goldman's room desk (s54)

In the original Goldman sits behind a black marble desk in a leather chair (st5_02 model 3382, with 3366 the chair and 3384 a second
desk piece), on the st6_01 floor. The port drew him crouched in the air. The desk is the "floor bridge" actor (`TaskBridge6`, 0x0048F930
state 6, drawing 0x1915 / 0xD36 = 3382 / 0x9A8). Todus.exe 0x004868D0 is the same task with camera ids 0xF0 / 0xF2 / 0x101..0x103 for HOTD2's
0xDD / 0xDF / 0xE9..0xEB and the camera paths 421 / 422 for 387 / 388 (table 0x00517140). The importer gives the changed cutscene cameras
0x4000 + the TOD id, so the port never recognised them and never placed the actor; it now maps them (`BridgeCam`) and uses the TOD paths.
Found by painting the texture files one colour each in a copy of the original's install (the floor turned red = st6_01, the desk and chair
cyan = st5_02) and rendering the candidate models offline (`tools/pol_render.py`).

## Debug switches added in s54 (2026-11-14)
- `TOD_SKIPCOUNT=1`: how long each model keeps being skipped (one frame = load race, thousands = missing file).
- `TOD_DRAWLOG=<model>`: draws of one model and their task. `TOD_DRAWDUMP=<frame>`: every model drawn in that frame (132ac82).
- `TOD_SPAWNLOG`: spawn records read (132ac82). `TOD_SKIPLOG=1` also prints `TEXREQ` lines (b90bd5b) and `ONDEMAND pol file` lines.
- `TOD_RESLOG`: chapter result draw state (b90bd5b).

## Related, not a model-id issue: chapter result page (s54, 2a7e02c)
Chapter 5's result page showed only the portrait and gauge because the sky dome and stage pieces of the last scene were drawn in front of
the page's far-depth atlas pieces. The page now hides the stage's last scene (`world_typing_results.cpp`, `world.cpp`).

## Open (as of 2026-11-14, superseded by the survey at the end)
- Items 3-4 above still stand (item 2 is resolved, see "Fountain water effect"; "Need to hurry." timing, chapters 4-6 single-model skips; chapter 6 desk/boat were found via
  on-demand loading, so rerun the autotype run past chapter 3 with `TOD_SKIPCOUNT=1`).
- HOTD2 actors TOD replaces (`frog_gold`, `item_dia`, `komono_unga`, `char_adv00..04`, `buyo`, `komono_tokeidai`) stay invisible.

## Full autotype re-run at warp 4 (s61, 2026-11-14, linux-port 5d0f9bb)
`--arcade` with `TOD_WARP=4 TOD_AUTOTYPE=1 TOD_SKIPLOG=1 TOD_SKIPCOUNT=1`; ran through all chapters to the final report (frame ~249k,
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
(`TOD_DRAWLOG=<model>` and a frame-aligned shot per entry is the next step).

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
- Debug switch added: `TOD_SKIPPOS=<model>` prints, every 120th frame, the world position, task fn, camera position/id/tick and variant of a
  skipped model's draw (this is how the barrel was located).
- Still unchecked from s60's list: 0x4533F0 / znsam2 0x1F02 (frame 136 on), komono_7 at 0x46D850.

### boss6 skeleton actor: hypothesis confirmed and fixed (s61)
`TOD_ACTOR2DLOG=1` (prints, once a second, the camera id the kill condition sees) showed `wantCam DE wantTick 0` while the cameras ran 0x40DD,
0x40DE, 0x40DF, ... 0x40E5: the record names TOD's camera 0xDE, the importer's id for it is 0x4000 + 0xDE, so `cam == P s16 6` never matched and
the stage 5 opening skeleton (`TaskActor2D`) lived to the end of the stage (frames 69762..~88000). `TaskActor2D` now also accepts 0x4000 + the id.
Re-run at warp 8: the actor dies at camera 0x40DE and the 56 boss6 models (1937, 1968..2022) no longer appear in the skip counts (they were
16384+ skipped draws each). Same bug class as the players' boat and the bridge desk: any actor that tests a camera id from a TOD-imported record
should be checked for it; `grep -n "camera.camId" src/game` lists the candidates (not done).

## Camera ids (s61): the same-class sweep
Moved to `CAMERA-IDS.md` (complete ledger of every function that reads the camera id, how it was derived from Todus.exe, what is fixed and what is open).
The first pass of this sweep (CameraIs for record cameras, the 0x2F barrel) is part of it.

## Skip review against Todus.exe (s67, 2026-11-16)
Full Arcade warp-16 autotype run of the current build (`TOD_SKIPLOG/SKIPCOUNT`, first pass < frame 260k), top sustained skips, each drawing task paired with its
Todus.exe function by mnemonic shape (a throwaway script on top of `tools/bossdiff.py`'s `load` / `functions`; ratio of the best Todus match in brackets):
| skipped models (file) | task | Todus counterpart | finding |
|---|---|---|---|
| 6826 (file 100), 6710 (100) | 0x467290 lamp pieces / 0x467080 lamp (kind 8, chapter 2) | 0x459DB0 / 0x459BA0 (0.97 / 0.99, only epilogues differ) | identical code. File 100 is loaded 9813, unloaded 12338, loaded again later; the lamp tasks outlive the unload (they die after 12 variant changes, same in Todus) and draw invisibly, and **after the next load of file 100 the stale pieces draw again at their old spot** (-134 -20 -1517, seen with `TOD_DRAWLOG=6826`, now printing the position). Same in the original by code; not seen on screen (spot is off camera). No change |
| 6174 (file 99) | 0x473CF0 hanging prop (stage 2 scene 14) | 0x465850 (0.95) | file 99 unloaded at 24458, tail 8192 skipped draws. **Checked, no difference that matters:** Todus keeps both hit sounds (`0x2116A9`, `0x361BA9`, via 0x495920 instead of HOTD2's 0x41CFD0; `props.cpp` already pushes both); what the mnemonic diff showed as "deleted" are the pad-rumble calls `0x420810(3 / 4, 0x14)` (an empty function in the PC build, "not ported" in `props.cpp`) and HOTD2's extra draw behind the global 0x9CA08C (a HOTD2-only mode). So the earlier worry about a sound the original lacks is void |
| 3056 (file 222, owl) | 0x448A80 | 0x436440 (0.98) | same code, script unload tail |
| 6035 / 54 / 55 (file 32, car_1 / char_adv04) | 0x433A10 (actor 0x33 state 2, static model) | 0x4222A0 (0.90) | Todus kills the task through `0x4371D0` (the port: `0x409CC0`) on the same condition; only the kill helper differs, fine |
| 0x467E50 (6036 / 6037 ...), 0x46C570 (garasu), 0x4533F0 (znsam2 0x1F02), 0x48FE90 | | 0x45A940 (0.99), 0x45F240 (0.95), 0x4425A0 (1.0), 0x48B330 (1.0) | same shape: tails after script unloads |
| 0x46D850 (komono kind 44, pots) | | 0x45FFD0 (0.95) | **Todus has no variant-change lifetime** (the `cmp [0x9A2BB0]` / `+0x197` counter of Hod2 is gone). **Fixed s67**: in TOD mode (`typingReferenceActive`) `TaskKomono44` skips `AreaLife`; the pots now live until the stage ends (before: killed after `life` = 4 variant changes, chapter 1 frame ~3556..4114+). Checked with `TOD_DRAWLOG=4196`: drawn from frame 135 to the end; from frame 4086 the model's file is unloaded by the script, so the pots are not visible any more either way (only a reload would show them), no visible change expected |
| 4277..4290 (frog_gold / item_dia) | 0x471FA0 | none | HOTD2-only actors, TOD replaces them (known) |
Conclusion: the persistent skips of the Arcade run are script unload tails of code that matches Todus; no missing model file. The hanging-prop hit effects match; the pots' lifetime (0x46D850 vs 0x45FFD0) is aligned with Todus.

## Fountain water effect (2026-12-08)
The water of the chapter 1 fountain is **`eff_funsui.bin`** (native pol file 53, Tod file 59; 50 models 4146..4195), not `eff_izumi.bin`.
- Port: scene 3 (the fountain, reached by scene 1 variant 9 -> branch 0 -> scene 10 -> scene 3) requests Tod pol file 59 at its first frame
  (`POLREQ op 52 file 59`) and releases it about 340 frames later; the screenshots show streams falling from the upper basin.
- Original (same route, Todus.exe at warp 1): streams fall from the upper basin as well. Compared by eye on screenshots of the same scene, not
  frame-aligned; the frogs and the kills differ because the typing timing differs.
- `eff_izumi.bin` is Tod pol file 61 (native HOTD2 file 55) with 10 models. **Ids: Tod 0x1101..0x110A = 4353..4362; HOTD2 0x10C4..0x10CD = 4292..4301.**
  The TOD bank has no `typing_eff_izumi.bin`, so the Tod exe's own table applies (id-list ptrs 0x508688, counts 0x508F20). Earlier revisions of this
  note gave the HOTD2 ids (4292..4301) as Tod's; in Tod 4292 is another model (a gun-like prop in the model viewer). The 10 models are frames of a
  water-spray animation (same 12-sided fan plus angled quads, texture indices rotating; textures `tex/eff_izumi.bin`, 10 x 64x64 VQ ARGB4444,
  texture ids 963..972). View one: `model_viewer game --model 4353 --yaw 35 --pitch 30`.
  The earlier finding "never requested, drawn or skipped" (ch.1 / ch.3 autotype runs, the ch.1 fountain route) was made while looking for
  4292..4301 and the wrong chapters; those runs never reached its user.
- **Where it is used (resolved 2026-12-08):** komono kind 10 (type 0x41 spawn record, param byte 1 = 10; Tod ctor `FUN_004543e0` case 10 sets model
  0x1101, life 2; task `FUN_00458e80` = `TaskKomono6`, wraps 0x110A -> 0x1101). One record in `st2evtbl.bin` (0x8e64, pos -1044 2 -1300),
  spawned by stage 2 scene 14 variant 10 (script 0x97fba0; variant 9 does `load_pol 61` first) and scene 21 variant 8 (script 0x986b68).
  Kind 6 is the same task with `eff_funsui` (0x106F..0x10A0, the ch.1 fountain). Stage 2 = chapter 2.
- **Route to scene 14:** scene 0 -> 11 -> 12 -> 13 -> 14 (scene 0 kind-1 route branch 0, "alt start"). It is taken when the zombie on the car hood
  is *not* typed (no typing in scene 0 in the original gave 0 -> 11 as well); typing it gives branch 1 -> scene 1 (pub door chain). `TOD_ROUTE=0:0`
  forces it in the port.
- **Port check:** `--arcade 2` with `TOD_ROUTE=0:0 TOD_WARP=1 TOD_AUTOTYPE` (ctl autotype): `POLREQ op 52 file 61` at the start of variant 9, then
  `DRAW model 4353 .. fn 4668A0 pos -1044 2 -1300` every 9 frames for ~360 frames (frames are run-dependent), unload (`op 53 file 61`) right after;
  the only `SKIP 4353/4354` lines are the 2 frames after the unload (same tail as the rats). Original (patched Todus, same route, autotype on
  after scene 0): same scene, the spray is visible in the original and in the port (user, 2026-12-08, from the stills).
- **Fit:** the fountain is meshes 27-30 and 33 of stage model 6332 (0x18BC, `st2_04.bin`), centred on the same x/z as the record; the spray (about
  20 x 9 x 17) sits inside the basin (about 30 x 13 x 30). Viewer: `model_viewer game --model 6332 --only 6332:27,28,29,30,33 --also "4353@-1044,2,-1300"`.
- 0x4668A0 (`TaskKomono6`) draws the 0x106F.. (kind 6, `eff_funsui`) and 0x1101.. (kind 10, `eff_izumi`) sequences. Its comment mentions
  0x10C4..0x10CC, which are the HOTD2 ids of the same models as 0x1101..; the code never starts there because Tod's ids are shifted.

How to reproduce the route in each build:
- Port: `TOD_EVTRACE=1` prints `EV f=<frame> sc=<scene> v=<variant>` and `ROUTE` lines (scene 1 v9 starts at about frame 4618 at warp 8, the
  branch is decided when it ends); `TOD_ROUTE=1:0` forces the branch for a quick look. The faithful route: `tools/pi/ctl.py autotype
  --stop-when "s['civ'].startswith('sc 1 v 9')"`, wait until `s['stall']['lives'][0]` drops, then `autotype --stop-when "s['civ'].startswith('sc 3')"`.
  Stopping at a fixed frame (`TOD_AUTOTYPE_STOP_FRAME`) did not work: the woman had not died yet and the rescue branch was taken.
- Original: `wine/warp_launch.sh 8 1` (hotd2 `local_arcade_capture.py --start` with a pause file for the menus), then poll `/proc/PID/mem` of Todus.exe:
  game mode `0xa39bd8` == 6, stage `0xa0ef88` == 0, scene `0xa0fbf4` == 1, variant `0xa0fbd0` (steps 1..9; found by logging word changes around the
  scene word). At variant 9 write warp_n `0xa43000` = 1 and auto_on `0xa43004` = 0, wait for `0xa123c8` to drop (the only 16-bit word in
  0xa00000..0xa60000 that went 3 -> 2 while the zombie attacked; probably player 1's lives, but the HUD still showed three lamps, so unverified),
  then auto_on = 1. Scene 10 and then scene 3 follow. The scripts lived in `~/izumi-work` (not committed).

## Skip survey, all chapters (2026-12-08)
One Arcade run per chapter (`--arcade N`, `TOD_WARP=16 TOD_AUTOTYPE=1 TOD_SKIPLOG=1 TOD_SKIPCOUNT=1 TOD_MODREQ=-1`, 260k frames; chapter 6 to 175k, its
result). Note: `--arcade N` runs only chapter N and then repeats it (the earlier "all chapters" runs were chapter 1 looping). The `SKIP` line now
ends in `pol <Tod pol file of the id> tod <typing-prepared file or -1>`; `TOD_MODREQ=<id>|-1` prints single-model requests (`MODREQ op 50|51`).
`tools/skip_survey.py LOG...` classifies each skipped model at its last skip: **tail** (the script released the model or its file last, the
original draws nothing then either), **never** (never requested), **loaded** (requested, still skipped).

| chapter | distinct skipped | sustained (>= 64) and not a tail |
|---|---|---|
| 1 | 235 | `char_adv04`, `frog_gold` (both known, TOD replaces these actors) |
| 2 | 508 | `frog_gold`, **`eff_boss5` 2918 (fixed)** |
| 3 | 192 | **`komono_4` 6956..6973 = the enemy wake (fixed)** |
| 4 | 178 | `frog_gold` |
| 5 | 348 | `char_adv04`, **boss beam 4730..4761 and boss hit effect 570..584 (both fixed)** |
| 6 | 152 | none |

Everything else (about 90 % of the sustained skips) is a draw after the script's unload (a tail), and the 20-40 brief skips per chapter at
frames 135/136 and scene changes are load races. Wrong first guesses to avoid: a file-level check alone calls the civilians' hair
(`etc_komono_*`, `etc_oyaji_kao`, ids 4634..4671, 4049) "never loaded", but the stage scripts request those models one by one (op 0x50 / 0x51), so
they are tails too (model 4656: loaded 4758, released 5258, reloaded 5303, ...).

Found and fixed (HOTD2 ids that Phase 3 had not converted):
- **Chapter 5 final boss beam** (`TypingFinalBeam`, Tod_e 0x0046EC50): models 0x12C5 / 0x12C6 / 0x12E5, the port had the HOTD2 0x1279 / 0x127A /
  0x1299 (`door_1`, `etc_1`, `curien` ... in TOD, never loaded, so the beam was invisible). Drawn now from frame 16988 of the run.
- **Effect table** (`EffectDefinition` in `effects.cpp`, Tod_e `FUN_00411DE0`): types 1 / 0x33 and 0x63 are 0x94B..0x960 (port 0x91A..0x92F), 5 / 0x37
  0x929..0x934 (0x8F8..), 6 / 0x38 and the default 0x935..0x94A (0x904..), 0x50 0x262..0x270 (0x23A..0x248, `door_1` / `zabat_hod1`: the chapter 5
  boss's hit effect was invisible), 0x61 / 0x62 start at 0x1384 (0x1388). Types 1 / 5 / 6 / 0x33 drew other `common.bin` / `cat` models before (no skip,
  so they never showed up in the logs): the chapter 4 boss's hit effect (0x33) is one user.
- **Zombie `znkager` hair attachment** (`EnemyDrawNode` case 0x20E6, Tod_e 0x00441D60): 0xB9D (`znkage_dam.bin`), the port drew 0xB66, an
  `eff_boss5` piece that is not loaded in chapter 2.

- **Chapter 3 wading wake** (`world_st3_enemy.cpp`, task 0x4083D0, Tod_e 0x0041302F `add edi, 0x1D3D`): the 50 frames are 0x1D3D.. in `water.bin` (loaded in
  chapter 3); the port had 0x1B2C.. (`komono_4` in Hod2, never requested, so the wake never showed). Drawn now (model 7500 at frame 19408 of a run).

Left:
- `char_adv04` (704..761, 54, 55, 43, 6215..6218) and `frog_gold` stay invisible as before; the original never opens those files.

### Full Arcade pass and the original's file trace (2026-12-08, after the wake fix)
`--arcade` without a chapter, `TOD_WARP=16 TOD_AUTOTYPE=1`, all six chapters to the final report (frame 121k, files of every chapter loaded):
923 distinct skipped models, of which 62 + 8 sustained and not a tail, all known or explained: `char_adv04`, `frog_gold` (TOD replaces these) and
**`eff_1` 2974..2981 / 5251.. / 7537.. (task 0x432AF0, the burning object of actor type 0x27)**.
- `eff_1` (pol 48) is requested by three scene scripts of `st2evtbl.bin` (0xD38, 0xF48, 0x10F0) and released by one (0x13F4, which also releases files
  loaded by the script at 0x304 that the port runs at the chapter 2 start). The script at 0x304 does not load file 48, so the fire frames of that scene
  are skipped. **The original does the same:** a Wine `+file` trace (`WINEDEBUG=+file`, warp 16, autotype, `local_arcade_capture.py --start`) of an Arcade
  pass shows, after `stage1.bin` / `st1_02.bin` / `player_gold.bin` / `eff_shop.bin`, the group `car_1, znsam2, hito_oyajiaa, etc_oyaji_kao, garasu,
  komono_kanban` (the port's group at frame 476) and no `eff_1.bin`; the original opens `eff_1.bin` only in chapter 1.
- The `eff_1` ids 2974..2981 are also in the lists of `char_adv00` / `char_adv04` and in the player files' bank lists: a release of any of those frees the
  shared slots even while `eff_1` is loaded (the pol file release frees all of its slots), so "loaded but skipped" for them is not a bug.
- `tools/skip_survey.py` now counts a release without an earlier load as "never" (the script releases files the original loads by itself), and
  `TOD_MODREQ=<id>` also prints `MODREL` for the pol release that clears that model's slot.
- Not a skip, but found with the trace: the original opens 87 pol files that the port never loads (all runs together), mostly menu / ad /
  stage-geometry files (`bg_adv*`, `tod_*`, `st_adver*`, `st1_01*`, `st2_*`, `st3_*`) that the port handles another way, plus a few that could be content the port
  does not draw at all (it cannot show up as a skip): `curien`, `samson`, `komono_0`, `hito_man2`, `hito_galjk`, `boss5c..h`, `boss*_hod1`, `zabat_hod1`, `logan_hod1`,
  `char_adv00..07`. Not looked at.

### Forced-route survey and the original-only files (2026-12-08)
The earlier runs all took the route that perfect typing takes. `TOD_ROUTE=scene:branch,...` forces the branches of the kind-1 route scenes
(`event_runner.cpp`); the route graph is in Tod_e (`kRouteTable` 0x005E45B0, 4 words per scene). 29 runs (4 / 9 / 3 / 5 / 2 / 6 for chapters 1-6, every
route edge at least once, `--arcade N`, warp 16, 200k frames) visited all reachable scenes except 15 (ch. 1), 36 / 38 (ch. 2), 2 / 11 / 12 / 14 (ch. 3),
24 / 26 (ch. 4), 8 (ch. 5), 14 / 16 / 18 (ch. 6): mostly end-of-chapter and failure scenes. `TOD_DRAWSEEN=1` prints each model id the first time it is drawn.
- **Fixed:** `st2_07` (pol 280, model 5108, the scene model of komono kind 1, task 0x46E3A0, from frame 12157 on routes `... 7:1,8:2 ...`): no script requests it and
  the original opens it on its own, so it joins the on-demand list (`OnDemandPolFile`); drawn 9034 times afterwards.
- **Same as the original by script:** `hito_baba` / `hito_kao_baba` (ch. 1 scene 13 entered from scene 4: the load is in scene 12's script, the 4 -> 13 branch skips it),
  `komono_shop` (116, one load / two releases in `st2evtbl`), `komono_unga` (known, TOD replaces it). `hito_man2` (ch. 3 route 0:0) and `hito_galjk` (ch. 2 routes 3, 6, 7)
  are loaded and drawn on the routes that request them.
- **Not drawn in Arcade by design:** `curien`, `samson`, `*_hod1`, `st_adver*`, `bg_adv*`, `tod_*` (menus, boss select, attract mode: opened by the original at start-up and
  around the menus, never drawn in the port's runs). `st3_08` and `st6_01b` models are drawn through the stage path (cull draws, task 0x401260).
- **Closed (2026-12-09):** `komono_4` model 6910 was the HOTD2 shell casing (task 0x485F00): Tod_e's task body (0x0047AF30) only updates and kills, never draws, so the port's draw is gone.
  `etc_1_03` (pol 332, model 6242, a broken cabinet from a chapter 2 scene record, task 0x467E50) is no script's request: 332 joins the on-demand files (route 9: drawn from the next frame, no skips). Not confirmed on the original's own trace.

### Full Arcade pass after the last fixes (2026-12-09)
`--arcade` without a chapter, warp 16, `TOD_AUTOTYPE=1`, `TOD_SKIPLOG=1 TOD_SKIPCOUNT=1 TOD_MODREQ=-1`, `python3 -I tools/skip_survey.py play.log`: 875 distinct skipped models,
687 of them unload tails or brief load races (under 64 skips); 0 skips for 6242 / 6910. The 70 sustained non-tail models are all known classes: `char_adv04` (HOTD2 actors TOD replaces;
tasks 433A10, 48FE90, 467E50, 460800, 460750, 49B620), `frog_gold` (task 471FA0) and the `eff_1` fire (verified against the original's Wine file trace). Nothing new is open.
- **Not covered:** the debug auto-typer (`TOD_AUTOTYPE`, `play.cpp`) types word prompts, quizzes, the Drill and name dialogs, but not the typed credits roll
  (`credits_roll.cpp`; its lines arrive through `QueueCreditsRollText`). The run ended normally with the roll untyped, so the typed-line draws and the end card are not in the survey.

### `frog_gold` in the original's Original mode (2026-12-09)
Question: is `frog_gold` (HOTD2's gold frog, task 0x471FA0) a pickup the original spawns only in Original mode? Wine `+file` trace of `Todus.exe` (warp 16, autotype) in Original mode
(`wine/start_mode.py original` in the todi18n repo), all six chapters (`st6_*`, `b6boss*` opened), F1..F4 pressed whenever the four holders were full and no single-letter word was up
(holders read from memory, 4 dwords at 0xA12934 per player): 240 pol files opened, **`frog_gold.bin` never**, only `mot/frog.bin`. An Original mode run without any F key also never opens it.
So the original never loads the gold frog in either mode; its draw stays a vestigial HOTD2 actor in the port.
- **Original mode's stocked items (fixed 2026-12-09).** The script's op 0x73 compares with the game type (Todus.exe 0xA3CAE0: 1 while Original mode plays); the TOD menu's Original entry starts
  the port at game type 0 (`todOriginalEntry` tells it from Arcade), so `TypingModeId` returned 0 and the port ran Arcade's spawn list. The scripts hold Original-only records beside the Arcade ones
  at the same place (kind 4 with item 19 beside the one with 16, 20 beside the kind 34 one, 17 / 21 / 18 later); the original stocks those literally, 16 is the roll (0x4674F0, values up to 15) in both.
  `TypingModeId` now returns 1 for the Original entry. Port chapter 1 pickups: 19, 3, 6, 20, 1 (the original: 19, 3, 6, 9 / 1, 20); chapter 5: 17, 6; chapter 6: 21, 18 (the original's stage 4 / 5 sequences).
  Chapter 3 differs only by route (the original's autotype took the right-hand branch with the 19 / 21 records; the port stayed left). The original-side debug hooks (`todpatch.py` pickup / roll / constructor / store rings) found it.
- F keys while a single-letter word (the chapter 2 worms) is up count as a wrong letter and kill the run; the original autotype crashed once in its word-box scan after an item cleared the screen (fixed, `todpatch.py`).
- `TOD_AUTOTYPE` now also presses Enter on the coin screen and unlock scrolls (port and `Todus.exe`).
