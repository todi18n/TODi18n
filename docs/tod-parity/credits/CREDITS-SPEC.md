# Arcade ending: the typed credits roll (decoded 2026-11-24, session s112)

Todus.exe (English PC build). Tooling: `~/projects/todi18n/wine/warp_jump.py credits --autotype` jumps into the roll without playing
Arcade (writes sub-state 7 during the first stage); the stage-sub-state variable is 0xA39E28, the stage mode 0xA39BD8 (6).
Disassembly used `objdump -d -M intel` on the exe (Ghidra has no functions in 0x41ED60..0x41FDA0).

## Flow

Arcade end (game type 0, also type 1 "Original"): sub 7 (0x41EA80) -> roll = sub 8 (runner 0x41EBA0, setup 0x41ED60, timeline task 0x41F050)
-> when the timeline reaches phase count+6 it sets 0xA379F8 = 1 and the runner sets sub 11 / 12 (profile entry, result book).
Game type 4 (Boss mode STAFF ROLL AC/DC) runs the same task with no typing and goes back to the boss select.

## Typing

The roll is TYPED in mode 6 sub 8 (prompt controller 0x4B2C80 is created per line by 0x41F7D0 when 0xA39BD8 in {5,6,9}).
Without typing nothing happens: names scroll on fixed frame counts and the capsules stay closed. Original `autotype=1` types it.

## Tables (two sets, picked at setup by game type 0xA3CAE0: 0 -> set B, 4 with boss entry 0xA -> set B, else set A)

| | set A (0x1B = 27 sections) | set B (0x15 = 21 sections, Arcade) |
|---|---|---|
| frames per phase | 0x4DDAD8 | 0x4DD9B0 |
| capsule trigger line | 0x4DDBD8 | 0x4DDA7C |
| list ids | 0x4DDB64 | 0x4DDA20 |

Set B, read from the running game (phase index = 0x5F71F0, 0 = intro):
frames `330 240 240 600 240 600 240 600 240 240 240 600 600 240 240 240 600 240 240 240 240 720 270 270 480 300 600 240 2889`;
trigger line (-1 = none) `-1 -1 -1 3 -1 2 -1 2 -1 -1 -1 4 1 -1 -1 -1 4 -1 -1 -1 4 1` -> exactly 8 capsules open, at phases
3 (3rd line of the section), 5 (2nd), 7 (2nd), 11 (4th), 12 (1st), 16 (4th), 20 (4th), 21 (1st).
Phases 1..count carry the sections (headings PRODUCERS, DESIGNERS, WORD EDITORS, ... SPECIAL THANKS TO); count+1..count+4 =
backdrop/"Presented by SEGA" scenes; **count+5 = the password card (600 frames)**; count+6 ends the roll.
Motion list for the 8 capsule actors + 24 entries: 0x597F5C (257 258 259 260 261 263 ... 281 258), 21 / 27 sections.

## Counters (live)

| address | meaning |
|---|---|
| 0x5F71F0 | phase index of the timeline |
| 0x5F71E4 (byte) | lines typed so far |
| 0x5F7230 | lines typed within the current section (reset to 0 at section start) |
| 0x5F71EC | capsule index of the current trigger (+1 at each trigger section) |
| 0x5F71FC[8] dwords | capsule released flags (set 1 when line == trigger; the actor animates out of the glass) |
| 0x5F7234 | `rand() % 3` taken at setup = which password the card shows |

A line typed completely sets bit 0x4000000 of the line task's flags; the line task (0x41F8F0, 0x13F8-byte tasks, slide kinds 1/2) then
plays sound 0x116A9 (every line) and, when `0x5F7230 == trigger[phase]`, sound 0x2F16A9 and releases capsule 0x5F71EC.
Result with every line typed (autotype): 21 typed lines, 8 of 8 capsules released (`credits-all-capsules-open.png`).

## The password card is shown only if ALL lines were typed, and is RANDOM

