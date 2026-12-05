# Original TOD front end: measured flow (2026-11-05)

Recorded from the original on Xephyr :7 with `tools/pi/local/record_original_menu.sh` (ffmpeg x11grab 15 fps, keys through
XTEST, key times in keys.log). Times are seconds of video, game area = top-left 640x480 of the 1024x768 screen.

| t | event |
|---|---|
| 0-8 | Wine start, hard-coded D3D dialog (clicked away by launch_original.sh) |
| ~8 | SEGA logo ("PRESENTED BY SEGA"), then Smilebit logo ("Developed by"). **Enter does nothing here** (first try pressed at 11 s, ignored) |
| ~13.5 | intro movie: "1998, 12, 18" on red streaks, then the Curien mansion story with subtitles; "PRESS ENTER KEY" overlay (blinks) in every part; Enter skips it. Whole movie is longer than 50 s (ends on its own too, goes to the title) |
| 19.5 | Enter (6 s into the movie): **hard cut to the title** |
| 19.5-28.2 | title: 3D Venice street, camera moving, big "THE TYPING OF THE DEAD" logo upper left (about 480 px wide of 640, character on the right edge), "PRESS ENTER KEY" blinking under the logo, "PRESENTED BY SEGA", "(c) SEGA CORPORATION, 2000" |
| 28.2 | **attract mode** (no input for 8.7 s): hard cut into Arcade scene 1 with tutorial bubbles ("Type the word indicated on screen." ... "The game is over when you run out of life marks." "The first letter typed will target a zombie."), "PRESS ENTER KEY" bottom centre, PERFECT 00 / life marks HUD |
| ~43.5 | attract ends by itself (15.3 s) -> hard cut back to the title (same title as before) |
| 44.7 | Enter on the title: the scene changes to a **night street** backdrop (dark blue/teal, moon, same logo at the same size and place), after ~1 s the menu carousel fades in at the bottom centre. A second Enter 1.7 s later was ignored (still Arcade). |

Menu carousel (centre bottom, serif font): current entry large and bright, previous entry small above, next entry small
below. Order, wrapping both ways: **Network, Arcade mode, Original mode, Tutorial mode, Drill mode, Boss mode, Rankings,
Options, Password Entry**. Opens on Arcade mode when coming from the title.

Port today (`--typing-home`): night-shift menu = list ORIGINAL / DRILL / LEADERBOARD / OPTIONS / EXIT, small logo top
left, HOTD2 logo, ONLINE LOBBIES panel, live demo behind (`port-home-menu.png`). None of it matches.

Files in the original install that belong to this: `tex/scr_title.bin`, `tex/scr_tod_les_title.bin`, `tex/komono_title.bin`,
`pol/komono_title.bin`, `cam/cp_title.bin`, `sound/voice/org/Title_TOD.wav`, `sound/SE/ETC/vo_title_16k.wav`.

## Where the intro and the attract mode come from (checked 2026-11-05)

- The install has **no video files** (no avi/bik/mpg/sfd): the intro is engine-rendered, like HOTD2's story modes 10/11
  (`evt/advevtbl.bin` 11.7 KB, `evt/adv2evtbl.bin` 3.5 KB, file-name table entries in Todus.exe at 0x4F2B74 / 0x4F2B70).
  The port already has modes 10/11 ("partly", notes/agents/frontend.md).
