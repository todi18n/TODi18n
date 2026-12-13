# Original mode: the coin / achievement screen after a chapter (recorded 2026-11-22)

Recorded from the original (Original mode, warp 32, `~/warporig-work`, session recipe in memory `tod-fkey-bank-original-only`).
Not ported yet. Screenshots in this directory (640x480 game area).

## Flow (original, Original mode = menu entry 2, game type 1)
1. Chapter ends -> the normal "Chapter N RESULT" book page (points, ranking `18th`, 100 previous players), Return.
2. **Coin screen** (`coin-screen-*.png`): brick wall, `CHAPTER N` title, total coin counter top right, five achievement rows,
   instructor (3D agent, presenting arm, strapped, `1P` life marks in front), speech box "Congratulations! You have N coin(s)!".
3. One **unlock scroll** per newly reached coin threshold (`unlock-scroll-life5.png`: paper scroll, orange text, speech box
   "Congratulations! Here's a present for you!"), Return for each. First chapter shows "Life x5" (5 coins), later "Continue x 9",
   "Continue x 99?", "Hand of God", "Molotov Cocktail x 2", "Chapter 6 Original Sin" ... (see the p2 sprites).
4. Next chapter. After chapter 6 the credits and the rankings book follow.

## Sprites (all already in the prepared bank, ids = Todus sprite ids; `scr_tod_org`, `_org_p1`, `_org_p2`)
| id | what |
|---|---|
| 0xDF4 | gold coin 32x32 (the spinning coin: the earned ones turn on their axis, about 1 s period, phases staggered per row) |
| 0xDF5 | coin + "x" (total counter, drawn at 482,92; digits 0xDFE.. 16x32 white / 0xE08.. 16x16 big follow it, "x 10") |
| 0xDF6 | 8x8 dark green tile = the full-width band behind the five rows (screen y ~125..275) |
| 0xDF7 / 0xDF8 | circle "1" + long line (256x64) / circles 2..5 with their lines (256x128) |
| 0xDF9 | the "x" alone |
| 0xDFA | "Congratulations! Here's a present for you!" ; 0xDFD "Congratulations! You have _ coin(s)!" (digit slot filled with 0xDFE..0xE07) ; 0xDFB / 0xDFC tutorial lines |
| 0xE12..0xE16 | the five achievement texts; numbers are separate digits (0xE08..0xE11 16x16) at the blank in 0xE13 (pts), 0xE14 (%), 0xE15 (Rank A's) |
| 0xE17..0xE1C (p2) | unlock scroll texts: Chapter 6 Original Sin, Continue x 9, Continue x 99, Hand of God, Molotov Cocktail x 2, Life x 5 ; 0xE1D = the paper scroll |
| 0xE20..0xE25 | CHAPTER 1..6 title (512x64, centred at x 320) |

## Measured positions (template match on `coin-screen-ch2-5coins.png`, top-left of the sprite texture)
- achievement texts x = 287, y = 139 / 166 / 192 / 219 / 245 (the original's code passes 287.0 / 165.0 / 218.0 for rows 3 and 5 as floats, depth 10)
- title: texture x 63..64 (centred), y 48 ; total coin counter: 0xDF5 at (482, 92)
- thresholds per chapter (chapter 1 / 2 / 3): 3000 / 4000 / 3500 pts, 80 / 85 / 90 %, 20 / 30 / 30 Rank A's (= `TypingOriginalChapterCoins`)
- earned = the row's coin is drawn and turns; not earned = the empty circle only (chapter 3 above: row 3, accuracy 64 %, empty)

## Code (Todus.exe, English PC) - decoded 2026-11-22 from the disassembly (all addresses +0x1000 against my first list)
Task 0x4A0B20 (state at +0x1358, tick +0x1334, chapter +0x1354, coin total +0x135C); init 0x4A09C0 stores the new coins (0x4A0EF0 -> rows
0..4 of byte 0xA3CCCC[chapter]: points / accuracy / Rank A / no continue, 0x4A1010 sets the bit and the "new" mask 0x8366F0) and computes the
scroll tier = total/5 if it grew (0x8366F1). Sound 0x2000013C at start, 0x20000144 at the scroll. Per frame: 0x4A10A0 bricks (0xE83..0xE96, 5x4 tiles,
depth 200), 0x4A1190 instructor (camera 0xA37B40, pos -10/-22/-27, rot 0xFD80/0x8E88, motion 0x343 -> 0x345 = the select screens' agent),
0x4A1400 title (0xE20+chapter at 63,47 depth 10), then by state: 0 = 0x4A1430 (band 0xDF6 scaled 80 x 18.875 at y 124 depth 20; 0xDF7 at 64,103;
0xDF8 at 64,154; 0xDF5 at 482,91; texts 0xE12.. at x 287, y 138/165/191/218/244; digits 0xE08+d, 13 px apart: total (2) at 529,104, points (4) at
479,166, accuracy (2) at 534,192, Rank A (2) at 480,219; coins 0xDF4 at x 68+37i, y 132+26i; earned this time = centred, x scale sin(2 pi * (frame%90)/90),
earlier = static, none = empty circle) + bubble 0x4A1350 mode 3 (text 0xDFD at 210,359, box 0xEBE at 144,365, digit 0xDFE+n at 314,353) ; Enter -> state 1 when a
scroll is due, else 3; 1/2 = 0x4A1790 (scroll text id table 0x5E8CD4 = E1C E1B E18 E17 E19 E1A for tiers 1..6 at 64,151; paper 0xE1D at 64,119 depth 20) + bubble mode 0
(0xDFA); 3 = done: next game state = Chapter Select, or the credits after chapter 6.

## Port status
Ported 2026-11-22: `src/game/world_typing_coins.cpp` (`StartTypingCoinScreen` from `Mode6StageEnd`, `TypingCoinScreenFrame` from the stage frame),
Original entry only (`OriginalInventory()`); `--original [N]` starts the Original mode headless. Matches the original frame for frame in layout; the stage's closing
fog must be off for the instructor (`world_light.cpp`), the result-page guard in `World::Impl::Draw` is lifted around his draw, the Meat head effect is
suspended while he is drawn (the user's call: the original does not enlarge his head).
Checked 2026-11-22: chapter 6 (`--original 6`): the screen with its own thresholds (4000 pts / 95 % / 30 Rank A), the Continue/unlock scroll, then
the ending sequence and the result report, like the original's ch6 -> state 7. Player 2: the original keeps ONE coin table (0xA3CCCC) and judges the
achievements by player 1 (0x4A0EF0 uses 0xA37C40 & 1 = the player index; 2 = both players -> 0), and either player's Enter continues; the port now gives
player 2 player 1's unlock prefill and no coins of its own (`setOriginalMode(.., sharedUnlocks)`), the screen shows both players' life marks.
Open: a lone player 2 (original: 0xA37C40 == 1, judged by player 2's stats) is not modelled; no headless 2-player start exists to look at the
two-player screen; the two sounds (0x2000013C / 0x20000144) were not listened to.

**No new coins -> no screen (2026-12-07, Ghidra, Tod_e):** `0x0049F800` stores the count of newly earned coins (`0x0049FD40`) in `0x0083412C`, which is also the digit of the "You have _ coin(s)!" bubble (`0x004A01A0`, `% 10 + 0xDFE`). With 0 it never opens the screen (`0x0049FD10` sets the next state). The port used to show "You have 0 coin(s)!"; `StartTypingCoinScreen` now returns false when `gained == 0`. (Todus.exe addresses 0x4A1350 etc. = Tod_e 0x4A01A0: shift -0x11B0 here.)