0x41F0A2: at phase count+5, if `typed < count (21)` the phase is skipped (phase++), also skipped for game type 4; otherwise it plays.
0x41FC70 draws it: `0xBFA..0xBFE` (5 header pieces, x = 0x40 + 0x80*i), `0xC01`, `0xC19`, the 7 password letters as sprites at
x = 0xD0 + 0x20*i (y 240, ids from the table `0x598010[0x5F7234]` -> three 7-dword arrays at 0x597FBC / 0x597FD8 / 0x597FF4), then `0xC12`.
**Index = rand() % 3: 0 = BBCDTBC, 1 = DOAKSIM, 2 = STKZJGH** (sprite ids bf9 bf9 c00 c02 c13 bf9 c00 / c02 c0d bf8 c09 c11 c07 c0b /
c11 c13 c09 c1a c08 c05 c06). That is why earlier warp runs showed DOAKSIM twice and a later run BBCDTBC; it corrects
`password/PASSWORDS.md` section 5 ("always DOAKSIM"). Also: all three are the VS CPU unlock words (flags 0x40 with #0-2).
So a player who misses a line gets NO card and no password.

## Not yet decoded (for the port)

* The 3D hall: eight capsules in a row (top 240 px, bottom black), a man in each, camera; the 24-entry motion list 0x597F5C and
  the release animation (zombie smashes the glass, dances: `credits-presented-by-sega.png` shows two broken capsules).
* Per-line text: yellow + white copies, side/slide direction from `rand % 3`, font sprites of the headings; name strings in .data (VA 0x5EA01C...).
* Exact scoring effect of typing (none seen), "THE END" fade after the last section, sub 11/12 hand-off.

## Port notes (s113)

* One line per phase 1..21 (line index = phase - 1, names at 0x58E2D8, 12-byte entries {len, text VA, copy VA}); a section = run of equal heading ids
  (list[1..3] 0xB49, [4..5] 0xB45, [6..7] 0xB3F, [8..11] 0xB4A, [12] 0xB52, [13..16] 0xB55, [17..20] 0xB53, [21] 0xB40) -> 8 capsules, one per section.
  The trigger counts typed lines within the section; the section counter and capsule index advance at the last frame of the section's last phase.
* The line text comes from the typing word list type 3 (0x4B41E0), index = line counter 0xA39E4C; 'typed >= 21' therefore means every line.
* Heading sprite (id, 320, 260), full alpha, fading over the last 120 frames of a section's last phase. Card sprites drawn as listed above.
* Line motion (0x41F8F0): state 0 drifts x left with v -= typed*0.002+0.02 (clamp -2); kinds 0/1 for 90 frames then state 1 sinks y until < -22; kind 2 (the last line) runs 180 frames.
  The port approximates the screen mapping only (constants 0x4DD33C/0xA0FD90 give the start position; not resolved).

## The hall: what step 2 has to build (s113 findings, from 0x41EA80 / 0x41EC40 / 0x41EE60 / 0x41EF10)

* Sub 7 (0x41EA80) sets event mode 0xA0EF88 = 11 (= adv2evtbl.bin in the importer's numbering; that file only has scene 0, the roll does NOT run an
  event script from it) and scene 0xA0FBF4 = 2 (two players) / 1 (0xA378C0 != 0) / 0. It then queues resources (queue 0x835C30, 16-byte entries):
  0x496680(0xC) type 0xB; 0x496600(0x31), (0x2D) type 8; 0x496300(0x92), (0xF7), (0xF8) model files; 0x496580(0x1D3) type 6;
  0x496280(0x1B9A), (0x12A0) per-id requests. In Todus.exe's file-name table at 0x4F1BE4: 0x92 znsam2b, 0xF7 tod_ext04, 0xF8 tod_ext05, 0xC bg_adv11 (indices
  not yet checked against the per-type tables; the importer uses Tod_e.exe addresses, Todus.exe differs).
* Camera task 0x41ECC0 (created by 0x41EC70): camera context 0xA12D60, preset 0x105 evaluated over 0x78 (120) frames by 0x40E8C0 / 0x40E1C0, then held.
  The frame callback 0x41EC40 calls 0x41EC70, the scene draws (0x44FFE0, 0x4843B0, 0x484350, 0x484450, 0x47F0F0, 0x4AECF0) and then setup 0x41ED60.
* 8 capsule actors (0x41EE60): model 0x160, x = -42 + i * k (0x4DD32C / 0x4DDC50 / 0x4DDC4C), skeleton init 0x4742D0, motion list 0x597F5C stepped by
  0x41EF80 (motion 0x160 holds until the released flag 0x5F71FC[i] is set, then plays the list; durations from the table at 0x502438).
* Not yet known: how the background hall is built (bg_adv11 is a guess), the man models, whether the port's bank holds them.

### Resource list of the roll, decoded with Ghidra + objdump on Todus.exe (s113)

