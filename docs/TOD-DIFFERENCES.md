# Differences between the native port and the original Typing of the Dead

Source of the first list: the user's recollection of the original's Arcade mode compared with the port on pi3
(2026-11-05). **Unverified until reproduced** on refbox (original under Wine) and pi3 (see `TOD-PARITY-PLAN.md`
section 3). Each entry should get: the reference moment, an refbox screenshot / word sequence, a pi3 screenshot, the
cause in the code, and the fix commit.

## Arcade mode, stage 1 (street), in play order

| # | Moment | Original | Port | Status |
|---|---|---|---|---|
| 1 | Whole mode | Two players: a "press Enter" prompt at the bottom right invites player 2 to join | No second-player prompt, two-player join seems unsupported | **prompt fixed (2026-11-08, session s6)**: `IdlePlayerHud` (`world_typing_hud.cpp`) draws sprite 0x974 at 0.55 scale ("PRESS ENTER KEY", 140 px wide like the capture), CREDIT(S) 0x244 and digits 0x69+n at HOTD2's credit-line origins (x 50 / 392, y 412, blink 2 of 3 phases of 32 frames) for every player in state 9; matches `refbox-arcade-s1-start.png`. **Join** itself already existed: the first keyboard that types is P1, a second physical keyboard (SDL keyboard id) is P2 and its Enter joins. **New**: the original-style Options list (`world_tod_menu.cpp`, todScreen 3) gets todi18n's row "Keyboard setup" above Default (EXIT is row 12); it opens todScreen 6, which shows todi18n's lines ("Player 1: press Enter on your keyboard" / "OK", "Please use a different keyboard", "Esc: cancel, single player only", "Del: forget the saved keyboards"). **Keyboard setup is an overview** (2026-12-10, `world_keyboard_setup.cpp`): rows Player 1 / Player 2, each followed by "Keyboard layout: CODE (auto-detected)" or "(chosen)" once a keyboard is assigned. Enter on a Player row waits for Enter on that player's keyboard (Esc cancels), Enter on a layout row opens a filterable list ("CODE  Name", automatic first; codes are xkb-style, `key_layout.h` `KeyLayoutInfos`), Del forgets the keyboard or sets the layout back to automatic. Settings keys `layout1=` / `layout2=`; player 1's choice draws the tutorial laptop (`laptopLayout` in `play.cpp`), player 2's is only stored. When the chosen layout's form (ANSI / ISO / JIS, `KeyLayoutForm`) differs from the detected keyboard's, a line says some keys won't work. The keyboards are read by the host (`play/keyboard_setup.h`, `World::KeyboardSetupScreen / SetKeyboardSetupView / KeyboardSetupFinished`) and the OS names are saved as `keyboard1=` / `keyboard2=` in todi18n_settings.ini; they replace the first-come assignment. With one keyboard Enter does nothing (user's choice). The maintainer's pause-menu Options (DisplayMenu) is untouched. The Language row is still the inert placeholder. **Tested with two real keyboards (2026-12-08)** via `todi18n --real` (`manual_port.sh`; `todi18n --real --fullscreen` starts the port's own borderless fullscreen, F11 toggles it): the port runs on the real X session, because the nested Xephyr merges all keyboards into one virtual device (both Enters carry the same id: "Please use a different keyboard"). Join during a skippable cut scene: Enter from a player who is out (state 9 / 4) is the join press, not the skip key (`play.cpp`); the world then shows PLEASE WAIT (0x95B, state 10) until the cut scene ends. `TOD_KBD_TRACE=1` logs the keyboard to player assignment. Identical keyboard models share an OS name, so then the choice only holds for the session |
| 2 | Start, first three zombies close to the player | Exactly three boxes to type | A fourth box, probably belonging to a zombie in the background | fixed (world_typing.cpp, see below) |
| 3 | After entering the building, a zombie entering from the right | All text boxes share one shade | That zombie's box has a different shade | **fixed** (s16, 4fb4fba; re-checked in s21, 2026-11-09): the shade was the library's stage light (0.5) leaking into the poster draws; posters are now drawn at full intensity. The same leak darkened the A-E grade popup ("RANK A") there; `GradeModel` now uses full intensity too |
| 4 | The fleeing woman and the zombie chasing her, both entering from the right | One single letter can be typed before both figures appear | Typing that letter has no effect | **fixed (2026-11-14, s57)**: the letter existed but gave the wrong item. Op 0x73 (typing_mode_branch, Todus.exe 0x44FDA0) compares with the *game type* 0xA3CAE0 (0 arcade, 1 original ...); `TypingModeId` returned 1 for every TOD mode, so Arcade took the Original-mode branch (fixed Molotov / acid barrels) instead of its own, which holds the random item barrels (spawn records with item 16: arch barrel 0x1b9c, ...). Also the roll (0x4674F0) weights by the lowest *life count* (player +0x06), not the stage rank. Arcade chapter 1 now rolls Meat at the arch (Meat 70-90 % at normal lives) |
| 5 | The "kill 10 zombies in 30 seconds" part | A single letter can be typed beforehand, so the following words come from the same dictionary | (user, 2026-11-05) the pre-letter had no effect | **verified working (s58, 2026-11-14)**: the pre-letter is the Genre Dictionary pickup (spawn record kind 4 = barrel, fixed item 6, not rolled). Port run (`--arcade`, `TOD_WORDLOG`, warp 4 + `TOD_AUTOTYPE=1`, frames in `~/s58-work`): `T` -> card, then the "MISSION: Defeat 10 zombies in 30 seconds" banner, the 30 s countdown and "Rest N x" counter, and exactly ten words of ONE genre in file order (abbreviations ALT BMW CO2 DVD ESC FBI GNP WHO IBM SAS, bank ZE05L108; `DVD` is reported as Z000L010 only because the log matches shared string addresses); the dictionary is dropped afterwards (`Tooth mark`, `Serious fun` come from the ordinary pools). Same sequence as refbox runs 2-4. Not re-run on the original side-by-side: the row was stale (genre dictionary landed the same day, see "Single-letter prompts" below) |
| 6 | Woman hanging from a building, zombie above throwing a barrel | Kill the upper zombie quickly; then the woman is attacked from the right; preventing that attack gives an extra life as a present | The extra life is not added | **fixed (2026-11-09, s20)**: the woman at the crate (civilian kind 39, "Thank you. Please take this.") hands over the life box: her script op 0x13 names a record of Tod_e.exe (0x50DCA0: node 5 = the hand, life-up function 0x4827D0), which the Hod2 image does not hold, so nothing was drawn and nothing given. `CivAttachments` now carries that record (model 23481 = the life icon, drawn in the hand) and `LifeUpItem` follows the typing rules (`TypingAddLife`: +1 life, at 5 lives 150 base points instead). Checked with lives forced to 3 -> 4 and the "LIFE UP!" label; at full lives the counter correctly stays. **Other civilians' items (s20, later the same day):** the scripts' weighted item lists (op 0x15: Tod_e 0x50F4CC, 0x510664, 0x511984, 0x5120C0, 0x5121A4, 0x5122C8) and their 13 records (0x50DD20.., stride 0x80) are now carried in `src/game/tod_civ_items.h` (generated from Tod_e.exe), read through `CivWordAt`; the record's `kind` is the pickup item id, so `CivItemGiven` shows the right card and the hand holds the card's icon model (`TypingOriginalIconModel`, requested on demand like the pickup card; Hod2's item models/textures do not exist in TOD and drew white). Checked by forcing records on the crate woman (`Life +1`, `Diamond +100pts`, `Zombie Suit` with the textured ? box); the diamond's gem is almost invisible in the hand. The random lists themselves were not met in a normal run yet (chapters 1-2 only use the life box); icon scale/position are the life box's for every item. The original's hand-over pose (arm stretched out) was not compared. `TOD_CIVLOG=1` logs attach ops and chosen records |
| 7 | First end boss (the bat-like creature) | A countdown runs before the bat flies towards the player | (user, 2026-11-05) no such countdown | **fixed (2026-11-05)**: after the "Zeal will attack you when the counter reaches zero!" banner the original draws a big stencil digit (`tod_time` sprites 2974..2983, 32x64, drawn ~1.55x, centre 320,182) for the 180-frame wait before every flight (`BossBeh2` sub 7): 3, 2, 1 once per second, each fading out within its second, a fading 0 as the bat sets off. Measured with `local_arcade_capture.py --fast-from` (0.5 s shots) and matched in the port (`ZealDigit`, `world_st1b_boss.cpp`) |
| 8 | Death of the larger boss | No word box on screen once it dies | A word box is still shown | **fixed (2026-11-05, found in Boss mode `--typing --boss`)**: the knight's last word hands the same boss actor over to its second phase (Zeal), which got its first phrase at once, so a box (half typed by the player) stayed up while the knight fell and the counter ran. The original shows Zeal's first box only when the bat sets off after the counter; `TypingBoss1` now returns no target for the second phase until its first flight (`BossState::zealFlown`, `world_st1b_boss.cpp`). Checked in boss mode: last knight word, knight falls with no box, counter 3-2-1, first Zeal box at the take-off |
| 9 | PERFECT bar (top left HUD) | The bar's colour keeps flickering between green and yellow | (user, 2026-11-05) Not the PERFECT counter but the life gauge below it: Tod_e 0x004AC720 sets a draw priority (0x004BF270) before each part, frame 8 / green fill 0x1C27 = 9 / trailing yellow fill 0x1C26 = 10; the port drew all three at one depth, so green and yellow z-fought. Fixed: `HudModel` layer param moves a part nearer on the view ray (`world_typing_hud.cpp`). The short yellow tip while filling is the original's `gauge-1` vs displayed lag. | fixed (s15); same layering applied to the how-to-play HUD (`TodTutorialHud`); P2 life-award effect now uses models 0x11E5+ (0x004AC550: player != 0 adds 0x32), was P1's set |
| 10 | The first single-letter extra (stage 1) | Zombie heads become bigger | Nothing happens | **closed, not a bug (2026-11-14, s59)**: the item is a random roll in both games (`TypingOriginalRollItem`, Todus.exe 0x004674F0). Re-checked the port's tables byte for byte against Todus.exe: group table 0x5B6C70 (21 groups), per-stage pointer arrays via 0x5B6D14 (stage first groups 1,3,13,17,19,20), weights 0x5B6D29 + 3*rank (rank 0 = rank 1's row) all match. Stage 1's first spot is group {8,5,5}: at rank 1 item 8 with 70 %, Meat (heads) with 30 %, which fits the original's 3 Meat in 9 usable runs. Meat's big-head effect itself was verified earlier (forced). A port run without bigger heads just rolled item 8 |
| 11 | Skippable cutscene after the ~7th zombie, ending on a door | The door is textured and visible; the cutscene ends with two zombies smashing it, debris flies off | (user, 2026-11-05) the door texture is missing; seen after the dialog line "James, take this" | **fixed (2026-11-08, s14)**: the door is the library's big window (Komono kind 9, `kyoukai_garasu.bin` model 0, native 0x123B). TOD renumbers that model to 21124 (0x5284) in its pol model list, so with the typing reference native 0x123B was never loaded and `Draw` skipped it (black wall opening until the smash, which draws 0x123C). `World::Impl::Draw` now maps a native id that TOD renumbered to TOD's id (`TodModel`, built from the exe's per-file lists vs the bank's, same-size lists only) whenever the native slot is not loaded; checked against the original frame for frame |
| 12 | Any cut scene in Arcade mode (opening, the dialogue scenes, the "Press the Enter key to skip" ones) | (user, 2026-11-05; confirmed in the local refbox-style captures `~/tod-work/run3`, `run4`, `run5`) the health bar and the PERFECT bar (top left) and the 1P life icons (bottom left) are **hidden** while a cut scene plays; only the `PRESS ENTER KEY / CREDIT(S)` text at the bottom right stays | The port draws the health bar and the PERFECT bar the whole time Arcade mode runs, cut scenes included | **fixed (2026-11-05)**: `TypingWordHud` skips `LifeHud` and `PerfectHud` (health + PERFECT bars) while `canShoot == 0`; checked in screenshots (cut scene: bare, gameplay: bars + 1P icons back) |
| 13 | Skipping a cut scene | (user, 2026-11-05) The hint "Press the Enter key to skip" (orange, smooth font, top right in the letterbox bar) is shown on every skippable cut scene and **Enter** skips it | The port showed "TYPE SKIP" and only skipped when the word `skip` was typed | **fixed (2026-11-05)**: original sprite `0x20F` of `scr_common.bin` (256x32) drawn at the measured position (text x 392..632, y 22..46, pixel-exact against the original), Enter delivers the reload bit (`play.cpp`), `PlayerTrigger` raises the skip request in Typing mode; typed text is ignored during a skippable scene; `tests/typing_multiplayer_test.cpp` updated |
| 14 | Boss mode, boss select (`play ... --typing --boss`; original: main menu, 5th entry "Boss mode") | Film strip of bosses (Judgment first), the agent character at the lower left, bubble "You can fight any boss in this mode. How quickly can you defeat them?", no LEVEL row | The HOTD2 boss select: LEVEL 1 row, "BACK / START" footer, bubble "THIS IS THE TIME ATTACK STAGE. HERE YOU CAN DESTROY BOSSES FROM EACH STAGE FOR THE BEST TIME." | **mostly fixed (2026-11-05)**: bubble = TOD sprite 0xEBE at (144,300) with the texts 0xEBC / 0xEBD ("You can't select this yet!") at (219,330), no BACK/LEVEL/START row, agent = node model TOD 0x162D (-> typing_player2 torso; the TOD task is Tod_e 0x408DD0) in `TaskBossSelect`. **Emperor fixed (2026-11-08)**: TOD's boss table (Todus.exe 0xDC5F4) has Emperor at stage 5 scene 19, the HOTD2 exe's table says 14 (= the boss select's scene in TOD's event data, the fight never started: black screen); `BossTableScene`, and the boss choice now goes through `StartStage` (`BossSwitchScene`). All nine bosses play to the result page in the port and in the original (checked 2026-11-08). **Carousel done (77a8504, 2026-11-06)**: 12 slots in the TOD build (`StripN`). **Unlock levels + staff-roll entries (2026-11-09, s19)**: the TOD build counts all 10 grade bytes (`open` 7 / 9 / 11, Tod_e 0x4091BB) and shows entries 10 / 11 as "STAFF ROLL_AC" / "STAFF ROLL_DC" (TOD sprites 0xB9 / 0xBA portraits, 0xC5 / 0xC6 names, table 0x4DC624 / 0x4DC654, no grade marks); checked against the original with all grades set (poke the 10 bytes at 0xA0FC30 through /proc/PID/mem of Todus.exe before opening Boss mode; port: ten 0x05 bytes in `<save>.typing.bossgrades`). **Open**: Return on those entries only plays the "no" sound. The original sets game mode 7 (0x41EA80 = the end program, event mode 11 = endevtbl, scene by player), then mode 8 (0x41EBA0) scrolls the credits (name lists in Todus.exe near file offset 0x1EA01C, "PRODUCERS" / "PLANNERS" ..., AC and DC lists) in the lower half over the capsule hall; the port's end program alone plays the story ending (Goldman) and the walk through the lab to the title, with no credits, so it was NOT wired up. The portraits are animated (scrolling credits) in the original, static here. Arrow sprites and star colours/positions not compared |
| 15 | Boss mode fight HUD | A white outlined timer `0m09s53` runs at the bottom centre (the digits count up) | Only the labels "M" and "S" are drawn, the digits are missing | fixed: digits are tod_time sprites 3554+digit via `TypingSprite` (the old ids 0xACF.. are HOTD2-table ids, a title banner in the TOD bank); layout checked against the original; **count-up speed measured (2026-11-09, s19)**: both run at real time. Original (Judgment, 0.5 s shots) 1.10 s at wall 5.1 s to 39.98 s at 44.1 s = 0.997 s/s, port (0.8 s shots, llvmpipe) 0.80 s at 5.17 s to 40.25 s at 44.81 s = 0.995 s/s; the clock stays 0m00s00 through the intro and starts when the fight starts in both. Caveat: the original's clock is wall time (`GetTickCount`, 0x0049DF20), the port counts game frames (`BossModes::Clock`), so on a machine below 60 fps (Pi 1 about 23 fps) the port's timer runs slow |
| 16 | Boss mode end | "BOSS MODE RESULT" book page: agent ranking report, RANKING 1st, RESULT `0m54s01`, SEGA TYPING PROFICIENCY, NAME ENTRY box, top-10 time table of Judgment, "PRESS THE ENTER KEY WHEN YOU ARE FINISHED" | The HOTD2-style result report (AGENT 1, grades E C D C E, `$17,700-`, "Rank E-", GAME OVER / No Clear lines) after the boss dies | **fixed (2026-11-05)**: `StartTypingBossResult` / `BossFrame` / `BossContents` in `world_typing_report.cpp` draw the original page from the book atlas (sprite 0xE29) with positions fitted against the original screenshot (`docs/tod-parity/boss/orig-result-page.png`); pages 0x156E (left) + 0x1569 (right); the boss's top-10 times persist in `<save>.typing.bosstimes` (empty = 0m,00s,00); name entry (3 letters) only when the time ranks; Enter returns to the boss select. Not verified against the original: page turn timing and sounds, name field font/pitch, rank 11+ (no NAME ENTRY shown), boss rush |
| 17 | The monkey after the "kill 10 zombies in 30 seconds" part (actor 0x31 leaper, skeleton 0x19) | Needs three finished words: a word box, the monkey falls, the next box appears, three in all | One box; the first word killed it. Also no hands (stumps) | **fixed (2026-11-09, s17)**: a finished word on an actor-0x31 post (typingOriginType 0x31, word flags 0x30000004) does 35 HP in every mode, as in the drill (`drillLeaper` in `EnemyCollectShots` and `Describe` was drill-only, now also with the typing reference): hp 100 -> 65 -> 30 -> dead. Hands: see MODEL-ID-AUDIT.md (`Actor31Node`) |
| 18 | Chapter 2, the dead NPC with the key (scene 5, before the tower) | (user, 2026-11-14) the key can be picked up; the route then goes straight (unlocked gate, window zombie, columns, piranhas, plaza) | The key could not be touched; the camera always turned left to the clock tower and the monkey | **fixed (2026-11-14, s59; word box, timing and mesh redone 2026-11-28)**: the key is komono kind 14 (HOTD2's route sign, model 0x10D2). It carried the plain word flag 8, which an event camera hides, so it never got a word and expired after 208 frames (scene 5 -> 21). 2026-11-28 (Todus 0x5B4070[14] = 8): plain word flags 8, style 0 (a 3-letter word), flag 0x200 set at frame 0x81, expiry at 0xE5, light glint as Todus 0x45AB40; model Todus 0x110F = HOD2 0x10D2 (the model map's exact identity 4367 -> 4306; `komono_barmae.bin` is byte-identical in both games, scale 0.4), its pol file requested by the HOD2 model table because the TOD scene list lacks it. Earlier version used `0x00400018` (prop-style): typing it sets `routeBranch = 1 - state = 1`, scene 5 -> 6 -> 7 -> 8 -> 10 -> 9 -> 28 -> 37 -> 38. The flag value is matched to the barrels, not read from the original's table. Second route sign in scene 6 (komono 19, item 0) gets no word, as in the constructor (P0 == 0). In the original the item picked earlier (Tranquilizer vs Excitement Pill) also changes the route (6 runs) |
| 19 | Chapter 2, the jumping piranhas before the boss | They get typing boxes (the two column enemies too) | No boxes, so they bit the player and cost two lives per run (frames 11798 / 11891, scene 16) | **fixed (2026-11-14, s59)**: the swimming fish (actor type 0x51, `SpawnFish`) and the school (0x42) were created without `SetTypingSpawnOrigin`, so `Describe` refused them (no origin, no flags). Both now register; 0x51 joins 0x42 / 0x46 in the word-flag table (0x18, assumed). Words come from the single-letter bank ZE02L101; the original's boxes looked like longer words in the attract demo, not compared. Confirmed on screen by the user; no life lost in autotype runs |

