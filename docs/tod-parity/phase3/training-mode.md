# Training Mode (Arcade -> Mode Select -> Training Mode) - 2026-12-04, worktree p3w-training

Source: Tod_e.exe (addresses of that build), proved by static code and by a run of the original on refbox (Wine, own prefix
`~/p3w-training-refbox`, WINEDEBUG=+file). Screens: `training/orig-*.png` (original) and `training/port-*.png` (port).

## What it is
- Training Mode is **not** the Tutorial (`lesevtbl`, menu entry 3). It is the left card of the Arcade's Mode Select
  ("Training for novice typists. Game ends when time runs out."), a distinct stage: **stage mode 6 = `traevtbl.bin`, scene 0**
  (`orig-mode-select.png`).
- Mode Select task 0x493800: variable 0x877140 = card (0 Training, 1 Story; Left key 0x40 -> 0, Right 0x80 -> 1), 720 frame timeout
  (0x8336f0) takes the highlighted card as well (0x4938a3). Training stores `0x5C3C34 = 0` (chapter cursor) and ends the task.
- Chapter-select task 0x494280: at 0x494531 `if (0x877140 == 0) { 0xA0C3E8 = 6; 0xA0D054 = 0; }` then 0x47CCA0 (Evt_LoadTable: index 6 ->
  `traevtbl.bin`, table index 10 of 0x4F0B0C). Game type stays 0 (Arcade); `0xA0C3E8 == 6` is what the rest of the game keys on.
- traevtbl is a 7 KB script (scene 0, variants 0x977438.. = init, words, then cut-scene cameras, sections 1..4, typing_words with the
  arcade engine, `typing_lesson` ids 3 / 0xF / 0x10 / 4..9, ends with "STAGE CLEAR!! Training Mode is now over!").
  Same enemy / typing engine as the Arcade chapters (zombies in the library corridor, words typed normally).

## The HUD task (op 0x69, Tod_e 0x420740 -> task 0x4A3470)
Op 0x69 sub 1 (`typing_lesson 0 1`) creates the task (+0x44 = 0x3138 = 210 s in frames, models 0x1B7 / 0x1BF load); sub 0 ends it,
sub 2 starts the counter (0xA34E4C = 1), sub 3 toggles the HUD fade (0xA34D60). `typing_lesson N` (N != 0) sets the banner id 0xA34E60,
`typing_wait_lesson 0` (0x44F290) waits until the task has shown and cleared it.
- Every frame: both players' lives (0xA0FBA6 / 0xA0FDAE) are set to 4 (the player cannot lose); sound 0xB00A9 when the counter is at 360, 300,
  240, 180, 120 frames; at 2 frames left the **TIME UP** banner (id 1, hold 0xB4) starts and the counter stops.
- Banner states (+0x34): 0 fade in 0.05/frame, 1 hold (+0x48: 0x5A default, 0xB4 for id 3 and 2, 0x3C for 0xF and 0x10; Enter 0xA37200 & 0x80008
  skips every id except 1 and 2), 2 fade out, 3 (time up only) wait ~60 frames (0x4B1370) + HUD hidden, 4 hold 30, then 0xA36988 = 1.
  Id 0xF ("GO!!") ends without fade-out, id 0x10 starts at full alpha. Sprites: s16 table 0x589164 (id -> 0xE4E, 0xE5B, 0xE5A ...), plus 0xBD4 for
  ids 1 / 2 and 0xE65 for id 3 at (320, 300); the banner at (320, 200), depth .1.
- Countdown digits (0x4A30D0): sprites 0xB9E + digit (table 0x589188) at x 280 / 320 / 360, y 45, alpha 0xA0D058 (ramps 0.05/frame to the toggle 0xA34D60).
- Hit penalty (0x4A3360): Player_TakeHit 0x483BA0 sets 0xA37284; the task shows sprite 0xB7D ("-5SEC", (320, 100)) for 90 frames, then removes 60 frames
  per three frames five times.
- End: 0x482C70 (player task): `0xA36FDC && 0xA0C3E8 == 6 && 0xA36988` -> `0xA37288 = 5`. Sub-state 5 (0x451120) -> 6 (0x4511C0): the chapter after 6
  would be 7 > 6, so game type 0 goes to sub-state 0xB (game over, the Result Report book); **no chapter result page**. The life lamps are not drawn in
  chapter 6 (0x4871F0: `cmpw $6,0xA0C3E8; je` at 0x487215).
- The report shows "AC mode" and all six chapters "No Clear" (`orig-after-time-up-rank-a.png` precedes it).

## Port (this commit)
- `src/game/world_training.cpp` (task + op 0x69), `TodEventMode(6)` is now 6 (was 7, a Hod2 leftover), `LoadStageTable` accepts the prepared stage 6,
  `TodModeSelectFrame` returns 2 for Training (also at the timeout), `Mode6Frame` chains stage 6 (`nextEventMode = 6`), `LifeHud` skips event mode 6,
  the stage end skips `BeginStageResults` and goes to sub-state 0xB. `--training` = Arcade + Mode Select confirmed on Training (TOD_SHOW_MODE_SELECT=1 with
  `--arcade` shows the real Mode Select; Left + Enter as in the original).
- Checked in the port (run with `--training`, `TOD_AUTOTYPE=1` for the full course): the 210 s banner, READY? / GO, countdown, "-5SEC", TIME UP +
  "Training Mode is now over!" -> report; with autotype the whole course to "STAGE CLEAR!! Training Mode is now over!" -> report.

## Open (honest)
- After TIME UP the original kills the two zombies with "RANK A" popups (`orig-after-time-up-rank-a.png`) before the report; the port goes from the banner
  to the report without that kill. The kill / rank popups were not traced (not found in 0x4A3470, 0x4A3280, 0x492910).
- 0x4A3280(0|1, 0.5) at time up (a lerp of three floats of the player structs 0xA0D2A0 / 0xA0F920 into 0xA36B80 / 0xA36AC0) and the sound `0x4AFFF0(2)` while
  the TIME UP banner shows are not ported (effect not identified). 0x4B1370's 60-frame wait is approximated by a plain 60-frame counter.
- The report says "DC mode" in the port, "AC mode" in the original: the port's Arcade runs the Original-mode (DC) rule set (`cfg.typingOriginal` is true everywhere;
  the AC/DC difference is documented as not modelled in `world_tod_menu.cpp`), so this is a general Arcade difference, not specific to Training.
- The unselected Mode Select card is lighter in the port than in the original (alpha .75 vs a darker tint; older open item).
- The original's difficulty / word lists in Training (settings "Very Easy"/"Normal"?) were not compared word for word; the port uses its Arcade dictionary.