- The attract mode: Todus.exe names `cam/cp_demo.bin`, `cp_demo2.bin`, `op_demo.bin` (table entries 0x4F2AD0 / AD4 / B08).
  HOTD2's attract replays recorded inputs (`etc\key_N.bin`, absent from the install). TOD ships **no** `key_*.bin`, so the
  tutorial-bubble demo is not an input replay; it is driven by event/lesson data (`lesevtbl`, `traevtbl`, `cp_tuto`,
  `tutorial.bin` string in Todus.exe). Which table exactly: still to be found (TOD's demo table is not at the HOTD2 layout).
- The Sega / Smilebit logos are skipped in the port (user, 2026-11-05).

## The idle loop of the original (4 min recording, nothing pressed; `tools/pi/local/record_original_idle.sh`)

Video seconds after the D3D dialog: Sega logo, Smilebit logo -> **intro** (engine-rendered story, "PRESS ENTER KEY" on
top, about 150 s, ends with the "TYPE OR DIE!" card and a bird's-eye shot) -> **title** ~9 s (8.7 s measured twice; this is
the engine's 480-frame title) -> **how-to-play** (mode 9, tutorial bubbles on the arch scene, ~34 s: "Type the word indicated
on screen." / "Type the word correctly to destroy the zombie." / "The game is over when you run out of life marks." / "The first
letter typed will target a zombie." / "To cancel a target, hit the Esc key." (keyboard icon) / "When you use the Esc key,
everything you have typed will be deleted." / "No mistake point will be added when all words are typed correctly and all zombies
are destroyed." / "The less mistakes made the more points will be added." / "When the point gauge is full you will gain a life
mark.") -> **demo** (mode 5): Venice alley, card "MISSION  Defeat 10 zombies in 30 seconds", then the bot types the words
(countdown 30 .. 0, "Rest 10 x <icon>"), ranks shown -> back to the Sega logo -> intro -> ...

This is the HOTD2 engine's `Mode_Next` cycle 3 -> 9 -> 5 -> 11 -> 10 (see notes/agents/frontend.md), so the port's
existing mode machine (world_front.cpp) is the frame: what changes is the TOD data and TOD-specific content per mode.
Todus.exe: demo table at 0x597c78 (12-byte records, same entries as HOTD2: (event 0, scene 4), (1, 28), (3, 5), then -1),
the cycle function is at 0x411850 (HOTD2: 0x00426800); event-name table 0x4F2B70.., event mode -> name index table 0x5B7F38
(modes 0-5 = st1..st6, 6 tra, 7 trn, 8 les, 11 end, 12 adv, 13 adv2). TOD ships no `key_*.bin`, so the demo's typing is the
engine's bot (find it: the auto-gun path used when game mode == 5, `[0xa39bd8] == 5`).
The first take (Enter on the intro at 19.5 s) showed the how-to-play only 15 s before returning to the title, the
unattended loop shows ~34 s: the unattended timing is the reference.

## Work packages (order)
A. Title (mode 3): TOD title scene (cp_title, komono_title, scr_title), logo at the original size, blinking "PRESS ENTER KEY",
   "PRESENTED BY SEGA", copyright line.  B. Menu: night-street backdrop + carousel (Network ... Password Entry).
C. How-to-play (mode 9) with the TOD bubbles.  D. Demo (mode 5): the "Defeat 10 zombies in 30 seconds" run with a typing bot.
E. Intro (modes 10/11 data adv/adv2).  F. Replace the night-shift menu in the `tod` target.

## Implemented in the port (2026-11-05, packages A + B; `src/game/world_tod_front.cpp`, flag `--tod-front`, default in the `tod` target)

How the original builds its front end (Todus.exe disassembly + reading the running original through `/proc/PID/mem`; ids are the
English-PC sprite / model / camera ids of `typing_reference.bank`, which Todus.exe shares):

- **Title (mode 3, Todus 0x497860, task 0x497A80).** Frame counter 0xA12724; the title is entered at 0x35C (860) from the intro or
  the attract mode (flag 0x5EFB78) and ends at 0x564 (1380): **520 frames**. Enter after more than 2 frames -> menu (0x4979B0).
  Scene = sky + the five models of the section list {1,2,3,0x22,0x2E} of table 0x5966D8 (models 0x1887 0x18B7 0x18B8 0x18C0 0x18A9, the
  bank maps them to native ids), camera **path 0x12 evaluated at tick = counter** (860..1380; below tick 480 the camera is lowered to
  y = 14.53; the bank holds the path as camera 0x4012 and it matches the original's memory at ticks 892 / 1325 exactly). Overlay
  sprites (depth 1): logo strips 0xB61..0xB65 at (0x24 + 0x80 i, 28), "PRESENTED BY" 0x970 at (372, 379) flags 0xA, SEGA 0xB15 at
  (320, 454) flags 0xE, copyright 0x247 at (183, 426). "PRESS ENTER KEY" = sprite 0x974 at (160, 335) flags 5, blink `(counter & 0x20) == 0`
  after 4 frames (0x410EF0). Not ported: the ten small people walking in the street (0x497F60) and the character actor 0x1CFA.
  Side by side with the original at ticks +14 / +150 / +390 the picture is the same.
- **Menu (mode 4, Todus 0x498100).** Backdrop = 2D tiles: sprites 0x757 + row * 5 + col (128 x 32, 5 x 15) at depth 600, logo strips at
  depth 500; the carousel = **3D text models 0x13A2 + {0,1,2,3,4,6,7,8,9}** (table 0x5E87E8), drawn in view space with
  translate (0, -19.7, -84.4) (0x5E87DC), rotate X by `i * 65536 / 9 - cursor * 65536 / 9 + 0xF97C`, scale 1.6 for the selected entry
  and 1.0 for the others, brightness 1.0 / 0.5; a press turns the drum in 8 frames, sound 0x3E16A9. **Drum order (cursor 0 = Arcade,
  the menu opens there):** Arcade, Original, Tutorial, Drill, Boss, Rankings, Options, Password Entry, Network - Network is the
  last entry and appears above Arcade through the wrap. Title voice 0x20000131 on entering title and menu.
- Mapping (updated 2026-11-06): Arcade -> **Mode Select** (Training / Story cards, sprites of typing_scr_tod_msel: title 0xDBD (64,49), "Press the
  enter key" 0xBD6 (192,81), cards 0xDBE (46,151) / 0xDC0 (340,151), teal frame 0xDC2, zombie hands 0xDC1 on Story) -> Story -> **Chapter Select** (the
  port's chooser opened on the first stage frame; title 0xB9A (64,49)) -> the campaign with the saved rules. Training Mode (the tutorial missions, event
  mode 6) is not ported. Original -> straight to the Chapter Select. Drill -> already in the original look (agent, filmstrip, detail page). Boss -> the boss
  select (docs/tod-parity/boss). Rankings -> list screen (blue wall back2 tiles 0x8A.., title 0xB60, six rows, EXIT 0xAB9) whose rows open the port's
  leaderboard page (original list pages not ported). Options -> list screen (title 0xEC3, 11 rows; Difficulty / Life / Continue / Word Size edit the port's
  typing options, Display Adjustment / Sound settings open the port's options, Default resets). Password Entry -> the door screen (strips 0x950.., title
  0x955, 0x958, 0x973), no password accepted yet. Tutorial and Network do nothing. The backdrop of Mode/Chapter Select is **stage 0 scene 1, the library hall** (user's hint; the interior entered
  in chapter 1): Arcade/Original start that scene with the saved rules (`front.todSelectStart`), a frame is captured once ~60 frames are drawn and replayed
  while the screens are shown (`todFrozenDraws`, world_player.cpp / world_front.cpp), the chooser opens over it (`front.todBackdrop`). The scene's
  letterbox bars still show and the original's static camera angle is not matched. The Text font of the lists is the HOTD2 menu font (the original uses its own Celtic-style sprites).
- A bug found on the way: the renderer's red-blood texture replacement (`AssetStore::ResolvedTexture`) matched global texture id 0xE7B
  of title tile 0x797 (HOTD2's blood texture has the same id): prepared `typing_scr_*` screens (except the blood ones) are now excluded.

### Not done yet and why
- **Intro** (modes 10/11 with TOD's `advevtbl.bin` / `adv2evtbl.bin`, which differ from HOTD2's) and **attract / how-to-play** (the TOD
  lesson event table `lesevtbl.bin`, `traevtbl.bin`, speech bubbles, the typing bot): the bank has no stage for event modes 6 (tra) and
  8 (les) and no intro data, and `typing_lesson` (op 0x69) is not implemented in the event runner. They need an importer extension
  (read from the install's `evt/*.bin`, offline) plus the lesson ops. Until then the TOD title simply restarts after its 520 frames.
- (done 2026-11-06, see the mapping above) the select screens; still open: library backdrop, original ranking list pages, password entry, Tutorial/Training.

## How-to-play (game mode 9) of the TOD front end - analysed 2026-11-05 (Tod_e.exe RIP, addresses of that build)

Reading the running original (`/proc/PID/mem`, globals: game mode, event mode, frame counter) shows the idle loop is **logos -> intro
(mode 11, adv2evtbl) -> title (mode 3) -> how-to-play (mode 9, ~38 s, no event file) -> demo (mode 5, st1evtbl + typing bot) -> logos**.
The mode functions are called from a jump table at Tod_e 0x452184 (mode 3 = 0x497680, 4 = 0x497F00, 5 = 0x411820, 9 = 0x4AB840,
10 = 0x401000, 11 = 0x401160).

Mode 9 is the HOD2 how-to-play scene reused: floor model 0x18AE (= HOD2 0x17FA), camera path 0x2E (= cp_tuto 0x1E, identical file; holds at
script tick 60, ends at tick 0xE6 or script frame 2280), zombie A at (-5.5, 1.9, -292.3) with the same motions (TOD ids 0x41C/0x437/0x40A/
0x40C/0x40F/0x415 map to HOD2 0x3E3/0x3FE/0x3D1/0x3D3/0x3D6/0x3DC through the bank). What is new: the **script counter 0x83956C** with the timing
table 0x5E9F50 (120, 360, 600, 840, 1080, 1320, 1560, 1800, 2040, end 2280) and the **ten speech bubbles** of the table 0x5E9E88
(sprite, frames, x, y): 0xBE7 (36,194) "Type the word indicated on screen.", 0xBD5 (23,164) "...correctly to destroy the zombie.", 0xDEC
(120,272) "The game is over when you run out of life marks.", 0xE4D (16,172) "The first letter typed will target a zombie.", 0xBD7/0xBD8
(40,140) the Esc-key bubble in two 30-frame variants (shown 5,5,4,5,4 from tick 1080), 0xE6B (14,178) Esc deletes what you typed, 0xDED
(66,82) no mistake point, 0xB9B (186,80) fewer mistakes -> more points, 0xDAC (140,274) full gauge -> life mark. Bubbles are drawn by
task 0x4AD130 with Spr_DrawSimple (depth 1) for their frame count.
Ported (2026-11-05, `TodTutorialFrame` in world_tod_front.cpp, compared with the recorded original frame by frame at 12 moments):
three zombies A (kind 7, 'Rip'), B (kind 0x13 at (5.6,1.9,-287.3), 'Hyena') and C (kind 7 at (-20,1.9,-230), 'Miss', box from tick 780)
driven by the script counter; the shot function 0x4AD2A0 is refused while slot 0 of the array 0x83911C is -1 - **the array starts at
-1**, so A's shooting phase is skipped (the script jumps from 250 to 359, which is why bubble 1 shows ~110 frames early in real time) and
the 'refused' branch is what kills a zombie (sound 0x17A9, death motion 0x415, box off, RANK popup A / B). B takes the hit flash at tick 579
(lives 3 -> 2, flash model 0x96A, view shake). Shot flash = task 0x4879C0 (models 0x175 / 0xBAD + frame, scales 0.05 and 0.05 * 0.25).
HUD: label sprite 0x62B (20,420), life icons 0x736.. (0x34 + 0x20 i, 420), PERFECT 00 and the point gauge (HudModel 0x1CAB.., 0x1C28/27/26),
gauge filling from tick 1920 to 2020, then lives blink 3/2. Word posters = the arcade's frame + two lines (colour by distance 20..60),
RANK popup = the arcade's completion popup (0x1B80, 0x1CC3, 0x1CC4 + grade). "PRESS ENTER KEY" at (160, 398) in mode 9.
The bot's typing is read off the recording: slot 0 of the array 0x83911C is valid only while a word is being typed (so 0x4AD2A0 accepts a shot
only then, and the first refused check kills a zombie); letters of 'Rip' at script 222 / 232, complete 243 (RANK A), 'Hyena' 1444 / 1456 / 1469 / 1481,
complete 1494 (RANK B), 'Miss' selected from 840 until the Esc cancel at 1290 and typed again 1690 / 1700 / 1710, complete 1750 (RANK B). A zombie's
death resets the script counter (A: to 359, B: to 1441, C: to 1561), which is why the real time of the later bubbles is earlier than the table. The selection
marks shrink over 12 frames. Whole mode: 2303 frames in the port, ~2298 in the original; Enter returns to the title.
Differences left: the point gauge fills about 25 frames later than in the recording; sounds are the ones named in the code (none verified by ear).

## Demo (game mode 5) - ported 2026-11-05

The idle loop's demo is the arcade engine on the English PC demo table 0x59390C: stage 1 scene 4, stage 2 scene 28, stage 4 scene 5, 1536 frames
each (the table the menu preview `World::StartTypingAttract` already used; the recording shows scene 4: "MISSION - Defeat 10 zombies in 30 seconds",
the countdown 30..0, "Rest 10 x", hammer zombies, RANK popups, "MISSION COMPLETED" with the reward). `TodDemoStart` (world_nightshift.cpp) starts it inside
the front-end world exactly like StartTypingAttract (rank 7, 5 lives, free play, demo index, music 0x10000001 / 0 / 0x10000010), the HUD of the
typing game (PERFECT, life icons) is hidden, "PRESS ENTER KEY" blinks at (160, 335), any start key ends it (`World::TodDemoAbort`), the host types for the player
(`play.cpp`, 15 characters per second, the selected word first) and the next idle loop takes the next demo. Compared with the recording the opening
(RANK A pair at ~150, mission card at ~600 frames) matches; the original kills the first challenge zombies faster (Rest 8 after 2 s).

## Intro (game modes 11 and 10) - ported 2026-11-05

The original's intro is the HOD2 story-sequence modes with TOD's own event programs: **mode 11 = adv2evtbl** (the red "Curien case" story with subtitles,
~79 s in the port) followed by **mode 10 = advevtbl** (the Venice story, credits "Harry & Amy", "TYPE OR DIE", ~62 s), then the title (together ~140 s,
the recording's ~150 s including the logos). Both stages are in the prepared bank when it is built with `import_typing_reference.py --extra-stages 10,11`
(actor 0x50 = the title cards is a scalar-only actor; `~/tod-work/bank-ext/typing_reference.intro.bank` is the shipped bank plus the two stages,
audio sections unchanged). The TOD front end boots into mode 11 when the bank has the stage (else straight to the title), Enter skips to the title, the demo is
followed by the intro, and "PRESS ENTER KEY" blinks over it at (160, 335). Letterbox bars and subtitles are the same as in the recording.
Idle loop in the port now: intro (11, 10) -> title -> how-to-play -> demo -> intro ...