Pattern: 4, 5 and (probably) the pre-letters of other "special" events share one cause (a single-letter prompt before
the event starts, which the port ignores); 6 is a reward that is not applied. Check whether the port's
`TypingRules` / event code (`src/game/typing_rules.cpp`, `world_typing_challenge.cpp`) knows these events at all.

## Reference moments to capture (both sides)

1. Stage start: first prompt visible (#2: count the boxes).
2. Inside the building, zombie entering from the right (#3: box colours).
3. Woman and zombie entering (#4: before / after the single letter).
4. The 10-zombies-in-30-seconds part (#5: the pre-letter and the counter).
5. The hanging woman, the barrel zombie, the attack from the right, the extra life (#6: life icons before / after).
6. Player 2 join prompt at the bottom right (#1) on the title and in play.

## Run log

### pi3 run 1 (2026-11-05, `ctl.py autotype --cps 8 --stop-after-sections 1`)

`--typing` start (stage 0 = st1evtbl, game mode 6). The street opening plays as sections 1 → 2 (no prompts, ~24 s);
the first prompt appears at frame 2434 in **section 2**, and section 2 → 3 at frame 2783. Words typed, in order:
`Be`, `LA`, `RB`, `Me` (8 characters, 4 words, 0 errors, 180 points). Log: `docs/tod-parity/pi3-run1.jsonl`.

- **#2 reproduced on pi3:** four boxes are on screen at the first prompt (`pi3-arcade-s1-start.png`): `Be`, `LA`, `RB`
  and `Me`. The right-hand zombie carries two boxes (`RB` below, `Me` above it), so the fourth box belongs to a
  zombie already close to the player, not to one in the background. Still to compare with refbox.
- Box borders in that frame are yellow (`Be`, `RB`) and green (`LA`, `Me`): relevant for #3, also to compare.

## Definitions and procedure (user, 2026-11-05)

- **A chapter is done when its result screen shows up** ("Chapter 1 Result" for chapter 1). On pi3 that is
  `state.results == 1` (`hud.stageResults.active`, `chapter` in the results struct); use
  `ctl.py autotype --stop-when "s['results']"` for "first chapter finished". Section changes are only scene boundaries.
- **refbox, Arcade start:** after Arcade is chosen in the main menu there are two select screens with a 10 s countdown
  each. Press Return twice right after choosing Arcade (`key.sh Return sleep=0.3 Return sleep=0.3 Return`) instead of
  waiting 20 s. The first refbox run (`refbox-run1`) waited the countdowns out: the first words appear only at ~45 s.
- refbox reference data: `~/claude/tod-parity/refbox-run1`, `refbox-run2` (screenshots every ~2.5 s, `log.jsonl` word sets with
  timestamps; driver `~/tod-work/aliplay.py` on refbox).

### refbox run 1 (original, Arcade stage 1)

- **#2 confirmed:** at the first prompt exactly **3** boxes (`RE`, `Me`, `LA`) on the 3 close zombies.
  The port shows 4 (see pi3 run 1).
- **#1 confirmed:** the original's frame shows `PRESS ENTER KEY / CREDIT(S) 5` at the bottom right during play.
- Observation, unchecked: the original's zombies render blue-tinted here (Wine software D3D?), the port's flesh-coloured.

### refbox run 2 / pi3 run 2 (word sequences, stage 1)

refbox (`refbox-run2/log.jsonl`) shows the single-letter prompts as separate words: `O` `H` `2` on three frogs at a fountain
(t=134 s), `U` in a bloodstained corridor (t=146), `E S O` (148), `J` (159), `Z` / `T` (164-166, `T` on a balcony with the
"RANK" label), `F` (167); then **10 first names in a row** (Monica, Sandra, Julia, Emma, Tania, Debra, Paula, Loretta,
Anjelica, Nichola) with the HUD showing the 30 s timer and `Rest 10 ×` (#5). So the pre-letter (`F`?) selects the name
dictionary. Dictionary words in between: Creep, Trivial, Dugong, Raining, Velvety, Uproot, Oh, Table ...

pi3 (`pi3/run2.jsonl`, 55 words, 0 errors, stage 0 section 2 → 9, stage 1 reached at 293 s) does show single
letters (`J` 82 s, `W` 100 s, `R Z B M` 117 s, `X`, `O`, `S`, `NY`) and a flower-name run (Daffodil … Flower Power, 11
words from 136 s, section 7) rather than first names. The sequences clearly differ from the original's at the same
places; the scripts must be compared against the engine code before fixing.
The pi3 results screen was not seen by the polling (`results` stayed 0); `resShown` / `chapter` added to `state`.

### pi3 run 3: chapter end

Chapter 1 ends on pi3 at frame ~16640 (stage 0, section 9, 58 words, 341 chars, 0 errors, 4794 pts): the page
"Chapter 1 Result" (Agent-1, Rank A/B table, Accuracy Points, Rescued Citizens, Base Points, Ranking 1st) shows, then
"Chapter 2 Muddy" (chapter select card). In `state` the results page is **`resShown == 1`** (`results` / `active`
stays 0), so use `--stop-when "s['resShown']"`. Screenshots: `pi3/r1.png` (result), `r2.png` (chapter 2 card).
refbox start procedure: the first Chapter Select (10 s) needs a Return only after it has appeared; Returns sent 0.4 s after
choosing Arcade were swallowed (refbox-run3 t=0 still shows "Chapter Select 10"). A story cutscene of ~25 s follows
("Press the Enter key to skip").

### refbox run 3 (original, to the result screen) vs pi3 run 3

- Original word sets vary per run (dictionary theme chosen after a short pre-letter group): run 2 had first names for the
  10-in-30 part (pre-letters `Y M E`/`F`), run 3 had **organs** (Prostate, Thyroid, Intestine, Duodenum, Kidney, Spleen,
  Cerebellum, Pancreas, Tongue, Esophagus = 10 words, preceded by `Y`, `M`, `E`), also `C B A`, `O R`, `Z W` letter groups.
  pi3 run 2: flower names. So the themed list itself exists in the port; what to check is the pre-letter -> theme link
  (#4/#5) and the head enlargement (#10).
- **Chapter 1 Result, original** (`refbox-chapter1-result.png`): left Rank A–E table, Accuracy Points, Rescued Citizens,
  Base Points; right Points / Ranking, **"Life Bonus ×1"** line, then a **NAME ENTRY** card ("AC MODE, CHAPTER RANKING
  1st"). Port (`pi3-chapter1-result.png`): same left table and Points / Ranking 1st; Life Bonus line and the name
  entry were not seen in the single frame captured (check with a frame sequence; name entry is the original's and must
  stay in the TOD build).
- Original's last-street scene (`refbox-well-cutscene.png` and neighbours): the well courtyard with the woman, then iron
  gate with two boxes (`Palace`, `Throat`): reference for #11 (door/gate texture, frames t104-t122 in `refbox-run3`).
- refbox ini restored (language=de, sounds 0). refbox's `tod-vkbd` unit is running; `~/tod-work/aliplay.py` is the driver.

## Dictionary: port vs the original on refbox (2026-11-05)

Method: all 430 `word/*.bin` of refbox's pristine game (`~/tod-work/game/Program_Executable_Files/word`) decoded with
todi18n's `todwords.py dump`, compared with the port's `kWords` / `kBanks` (`typing_word_data.inc`, 14257 records,
488 banks) by `tools/compare_typing_words.py`.

**Result: the port's data is a different English edition, not the US one on refbox.** The port's text is British
("coloured", "neighbourliness", "Bergkamp to Henry one-nil!", "potato crisps", "five pounds", "flat", "Councillor",
"Cosy", "Spam" ...), refbox's original is American ("colored", "Brooklyn", "a dime or two", "Congressman", "dollars",
"condo", "Cozy", "Tacos" ...).

| | original (US, refbox) | port (UK) |
|---|---|---|
| word files / banks | 430 files | 488 banks (59 have no file on refbox, e.g. ZE06L169-175) |
| identical bank content | 269 of 430 files | |
| Z000L010..L200 (main arcade/drill pools) | 7870 distinct texts | 7867, only 6932 in common (~12 % differ) |
| distinct records over everything | 11628 | 11901 (1254 only in the original, 1527 only in the port) |

All 20 `Z000L*` main pools differ (e.g. L010: the original has `BBQ BFG Bond Boofa Bross Corn Cozy Fist Flake GIGO
Ganga Golf K9 Lint Mire Mold Ooze Orb Peck Quit Samba Skies Spew Spit Tacos`; the port instead `ABCD BMG Cosy Fix
Gang NASA PYT Spam`), and about half of the story/quiz banks `ZE01..ZE07` (also shifted by one bank number: file
`ZE06L142` equals port bank `ZE06L143` in places, so bank numbering differs by edition too).

Consequences for parity: the sequence of words in Arcade differs from refbox's wherever a random word comes from `Z000`
pools (it is also random per run in both), so word-level comparisons need the same edition. Decision needed from the user:
should the TOD build carry the US edition's dictionary (the one on refbox / in todi18n `game/`), the UK one, or both
selectable? A US import needs a new `import_typing_words.py` run against the US `word/` and the bank numbering map
(the `GROUP_STARTS`/selector tables must be checked against the US exe, because ZE banks are shifted).

## Fixes

- **#2 fixed (2026-11-05):** the 4th box belonged to an enemy with origin type `0xFFFFFFFF` and no typing flags (a plain
  spawn without a word post, ~300 units away, registered by the lock-on table). `Describe()` (`world_typing.cpp`) now
  refuses such enemies in reference mode. Over a whole chapter 1 only three targets were of this kind (the far zombie at
  the start, and one nearby at frame ~7358 / section 6-7, not yet compared with the original). Before/after:
  `pi3-arcade-s1-start.png` / `pi3-arcade-s1-start-fixed.png`; chapter 1 still completes unattended (54 words,
  0 errors, result screen reached). Risk: the nearby origin-less target may be wanted by the original: compare the
  words around t=116-124 s (refbox run 2/3) when checking #4/#5.

## Single-letter prompts (#4, #5, #10) — findings 2026-11-05

- In the original the single-letter targets are item pickups (small creatures and props: frogs `C B A` / `O H 2`, a fish
  `W`, a balcony zombie `Y`). Typing one gives a pickup **with a note card**: e.g. **"Genre Dictionary / Same genre
  words"** (`refbox-genre-dictionary-card.png`, icon + two lines on a paper card near the lower middle of the screen), then the
  "MISSION: Defeat 10 zombies in 30 seconds" banner and ten words of ONE genre (organs / first names / flowers).
- The port already has the pickup logic (`world_typing_original.cpp`, `typing_original.h`): item 5 Meat = enlarged heads,
  6 Genre Dictionary, 11 Alien Dictionary, 13 Hamburger (muted weapon), 14/15 costumes, 1 life, 3/4 points, 7-10 rank pills,
  19-21 stocked items. Observed in one pi3 chapter: `J` Molotov, `M` 50 points, `B` Genre Dictionary, `Q` Acid; the
  letters `V C Y R A P H` gave no pickup. The genre run and the mission banner appear (hair words, flowers).
- **Meat/bigger heads works** in the port (forced with a temporary override: `pi3-meat-forced-bigheads.png`), so
  #10 is not a missing renderer: items are random per play in both games, and a normal port run simply did not draw Meat
  on the first letter. Whether the original's first letter is deterministic is **not established** (refbox run 2 and 3 both put
  frogs at the fountain with different letters, and run 3 shows big heads after them).
- **Real gap: the feedback.** The port shows a 2 s plain-text caption (`PickupCaption`, 18/374, scale .48, e.g.
  "GENRE DICTIONARY"); the original shows the icon + title + explanation card. Next step: find the card's source in the
  game data (icons / paper card textures) and draw the same card per item, with the original's explanation texts.

### Single letters, second pass (refbox run 4, fast driver; user hints 2026-11-05)

User hints: single-letter **enemies** give no pickup; single-letter **items** (e.g. over a barrel) do; the woman running from
left to right before the well always has one, and it must be typed quickly.

refbox run 4 (`refbox-run4`, driver `tools/pi/refbox_arcade_capture.py`; start = Return, 3 s, Return, 3 s, Return after choosing
Arcade, first words at 20 s instead of 45 s) caught these single letters, each with screenshots 0.25 / 1 / 2 s after typing:

| t (s) | letter | what | result |
|---|---|---|---|
| 75 | `K` | item in the arch scene, the woman runs across (the user's scene) | card **Tranquilizer / Zombies weaken** |
| 93 | `F` | item in the ruined lane | card **Pendant / +50pts** |
| 107-108 | `E R A X` | rats in a wall hole | no card (enemies) |
| 116 | `H`, `T` | zombies on the balcony | no card (enemies) |
| 118 | `B` | item in the alley (by the barrel) | card **Genre Dictionary / Same genre words** |

The card (`refbox-item-cards-tranquilizer-pendant.png`): a torn-paper strip in the lower middle with a small icon at the left,
title + one-line effect, and a speech-bubble tail pointing left; it stays about 2 s. Port today: a 2 s plain caption in the
lower left (`PickupCaption`, `world_typing_original.cpp`), e.g. "TRANQUILIZER".

Where the card art lives: `tex/scr_tod_itm_*.bin` in the English PC data (burger, category, coin, diamond, doseigo, frog,
godhand, gold, hustledrink, itamidome(2), jyuunin, kaenbin, life, memo, niku, pendant, resort, ryusansui, save, slowgus,
stungus, tinseizai, zombi). Each is 8192 bytes uncompressed (PRS) = 4096 px of 16 bit; viewed as 128x32 twiddled ARGB4444
it shows the card text ("Tranquilizer / Zombies weaken") baked in, so **the explanation texts are textures, not strings**
(a string search for "weaken" in the exe and all data found nothing). Colours/background of my hand decode are still off,
so use the port's own texture loader. The pickup `TypingOriginalPickup` already knows the item ids; mapping to files is
by name (tinseizai = tranquilizer, itamidome = pain killer, kaenbin = Molotov, ryusansui = sulphuric acid, godhand = Hand
of God, niku = meat, burger = hamburger, category/doseigo = genre / alien dictionary (to confirm), hustledrink =
excitement pill, jyuunin = citizen, zombi = zombie, gold, pendant, frog, life).
The port's `typing_reference.bank` is built offline by `tools/import_typing_reference.py`, so the card textures have to be
added to the importer (bank) and a card draw added to the HUD.

### Item cards implemented (2026-11-05)

`TypingOriginalPickup` now shows the original's card: the 256x64 paper sprite of `scr_tod_itm_*` (sprite ids from the
bank: 0xDAB life, 0xBD9 frog, 0xE28 pendant, 0xBCE diamond, 0xDDE meat, 0xB93 genre dictionary, 0xE4F tranquilizer,
0xE41 / 0xE4C slow / stun, 0xBE6 excitement pill, 0xBCF alien dictionary, 0xB9D coin, 0xB91 hamburger, 0xE6C zombie,
0xBED citizen, 0xBDB gold, 0xBDA hand of god, 0xC1B molotov, 0xE32 acid, 0xBE8 pain killer; confirmed by the bank's own
reward table for 1, 4, 9) at (320, 362), depth 2, with the item's 3D icon turning in front of the paper (depth rule: the
user confirmed the icon in front looks right). Icon models are `tod_item.bin` / `tod_item2.bin` ids 23463-23483:
**sure** 23481 life, 23469 diamond, 23464 tranquilizer (reward table), 23470 blue book = genre dictionary, 23472
flaming bottle = molotov, 23476 orange pill bottle = pain killer, 23479 meat block, 23482 = the pendant (gem on a chain;
user: "a necklace with a diamond", origin off-centre: dx/dy offsets); **guesses**: frog, hamburger, zombie, citizen,
gold, hand of god, acid (yellow-label bottle), excitement pill. Check each card against the original when it comes up.
The pendant only comes after the well character has been saved (user). Placement tweaks are per item (`dx`, `dy`, scale).

Tooling: `state` has `pickup` (counter) and `item`; `autotype` takes screenshots on that trigger (immediately, +0.5 s,
+1.5 s) without blocking the typing loop (the old periodic shots slowed typing).

### Item cards and icons read from Todus.exe (s67, 2026-11-16)

The guessed icons of the table above are gone: the original keeps two item-indexed tables, and the port now uses them.
- Card sprites: dword table at file 0x196A7C (VA 0x00596A7C, item 0 first): `1 DAB, 2 BD9, 3 E28, 4 BCE, 5 DDE, 6 B93, 7-9 E4F, 10 BE6, 11 BCF,
  12 BDB, 13 B91, 14 E6C, 15 BED, 16 none, 17 E4F, 18 BDA, 19 C1B, 20 E32, 21 BE8`. Differences to the old port table: item 12 was B9D (coin), item 17 was BDB.
- Icon models: `0x005B5DB8`, stride 12, first word = model id - 0x4000 (items 17..21 also carry a y offset -2.4 / -1.6 / -2.4 / -3.0 / -2.4 for the flying item):
  `1 23481, 2 23473, 3 23482, 4 23469, 5 23480, 6 23470, 7 23465, 8 23466, 9 23464, 10 23476, 11 23471, 12 23475, 13 none, 14 23479, 15 23478, 17 23468,
  18 23474, 19 23472, 20 23463, 21 23467`. The port had 2, 5, 10, 13, 14, 15, 17, 20, 21 wrong (they were visual guesses; the "sure" meat and pain killer
  were swapped with the frog / excitement pill). Hamburger (13) has **no** icon in the original, only the card. Meat's skewer is long, so the port scales it
  .6 and moves it left to stay in the card's icon slot.
- Checked on screen with `TOD_ITEMTOUR=1` (cycles every card, one per 200 frames, during typing): all 20 cards now show the right title, effect line and icon
  (Life+1, Gold Frog +400pts, Pendant +50pts, Diamond +100pts, Balloon Head Meat, Tranquilizer (7/8/9 pink / yellow / blue syringe), Excitement Pill,
  Alien Dictionary, Goldman's Statue, Attitude Burger, Zombie Suit, Citizen Suit, Golden Hands, Molotov ...).
- **Gold Frog +400pts: closed, the port matches the exe (s67).** The pickup path `0x454BD0` adds points for items 2..4 from the byte table `0x005B5EC0`
  (`[0, 0, 0, 50, 100, ...]`, item-indexed): frog 0, pendant 50, diamond 100, through `0x484E60` for every player in game. So the original's own frog pickup gives
  **0**, although its card prints "+400pts"; `TypingOriginalPickup` (frog 0, pendant 50, diamond 100) is identical. Not excluded: the frog's word score (the typed word's
  own points) is separate and unchanged; this was not measured against the original.
- Spawn-record items per chapter (`TOD_PICKUPLOG=1`, full warp runs of Arcade 1-6): all fixed items and random groups come from the same script records and
  the roll tables match Todus.exe byte for byte (row 10), so the per-spot *sequence* needs no separate comparison; the logged spots are in
  `docs/tod-parity/ITEM-SPOTS.md`.

## Finding original sprites without the original exe (2026-11-05 recipe)

The English-PC `Tod_e.exe` is not needed to look at the original's art: the prepared bank `game/typing_reference.bank` holds
the sprite table (ids `0x4000 + n`, `SourceSprite`), the texture descriptors and the PRS-compressed texture files. A scratch
tool (`~/tod-work/scan/dump_sprites.cpp`, linked against `libgame.a`) walks all 4053 sprites, decompresses each file (u32 size +
PRS), decodes with `DecodeTexels` + the bank's palette and writes PPMs of the sprites in a size window; a contact sheet then
shows the candidate. That is how the skip hint (`scr_common.bin`, sprite `0x20F`, 256x32, orange) was found. The same method
finds the PERFECT/health bar sprites (row 12) and the unknown item icons.
Measuring screen positions: the original runs at 640x480 1:1 in the nested Xephyr display, so a sprite's on-screen bounding
box minus its in-texture box gives its top-left; `TypingSprite(id, x, y)` centres the sprite on (x, y).

## First pickup at the arch scene: not always Meat (2026-11-05, local runs)

Original, first single-letter pickup (the woman running through the arch, same scene each time), letter always differs:
Z -> Balloon Head Meat, R/H -> Meat, C -> Meat, V -> **Tranquilizer / Zombies weaken**, (refbox run 4, K -> Tranquilizer).
So 3 x Meat, 2 x Tranquilizer: an item roll with at least two outcomes, NOT a fixed Meat. The user's belief "the first pickup is
always Meat" is therefore not confirmed; the port's per-run randomness may be right. Still to check: the port's own item at this
spot (`ctl.py autotype --stop-when "s['pickup']>0"` and read `state.item`; the first attempt timed out before a pickup),
and the probability split (needs ~10 more original runs: `tools/pi/local/first_pickup_runs.sh N`). Items come from the spawn
record (`ParamS8(0)` of type 0x41, `world_typing.cpp` ~279), the gun game's `ItemPick` roll (`world_modes_items.cpp`) is a different path.


## Original, first pickup at the arch scene (local Wine, 2026-11-05)

9 usable runs (`~/tod-work/first1..9`; 4 and 5 show no card, run 10 never started): **Balloon Head Meat 3** (runs 1, 2, 8),
**Pendant +50pts 4** (3, 6, 7, 9). With the earlier 5 runs (Meat 3, Tranquilizer 2) the first pickup is random: Meat, Tranquilizer
or Pendant. Port: item 19 in one run (stocked item).

Driver notes: the original's start-up "Attention ... will be used" dialog (the game's own D3D device check, hard-coded in
`Todus.exe`, no setting) is clicked away by `tools/pi/local/launch_original.sh` (`dismiss_dialog.py`). `--start` used to leave the
10 s Chapter Select unanswered because `in_play()` counted the chapter select's white paper banner as the in-play text; the box is
now right of the banner.


## Boss mode (2026-11-05)

Original: main menu -> down x5 from Arcade -> Return -> Judgment is the first entry -> Return starts the knight fight straight away
(no banner; Zeal's 3-2-1 counter shows there too). Captures: `~/tod-work/bossmode1` (0.5 s steps). Port: `play game --typing --boss`
(new option, game type 3 + scene 0x10 in the direct start) shows the HOTD2 boss select; Return = START; the fight itself plays
(Judgment card, knight, Zeal with the counter). Captures: `~/tod-work/pbossmode`. Rows 14-16 above.


## Monkey dies after its third word (s20, 2026-11-09)
A word finished while the monkey (actor 0x31) was in flight (flag 0x100) did 35 HP, but `Hits` (world_st2_actor31.cpp) turned the hit into a deflect and skipped the reaction, so the third word left it at hp -5 without dying (it kept jumping, no word box). `EnemyTask::typedFlightHit` marks such a hit: it is no longer a deflect and starts the normal flinch / death behaviour.

## Test speed-up (s20)
`TOD_WARP=N|/path/file` multiplies the simulation steps per presented frame (file is re-read every 30 frames), `TOD_AUTOTYPE=1` types the selected word for the player in every mode (the demo's auto typer). With `--seed 1`, WARP=4 reaches the crate woman (section 9) in ~40 s instead of ~185 s; set the file to 1 when the scene starts (the log of the previous rescue, kind 32, is a good trigger) to take dense screenshots.
