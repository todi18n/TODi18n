# VS CPU opponent-select screen (original) - drawing and input, port-ready

Session s94, static disassembly of `~/s90-work/refbox-exe/Todus.exe` (refbox's build, file offset = VA - 0x400000). `[read]` = read from the disassembly, `[inferred]` = deduced, `[open]` = not decoded.
Sprite pictures were identified from the already dumped sprite sheets (`/tmp/dt2/s0fNN_typing_scr_tod_vscpu*.ppm`, upside down; sprite id = hex NN). Nothing here was run live.
Screens in this directory: `original-opponent-card.png`, `original-opponent-card-after-win.png`, `original-attention-paper.png`.

## 0. Conventions (how to read the call sites)

- Sprite call `0x493F10(id, x, y, depth, sx, sy, rot, flags)` and `0x493FA0(id, x, y, depth, sx, sy, alpha, flags)` [read 0x493F10 / 0x493FA0 / 0x493E60]: same thing, the first has a rotation argument and alpha 1, the second has an alpha argument and rotation 0.
  `sx/sy` = scale (1.0 everywhere except the pulsing frame). `id` is the raw sprite id = the port's `TodSprite(raw, x, y, depth, flags, alpha)`. Smaller depth = nearer.
- `flags` low nibble = anchor (port `SpriteQuad`): `& 3` horizontal (1 left, 2 centre, 3 right), `>>2 & 3` vertical (1 top, 2 centre); 0 = top-left. `0x10` = mirror U, `0x2000` = tinted with the current light colour. Used here: 0 top-left, 5 left/top, 9 left/vertical-centre, 0xA centre/centre, 0x17 = right/top mirrored, 0x200A = centre + light colour.
- Sprite -> screen file (table 0x5C0060, [read]): 0xE83-0xE96 = screen 430 (0x1AE, the Drill/config brick background), 0xEA8/0xEA9/0xEBA/0xEBE/0xEBF = screen 434 (0x1B2, shared selector/film cell/arrows/hint bars), 0xEFD-0xF01 = screen 483 (0x1E3, ATTENTION paper), 0xF02-0xF29 = screen 482 (0x1E2, `scr_tod_vscpu`). Screens are requested with `0x496580(id)` (queue type 6), released with `0x4965C0(id)` (type 7) [read 0x496580, 0x4965C0, 0x49 6200 queue].
- Sound ids go to `0x495810(id)` [read]: type = id >> 28: 0 = effect, 1 = music track (low 12 bits index the music table 0x5C7CCC), 8 = stop music (0x495B54); `0x100A0` is a special value that stops all effects (0x495977).
- Input: the per-frame mask `[0xA39DA8]` is rebuilt by `0x47F960`, called at the end of every select frame (0x4A5D57) [read]; `[0xA378C0]` = playersInGame. A test is written as "mode 0 or 2: low bit, mode 1 or 2: high bit". The port merges both: `buttons = (pressed & 0xFFF) | ((pressed >> 16) & 0xFFF)` (world_nightshift.cpp:833), so low bit = high bit >> 16.
  Bits: 0x40 / 0x400000 Left, 0x80 / 0x800000 Right, 0x8 / 0x80000 Enter, 0x2 / 0x20000 Esc (cancel). (0x10 up, 0x20 down are not used here.)

## 1. State machine of the select object (task id 0x6f, entry fn 0x4A5710 in the task table at 0x5A6258) [read]

The object `obj` is one allocation; the state is the function pointer in `obj[0]`; fields used: `+0x1324` frame counter (brain), `+0x132C` brain wait counter, `+0x1330` **screen counter**, `+0x1354` **cursor** (opponent 0..4), `+0x1358` previous cursor, `+0x135C` CPU slot, `+0x1370` **unlocked count** (1..5), `+0x1374` **scroll offset** (float), `+0x1378` **cross-fade phase** (float), `+0x198` an actor/anim block (section 6). Globals: `[0x8363A0]` last chosen opponent (survives the stage), `[0x83639C]` CPU slot, `[0xA3CB4C]` chapter just played (1-based).

| # | State fn | Runs | What it does | Next |
|---|---|---|---|---|
| S0 | 0x4A5710 | once (creation frame) | inits the actor block (anim 0x343, type 0x39, `0x4742D0`), `[0xA123C8] \|= 0x10`, `++[0xA378C6]` (the "pre-game task active" counter the main flow waits on, see 3), scans the 5 dwords `0xA0FDA0..0xA0FDB4` (chapter states; default `{0,0,0,0,0,2}`, set to 1 for the chapter just finished by 0x451AA9) for a value 1, then resets them with 0x495760. **No 1 found (first visit)**: `0x496580(0x1E3)` (load paper), draws one paper frame by calling S1 directly | S1 |
| | | | **A 1 found (back from a chapter)**: bookkeeping 0x4A57C5 (spec 8: `slot=[0x83639C]`; if `lives[cpu] < lives[other]` set bit `chapter-1` in `byte[0xA3C95F+opp]`, save via 0x403140 if the bit is new), `obj[0x135C]=slot`, `obj[0x1330]=0x258` (paper skipped) | S2 |
| S1 | 0x4A5920 | per frame, 601 frames | ATTENTION paper (section 5) | S2 when the counter passes 0x258 |
| S2 | 0x4A5840 | once | `[0xA0FBE0/E4/E8/EC] = 0x39, 0xC4, 0x39, 0xC4` (defaults); loads screens 0x1E2, 0x1AD, 0x1AE, 0x1B2 (`0x496580`), char request `0x496300(0xC4)` (queue type 3), `0x496600(0x30)` (type 8), `0x496820` (load wait); `obj[0x1378]=1.0`; `obj[0x1370]` = `1 + #{i in 0..3 : popcount(byte[0xA3C95F+i] & 0x3F) >= 3}` (0x4A58BA); `obj[0x1354]=obj[0x1358]=[0x8363A0]` (cursor starts on the last chosen opponent); **music `0x10000012`** (0x4A58ED) | S3 |
| S3 | 0x4A5A50 | per frame | the select screen: draw (section 2) + input (section 3) | S4 on confirm; leaves the task chain on cancel |
| S4 | 0x4A5D70 | once, the frame after confirm | for slot 0,1: if player state word `[0xA12742+0x208*i] != 5` then `obj[0x135C]=i`, `[0x83639C]=i`, `0x484540(10,1,task)` (**CPU slot gets state 10**), `0x4B01D0(i)`; then `0x4A5EE0` (spec 2: `[0xA0FBF0]=cpuSlot`, `[0xA0FBE0]=cpu+0x39`, `[0xA0FBE4]=cpu+0xC4`, model/texture from 0x58CED0 + 8*opp); frees both slots' prompt objects (0x4C1200 / 0x420A60), `0x4873C0`, `word[0xA39D50+0x28*cpuSlot]=1`, zeroes `obj[0x1324]`, `obj[0x132C]`, `[0x879C08]`, `0x4B2BE0(0)`, `0x4B2BE0(1)` (reset both typing slots) | S5 |
| S5 | 0x4A5E40 | per frame, for the whole chapter | the CPU brain (spec 4) | - |

No state has a timer other than S1 (601 frames) and the S3 counter.

## 2. S3 drawing, per frame [read 0x4A5A50, 0x4A60D0, 0x4A64A0, 0x4A5F40]

Order inside S3: `++obj[0x1330]`; background tiles; `0x4C2280(8)`; title; `if counter < 0x384: 0x4A5F40` (3D actor, section 6); `0x4A60D0` (frame, arrows, stars, hint **or** card); `0x4A64A0` (film strip, name label, scroll update, returns "idle"); input if idle; `[0x8363A0] = cursor`; `0x47F960`; `0x4C2280(0)`.

`cursor` = `obj[0x1354]`, `unl` = `obj[0x1370]` (a cell/opponent `k` is **unlocked** if `k < unl`, otherwise locked), `off` = `obj[0x1374]`, `A` = `obj[0x1378]`, `t` = `[0xA0FDC8] % 60` (global frame counter), `n` = `obj[0x1330]`.

| What | Sprite id | x | y | depth | flags | alpha / scale | Condition | VA |
|---|---|---|---|---|---|---|---|---|
| brick background, 20 tiles | 0xE83 + r*5 + c (r 0..3, c 0..4) | 128*c | 128*r | 200 | 0 | 1 | always | 0x4A5A63-0x4A5AD3 |
| title "VS CPU MODE" (512x64) | 0xF29 | 320 | 54 | 1.0 | 0xA | 1 | always | 0x4A5AFA |
| pulsing yellow selector frame | 0xEA8 | 322 | 194 | 32.1 | 0x200A | **sx = sy = 1 + 0.05*sin(t*1092 * 2pi/65536)** (period 60 frames, 0.95..1.05); light colour set to (1.0, 1.0, 0.2) for this sprite only (0x4C4B80), restored after | always | 0x4A60D0-0x4A6145 |
| left arrow | 0xEBA | 100 | 136 | 2.0 | 0 | t<8: 1.0; 8<=t<45: (45-t)/45 (0.82 -> 0.02); t>=45: not drawn | always (blink, period 60) | 0x4A6174-0x4A627A |
| right arrow (same sprite mirrored) | 0xEBA | 542 | 136 | 2.0 | 0x17 | same | same | same |
| star k (k = 0..4), 32x32 | 0xF24 + k | **236** | **146 + 25*k** | 0.98 | 0xA | 1 | only when `off == 0`; draw star k if `byte[0xA3C95F + cursor] >> k & 1` (also for a locked cursor, its byte is 0) | 0x4A6280-0x4A62F8 |
| hint, `unl <= 4` and `n < 0x348` | 0xF09 ("Select a character to compete against in this mode!", 2 lines) | 206 | 404 | 0.98 | 9 | 1 | counter < 0x348 | 0x4A6322 |
| hint bar for it | 0xEBF | 144 | 432 | 1.0 | 9 | 1 | same | 0x4A6358 |
| hint, `unl >= 5` and `n < 0x348` | 0xF0A (same text + "More characters will appear as you improve!", 3 lines) | 220 | 381 | 30.98 | 9 | 1 | `[0x1370] > 4` (**jg**, byte 7F at 0x4A6320; the text reads inverted - as is) | 0x4A636B |
| hint bar for it | 0xEBE | 144 | 365 | 31.0 | 9 | 1 | same | 0x4A639C |
| paper card (512x128) | 0xF10 | 66 | 308 | 31.0 | 5 | 1 | counter >= 0x348 | 0x4A63E4 |
| card: name + level (256x64) | 0xF19 + k if `cursor < unl` else 0xF18 (`???`) | 109 | 320 | 30.0 | 5 | 1 | same | 0x4A640C |
| card: blurb (256x64) | 0xF04 + k if unlocked else 0xF03 (`???`) | 113 | 363 | 30.0 | 5 | 1 | same | 0x4A641A-0x4A643D |
| card: labels "Typing speed ... Accuracy" (128x128) | 0xF23 | 389 | 307 | 30.0 | 5 | 1 | same | 0x4A6460 |
| card: grade letters (16x128 column) | 0xF12 + k if unlocked else 0xF11 (`?????`) | 522 | 307 | 30.0 | 5 | 1 | same | 0x4A646D-0x4A6490 |
| film cell (210 wide) for edi = -1..3 | 0xEA9 | `X0 + off + 216`, `X0 = 210*(edi-1)` -> -204, 6, 216, 426, 636 at rest | 90 | 150 | 0 | 1 | always, 5 cells | 0x4A65D9 |
| portrait of the cell's opponent `o` (256x256, top half used) | `o` unlocked: 0xF0E, 0xF0B, 0xF0C, 0xF0D, 0xF0F for o = 0..4 (table 0x58CF00); locked: 0xF02 "CAN'T PLAY" stamp (256x128) | `X0 + off + 216 - 24 (+3 for the stamp)` | 131 | 100 | 0 | see below | always, 5 cells | 0x4A65F1-0x4A66ED |
| name label above the frame (128x32, yellow) | 0xF1F, 0xF1E, 0xF20, 0xF21, 0xF22 for o = 0..4 (table 0x58CF14) | 260 | 84 | 65.0 | 0 | 1 | only if `cursor < unl` | 0x4A6704-0x4A673C |

Here `k` = `cursor` (card/grades/blurb/label always follow the **cursor**, not the scroll). The five cells show opponents `(cursor-2 .. cursor+2) mod 5` for edi = -1..3 (start `cursor<=1 ? cursor+3 : cursor-2`, +1 mod 5 per cell, 0x4A657C-0x4A6588, 0x4A66F0-0x4A66FB). Locked cells in the ring are still visited by the cursor.

Portrait/stamp alpha (0x4A660F-0x4A66B5):
- at rest (`off == 0`): centre cell (edi 1) 1.0, all other cells 0.2 (so the neighbours show dark, the stamp of a locked neighbour is faint red);
- scrolling (`off != 0`): centre cell (the new cursor opponent) `A`, the cell of the previous cursor (edi 0 if `off > 0`, edi 2 if `off < 0`) `1.2 - A`, the other three 0.2.

Card text/grade sprites are fixed art in the dump:

| opp | name sprite | level line (0xF19+) | blurb (0xF04+) | grades speed / special key / decision / reflexes / accuracy (0xF12+) |
|---|---|---|---|---|
| 0 | A CITIZEN (0xF1F) | Beginner | "61 years old. Can't touch-type, but tries as hard as he can." | D D D E E |
| 1 | AMY CRYSTAL (0xF1E) | Intermediate | "Believes in 'beautiful typing'. Speed and accuracy are OK, but she easily panics." | D C C D B |
| 2 | DAVID (0xF20) | Typing Master | "Types fast with a trembling finger. If only special keys didn't crop up..." | A D C B D |
| 3 | HARRY HARRIS (0xF21) | Typing Prodigy | "Always cool and competent. Short words are his speciality." | B B A A B |
| 4 | THOMAS ROGAN (0xF22) | Typing Prodigy | "A genius and the preeminent AMS agent. Fanatical about long words." | A A A B A |

(grades read off the sprites 0xF12..0xF16 by eye; the order of columns within a sprite is top to bottom = speed ... accuracy; opp 0 matches the screenshot.) Stars 0xF24..0xF28 carry the digits 1..5 inside the star (chapter number).

### 2.1 Film strip scroll (0x4A64A0) [read]
- Trigger: `prev (+0x1358) != cursor`. Then `off = ±210.0` and `A = 0.2`, `prev = cursor`. Sign: if `|cursor-prev| == 1`: `+210` when `prev <= cursor` (moved right), `-210` when moved left. Wrap moves (0 <-> 4): the sign is the opposite (0->4 gives -210, 4->0 gives +210), so the strip always runs the short way round the 5-ring.
- Each call (including the one that started it): if `off != 0`: `off += 21` if `off < 0` else `off -= 21`; `A += 0.08`. Linear, no easing. **10 steps** (189, 168, ..., 21, 0), so the strip is at rest on the 10th frame after the trigger; `A` ends at 1.0. The cells travel `off` pixels from their rest positions (positive `off` = displaced to the right).
- The function returns 1 ("idle", input allowed) when `off == 0` after the step, else 0 (0x4A6744-0x4A6761). Key presses that arrive while scrolling are simply not read (the select code is skipped; the mask is rebuilt at the end of the frame).
- Stars are hidden while `off != 0`; card/name label are not.

## 3. Input and what happens on each key [read 0x4A5B2C-0x4A5D6C]

Handled only when 0x4A64A0 returned 1. Priority (first match wins): Left, Right, Confirm, Cancel.

| Key | Condition | Effect |
|---|---|---|
| Left (0x40 / 0x400000) | - | sound `0xA9` (0x4A5D00); `cursor--`, wraps to 4; the actor block's anim is set with `0x4758C0(obj+0x198, id)` where `id = cursor >= unl ? 0x349 : 0x343` (0x4A5D26-0x4A5D43) |
| Right (0x80 / 0x800000) | - | sound `0xA9`; `cursor++`, wraps to 0; same anim rule (0x4A5CB9) |
| Confirm (0x8 / 0x80000) | `cursor < unl` (else the key is ignored and Cancel is tested) | 0x4A5BBD: sounds `0x80000000` (stop music), `0x121A9` (confirm); releases screens 0x1E2, 0x1AD, 0x1AE, 0x1B2 (`0x4965C0`), char `0x496430(0xC4)`, `0x496640(0x30)`; `[0xA12E24]=1`, `[0xA39BE0]=0`, word `[0xA0EF88]=0`, word `[0xA0FBF4]=0`, word `[0xA0FBD0]=0`; `--[0xA378C6]`; `[0xA379E8]=[[0x9E4780]]`; `0x47F8F0`; state := S4. No animation, the opponent is `[0x8363A0]=cursor` (stored every frame at 0x4A5D51) |
| Cancel (0x2 / 0x20000) | - | sounds `0x100A0` (stop effects), `0x500A9`; `0x49E950` = `0x4116E0`, `0x47F8F0`, `0x44E6E0`, `0x472270(4)` (request mode 4 = back to the title menu), `0x4C0D20` |

**Confirm -> Chapter Select [inferred]**: the object never calls the chapter-select code. The main-flow helper at 0x40CDB0 sets `[0xA377E0]` to 2 only while `[0xA378C6] == 0` (read at 0x40CDDF; mode 2 is the "play" mode used when no pre-game task is active), and the select object incremented `[0xA378C6]` in S0 and decrements it on Confirm - so the main flow resumes by itself, loads the Chapter Select (type 5 loads screen 0x1E7 at 0x451824, countdown etc. in `../menu/SELECT-SCREENS.md`) and the object lives on as the CPU brain (S4 -> S5). `[0xA0EF88]` (chapter index) is reset to 0 here and set by the Chapter Select.
**After the chapter**: 0x451A60-0x451B3C sets `[0xA0FDA0 + 4*chapterIndex] = 1` and earlier zero entries to 2, `[0xA3CB4C] = chapterIndex + 1`, zeroes `[0xA0EF88]`/`[0xA0FBF4]` and re-enters S0 (second visit: no paper, bookkeeping, counter = 0x258).

## 4. Stars, unlock, "all open" (corrections to spec section 8)

- **Star position correction:** `0x4A6290` pushes the constants as `x = 236.0` (0x436C0000) and `y = float(edi)` with `edi = 0x92 + 0x19*k`. The stars are a **vertical column** at x = 236, y = 146, 171, 196, 221, 246 (confirmed by the screenshot: chapter-1 star with "1" at the top left of the frame), not a row. Spec 8's "x = 0x92 + 0x19*bit" should read y.
- Star k exists when bit k (chapter k+1) of `byte[0xA3C95F + cursor]` is set; bit 5 (chapter 6) is never drawn. Sprite 0xF24+k, depth 0.98, flags 0xA, hidden while the strip scrolls (0x4A6280).
- Unlock (0x4A58BA) as spec 8. "All open" = `unl == 5` (`> 4`): the hint switches to 0xF0A + bar 0xEBE (table in 2). The arrow sprites do not change.
- A locked cursor cell shows: stamp 0xF02 (alpha 1.0 centre), `???` card (0xF18, 0xF03, 0xF11 column), no name label, no stars. Locked neighbours show the stamp at alpha 0.2.

## 5. ATTENTION paper (S1, 0x4A5920) [read]

- Loaded with `0x496580(0x1E3)` in S0; unloaded (`0x4965C0(0x1E3)` + `0x47F8F0`) when the counter passes 0x258 (0x4A5A2B), then S2 loads the select screens and starts the music `0x10000012`. No sound while the paper is up.
- Sprites: 5 tiles `0xEFD + i` (i = 0..4, each 128x512; the whole text is baked in) at `x = 128*i`, `y = 240`, depth 200, flags 9, alpha = fade (0x493FA0). Nothing else is drawn.
- Counter `n` = `obj[0x1330]`, 0 at creation (S0 draws frame n=0 itself and increments, S1 then continues with n = 1; 601 drawn frames, 10 s at 60 fps):
  - `n < 15`: alpha = n/15 (0x4DC6DC = 1/15);
  - `15 <= n <= 585` (0x249): alpha 1;
  - `n > 585`: alpha = max(0, (597 - n)/15) (0x255 = 597);
  - after drawing, `n++`; if `n > 0x258` the paper ends.
- Skip: Enter (`[0xA39DA8] & 8` for playersInGame 0/2, `& 0x80000` for 1/2; 0x4A59E4-0x4A59FE) while `n < 0x249` sets `n = 0x249`, so the paper fades out over ~15 frames and ends (any Enter after 585 does nothing). Esc does not skip.
- Shown only on the first visit of a VS CPU session (no chapter-state 1 in 0xA0FDA0..B4); after a chapter it is skipped (S0).

## 6. Not decoded / cautions

- **3D actor block = the instructor (decoded + ported 2026-11-25):** `obj+0x198`, drawn by 0x4A5F40, whose ONLY caller is S3 (0x4A5B15) and only while `n < 0x384`; the paper's tiles hide nothing because he is not drawn then, so his frame counter starts when the select appears and a cursor move restarts it (0x4758C0: `cursor >= unl ? 0x349 : 0x343`, chains 0x343->0x345 / 0x349->0x34A at the last frame). Position in view space (-10, y, -27), y = -22 until `n = 0x348`, then `-22 - (n - 0x348) / 2` (signed halving, [0x58CF20] = -22.0): he sinks out of the view by 0x384 while the card replaces the hint. Rotations 0xFD80 / 0x8E88 as the other select screens' agent. Port: `TodSelectAgent(w, age, 0x31A/0x31C or 0x320/0x321, yOffset)` in `world_tod_vscpu_select.cpp` (checked against the original by the user).
- **[open]** `0x4C2280(8)` / `(0)` around the draw (render pass mode), the creation site of task 0x6f (registered in the table at 0x5A6258; no direct caller found), what `[0xA379E8]=[[0x9E4780]]` and `0x47F8F0` (-> 0x4B9410: two render calls + `[0x878A70]=1`) do for the main flow.
- **[open]** the exact value of the Confirm-time `[0xA378C6]` handshake (inferred, section 3); it is not needed to port: in the port Confirm can directly go to Chapter Select.
- Counter semantics: the card appears 0x348 = 840 frames after the counter's origin; after a chapter the counter starts at 0x258, so the **hint is shown for 240 frames (4 s)**, after the first paper for 240 frames as well (counter keeps running from 601), then the card replaces it (no fade). The 0x384 limit for the 3D block is 300 frames after 600.
- Grades of opps 1-4 were read from art by eye, not from code; the numbers that drive the brain are the skill table (spec 4.1), separate data.
- **Finding for the brain (spec 4 / 11):** `mode = [0xA0EF88]` is the **0-based chapter index** of the chapter being played (0x451A74-0x451AA9 uses it as `si` to index the 6 chapter states, 0x451B1E-0x451B3C turns it into `[0xA3CB4C] = mode + 1` and zeroes it afterwards). The "live check: mode = 0 the whole chapter" in spec 4 was therefore only chapter 1. The handler branches `mode == 2` (chapter 3) and `mode == 4` (chapter 5) (and `mode == 5`, chapter 6, unplayable) are **live in chapters 3 and 5** - they must not be dropped from the port's brain. `kind = [0xA0FBF4]` is zeroed at the same place (0x451B4F), meaning still unknown.

## 7. Port checklist (what to add to `world_tod_password.cpp`-style code)

1. `TodSprite` has no scale; for 0xEA8 set `hudSprites.back().sx = sy = 1 + 0.05*sin(2*pi*(t*1092)/65536)` after the call, and the light colour (1, 1, 0.2) (the Drill's 0xEA8 uses the same call, `world_typing_drill_visuals.cpp:304`).
2. Cell positions `216 + 210*(edi-1) + off`, `off` from +-210 in steps of 21 per frame (10 frames), portrait alpha rule from section 2, input gated on `off == 0`.
3. Counter: hint for the first 0x348 counts (starting at 0x258 after a chapter or at 601 after the paper), then the card.
4. Sounds: Left/Right 0x000000A9, Confirm 0x80000000 then 0x121A9, Cancel 0x100A0 then 0x500A9, select music 0x10000012 (start after the paper).
5. Persist `[0x8363A0]` (last chosen opponent) = the cursor start on the next visit.