Queue entry = {type, ?, id, state}; dispatch table 0x5E86F8 by type (each type a state machine; sub-table by entry+0xC). Name tables in Todus.exe
(NOT the Tod_e.exe addresses of the importer): pol 0x4F1BE4 (355 entries), tex/sprite 0x4F2170, motion 0x4F2A04, camera 0x4F2ACC. Formats `cam\%s`, `mot\%s`, `tex\%s`.
| call | type | id | file |
|---|---|---|---|
| 0x496300 (flags 0xA39E40 & 0xC0 are 0 here, no remap) | 3 pol file | 0x92 / 0xF7 / 0xF8 | znsam2b.bin / tod_ext04.bin / tod_ext05.bin |
| 0x496600 | 8 motion file | 0x31 / 0x2D | zom.bin / playerend.bin |
| 0x496680 | 0xB camera file | 0x0C | cp_end.bin (preset 0x105 drives the camera, 120 frames) |
| 0x496580 | 6 sprite/texture file | 0x1D3 | scr_tod_ext02.bin (the card / roll art) |
| 0x496280 | 0/1 model by id | 0x1B9A, 0x12A0 | (file not yet found; ids >= 0x1000 are TOD-only models) |
The capsule actor is actor KIND 7 (0x4742D0: kind word at +0x60; model struct 0x502098[7] = 0x4F80F0, skeleton 0x559BA0[7] = 0x556DD0); 0x160 in the actor is a MOTION id.
Its node table at 0x4F7FC8/0x4F80C8 lists body-part model ids 0x229F 0x22C0 0x22C3 0x22C6 0x22CF 0x22D3 0x22D6 0x22D9 0x22DC 0x22E2 (the man in the capsule).
Left to find: the hall background / capsule glass (0x1B9A, 0x12A0?), the file holding models 0x229F..0x22E2 (tod_ext04/05 or znsam2b), the draw order.

### The hall as ported (s113)
* Hall = model id 0x1B9A (bank/native id via `typingReference.SourceModel`), capsule = 0x12A0 (8x at x -42, z 63 - 18 i, yaw 0x4000), camera = prepared
  camera id 0x4105 (cp_end.bin preset 0x105, already in the bank) evaluated at min(frame, 120): ends at (130.1, 5.2, 0) looking -x. Projection centre y = 180 gives the
  original's framing (capsule tops y 105, bases 215 of the top 240 px); the lower half is a black 0xE36 tile at depth 8 (3D is depth tested against sprites).
* The men: kind-7 enemy skeleton drawn as the Drill scenes draw actors (EnemyInitPose + AnimDraw with `residency` off and a NativeModelDrawScope), flags 0x8000000|0x40000,
  motion MappedMotion(0x160) held at frame 0 until released; released men play the global dance list 0x597F5C (23 entries, lengths 0x502438[m], counter = global tick).
* Glass (0x41FDA0): capsule model 0x12A0 until released, then model 0x1C28 + flag (flag 1..0x78, +1 per frame, one model per frame = the shattering, stays on 0x1CA0); capsule x = -40.
* Men (0x41EF80, only for released men): idle motion 0x160 plays out its 119 ticks (stepping out), then a blend (AnimBlendTo, 5) runs, else the counter follows the global dance tick; a motion change blends to the dance five ticks ahead (0x41F010, 24-entry list). Persistent actors in the port.
* Checked s113 against the original (memory read of the camera context 0xA12D60 = 130.1366, 5.1649, 0; mean colours of wall, floor, glass, pedestal within 2/255; projection centre (321, 181) aligns the images to the pixel). Remaining differences are texture filtering and the men's pose phase.

### Line motion, exact (s113, measured on the original with /proc/PID/mem + screenshots at frozen frames)
Line task fields: +0x10C x, +0x110 y, +0x114 z = -40, +0x1314 state, +0x131F kind, +0x1330 counter, +0x1374 v. Start x = 16000/focal = 24.9919, y = -5200/focal = -8.12236.
Screen: yellow row centre x = 320 + focal*x/40 (= 16.005 px / unit), y = 166 - 16.005*y; the white copy 26 px lower, same x; text advance ~11.5 px / char.
T = typed lines so far (0x5F71E4). Lines are independent tasks: one per phase, they live 500+ frames, so several lines are on screen at once (prompt slots 0xA39600[14]).
* kind 0 / 1: state 0 (counter 1..90): v = clamp(v - (T*0.002 + 0.02), -2, 2); x = max(0, x + v). State 1: y -= T*0.001 + 0.03 (kind 1: x 5/9); killed when y < -22.
* kind 2 (the last line, count - 1): state 0 for 180 frames as above, then counter = 0, v = 0, state 1: v = clamp(v - (T*0.002 + 0.02), -1, 1); x += v (drifts left, ends near -135); killed when counter > 180.
* kind 1 = index 18 (set B) / 20 (set A) ("THE HOUSE OF THE DEAD TEAM"); kind 2 = index count - 1.
* A typed line is destroyed at once (0x4370C0); which line a key goes to is the typing prompt system's (first letter), the port picks the oldest matching line.

### Pixel parity of the hall (s113): mean abs difference to the original 11.7 -> 4.6 of 255 (top 240 px, frame ~120 of the roll)
* The original's D3D textures have no mip levels: the hall, capsule and men draws set `noMips` (this was the blur).
* Projection centre (320.65, 180.7) (sub-pixel search; (321, 181) was only pixel-aligned).
* TOD kind 7 = the same 15 nodes / models as the port's native kind 7 (TOD 0x22cf.. = native ids - 918), so the men are the right models. Left: the man's head is bowed in the original
  (only the crown shows) and upright in the port; body pose and everything else match. Cause not found (node 2 / head motion channel of the TOD motion 0x160?).

## The pages after the lines, music, key sounds (decoded 2026-11-25 from Todus.exe 0x41F050 + recordings of the original at warp 24 -> 1)

n = 21 (set B). Frames per page: n+1 270, n+2 270, n+3 480, n+4 300, n+5 (card) 600.
* Music: setup 0x41EB65..75 calls Snd_PlayGameSound(0x10000000) (BGM table key 0x90000000 in game mode 6 -> bgm/ST2.wav). 0x80000001 at the card (0x41F648) is Snd_Command "stop all sound effects", not a music stop.
* Key sounds: every typed letter plays the shared word-prompt feedback (gun5 0x3416A9 / miss 0x5517A9 via TypingKeyAudio), a finished line adds 0x116A9.
* n+1 / n+2 (0x41F6C1): alpha = 1 for |t-135| < 75, else 1 - (|t-135|-75)/60. n+1: sprite 0xB44 (Smilebit "Developed by") at (320,290); n+2: 0xB46 "Presented by" (320,275), 0xB42 SEGA logo (320,348), 0xB4E "(c) SEGA CORPORATION, 2000" (320,434).
* The black plane (exact, ported in `PlaneState`, credits_roll.cpp): page 0 frames 0..179 (0x41F0FD) and page n+3 frames 0..179 (0x41F1CA) run the same block, forwards / backwards:
  0x489480(320, y) sets the projection centre (0xA37B40/44 = x/640*2-1, 1-y/480*2), y = A*180 + B*240; then push matrix, identity, translate (0, ty, -11), scale (100,100,100), draw model 0x96F in view space
  (0x488410; 0x40B310 is a no-op), pop; ty = (B*-0.11 + A*-0.06)*100. Page 0: A = t/180, B = 1-A (ty -11 -> -6, y 240 -> 180: the full-screen hall shrinks into the top 240 px).
  Page n+3: A = 1 - t/180, B = 1-A (the reverse: ty -6 -> -11, y 180 -> 240). The centre is never set again, so it keeps the t = 179 value (page 0: 180.33, n+3: 239.67); the plane stands at ty = -6 for page 0 frame 180.. and pages 1..n+2, and is not drawn from the page n+3's frame 180 on.
  Verified on recordings of the original: the bottom edge of the hall is 238 px in the settled pages and the shrink of page 0 / the growth of page n+3 run at the same ~3.9 px per video frame (~1.95 px per game frame) in both.
* n+3 (0x41F3F7): camera preset 0x10A evaluated at frame 0xA12DB0 = 0x79 + t (stops at 0x217; the preset starts at the wide hall view and zooms in on the men, then runs along the line-up).
* n+4 (0x41F483): "END": model 0x17E4 (grey 123,125,123, at z -30, turned 0x8000, scale 2) and sprite 0x2B5 at (238,214) top-left, fade 30 in / 30 out (the stage lights are lowered 1/30 per frame in the fade-out).
* Test hooks (port): HOTD2_JUMP_CREDITS=N jumps into the ending after N (default 240) stage frames (sounds issued in a loading catch-up frame are lost, so not earlier); HOTD2_ROLL_PHASE=P starts the roll at page P with every line counted as typed; HOTD2_ROLL_CAMDBG=1 prints the pan camera.
