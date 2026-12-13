# Original ranking pages (Tod_e.exe, traced 2026-12-02 with Ghidra)

All addresses are Tod_e.exe VAs (same as the Todus addresses used elsewhere in docs/tod-parity).

## Flow
* Mode 0x11 (Rankings) state variable `DAT_00a37288`: 0/other = intro (`FUN_004a10e0`), **1 = list** (`FUN_004a11b0`), **2..7 = a ranking page**
  (`FUN_004a0f00` dispatches; `FUN_004a14c0(page)` is the page driver; leaving a page sets state 1 again).
* List screen (`FUN_004a11b0`): 5 x 4 wall tiles sprites 0x8A..0x9D (128 px grid, x 0..0x280, y 0..0x200), title sprite 0xB60 at (344,16),
  six rows + EXIT. Row labels via `FUN_004a2f10(x,y,label,0x191 selected / 0x81 not)`, positions from the byte pairs at 0x589058 (stride 8):
  (9,6) (9,9) (9,12) (9,15) (9,18) (9,21), EXIT (9,0x1c) with sprite 0xAB9 at x 320. Label pointers at 0x58905C (stride 8):
  0 "Arcade Mode Ranking", 1 "Original Mode Ranking", 2 "AC Players Result Ranking", 3 "AC Chapter Result Ranking", 4 "Boss Mode Ranking",
  5 "Drill Mode Ranking", 6 "Exit". Cursor `DAT_00834150` wraps 0..6 (up 0x100010, down 0x200020, sound 0xA9);
  confirm (0xC000C): row 6 = leave, else `DAT_00a37288 = row + 2`, sound 0x121A9; back (0x20002): sounds 0x100A0 + 0x500A9, leave.
* Page driver `FUN_004a14c0`: `DAT_0083414c` phase 0 = fade in (0x3c frames, sound 0x36A9), 1 = shown, 2 = fade out (sound 0x236A9), 3 = done
  (sound 0x336A9, `FUN_004a2e30(page)` frees the page sprite files 0xEF/0xF0/0xF1/0xF2+0xF3, returns 1). While shown:
  left (0x400040) = previous, right (0x880088) = next; each starts a 0x3c-frame slide (`DAT_00834154` +-1..), at frame 0x1e the
  table index `DAT_00834158` changes by +-2 (all pages show **two blocks at once**, y offsets 62 and 361 = 299 apart); sound 0x136A9 per slide.
  Back (0x20002) = phase 2. Alpha/scroll from `FUN_004978f0` (also draws the page's scr_ranking*.bin arrows: sprites 0xAC3/0xAC4/0xAC5
  at x 0x6A / 0x196, y 0x21 via flags 4/8, 0x10/0x20, 0x40/0x80 = left/right arrow availability).
* Block header `FUN_004a25e0(sprite, blockIndex, alpha, mirrored)`: sprite ids 2 or 3 = wide banner (0xE2A at x blockIndex*300+0x10c-..), else
  sprite at x = blockIndex*300 + 0xd4. Text drawn in font 0xE29 through the string-sprite helpers 0x4951A0/0x4952C0/0x495270/0x4951F0.
  Characters via `FUN_004a23a0(buf, pos, str, n)`: clears n cells then maps each character (`FUN_004a2450`) into table 0x5D0178, '\n' wraps at 15.

## Pages (state, function, table, header sprite tables)
| state | list row | function | data | blocks (mod) | entries per block |
|---|---|---|---|---|---|
| 2 | Arcade | `4A1720(...,0)` | 0xA380A8: 8 records x 0xA0 bytes | 8 | 1 (two blocks show 2 consecutive records) |
| 3 | Original | `4A1720(...,1)` | 0xA385A8: same layout | 8 | 1 |
| 4 | AC Players Result | `4A19A0` -> `4A19F0` | 0xA38AA8: 0x12 x 4-byte? (8 slots, index/2 x 0x12 dwords) | 16 | 1 |
| 5 | AC Chapter Result | `4A1D30` | 0xA38CEC, stride 0x28, entries stride 0x10, 5 tables | 5 | 10 (score 4 digits @5e0ba8 + 5-char name) |
| 6 | Boss | `4A1EB0` | 0xA3900C, stride 0x28, entries stride 0x10, 10 tables | 10 | 10 |
| 7 | Drill | `4A2050` | 0xA3978C, stride 0x1C... entries stride 0x10, 13 tables; grade byte at 0xA397F6 (+0x70 per table) | 13 (0xD) | 5 |
Header sprite per table: pages 5/6/7 use `short` id tables at 0x58909C (page 5), 0x5890C0 (page 6, signed = mirrored), 0x589104 (page 7),
second banner ids at 0x589090 / 0x5890A8 / 0x5890E8; page 7 per-table kind byte at 0x5890D8 (5 = time board with 8-wide cells, 6 = points with
`FUN_004a2570`, else numbered cells). Block title sprites 0xAB3.. / 0xAC6.. / 0xA9C.. (see dumps in this file's source session).
Rows of text are positioned from the byte tables at 0x5E48C4/C6 (page 5), 0x5E48D4/D6 (page 6), 0x5E48E4..EE (page 7), 0x5E4898 (page 2/3).

## Record layout seen on pages 2/3 (Arcade / Original, `FUN_004a1720`)
ushort[0] = score (clamped 9999, drawn 4 digits), [1] low byte = banner id (+2), [2] = 4-digit field, [3].lo/.hi = 2-digit fields,
name strings at +8 (12 chars), +0x26 (12), +0x3F (0x2D chars), rank-style digits at +0x51.. (2), `*(int*)(rec+0x9c) == 0` = empty slot (draws only the rank frame).
The rank digit sprite uses table 0x5D5F70 index rank+1; ranks 1-3 use special glyphs (index +10), others 0xD.

## What the port currently does instead
`world_tod_menu.cpp` (`Rankings`, `TodMenuFrame` page 3) draws ONE flat table (name / score / stage, 10 rows) in panel style; the list screen itself
(wall + six rows) is original-style already. The six original pages above are NOT ported. Open: confirm exact record layouts for pages 2/3/4
(dump 0xA380A8.. at runtime), the helper semantics of 0x4951A0/0x4952C0/0x495270/0x4951F0/0x495010 (string-sprite buffers), and which port table
feeds which page (port: modes->tables[...]; original: the in-memory tables above, saved in the profile).

## Port status (2026-12-02)

All six Rankings pages are the original's book spreads (`front.rankPage` 2..7, `TodScreenFrame2` in `world_tod_menu.cpp`):

| page | original | port |
|---|---|---|
| 2/3 Arcade / Original | `4A1720` | `TypingScoreUiFrame` (`world_typing_score_ui.cpp`) |
| 4 AC Players Result | `4A19A0` → `4A19F0` (+ `4A2700`, `4A2920`, `4A2A00`) | `TypingRankingBookFrame(page 4)` → `TypingRankingPlayersPage` (`world_typing_report.cpp`, same page as the end-of-run report; header = entries 1..7 of 0x5E37AC, banner moved to the right page x 406) |
| 5 AC Chapter Result | `4A1D30` | `RankChapterVisuals` (`world_typing_drill_result_visuals.cpp`, layout `typing_ranking_layout.inc`) |
| 6 Boss | `4A1EB0` | `RankBossVisuals` (same file) |
| 7 Drill | `4A2050` | `TypingDrillRecordsFrame` |

Page turn: `4A14C0` phases, table index ±2 at tick 30 (mod 16 pages / 5 chapters / 10 bosses / 13 drills). Page 4 shows one record per spread (`4A19A0`: index & 0xF, record = index / 2); an empty record (`skillPoints == 0`) draws only the mode caption and the rank header.

Data: page 5 uses the new `TypingProfile::chapterRanks()` (5 tables x 10 {score, name}, `TOTD_PROFILE_5`; rank query = strictly greater, like `4A0F80`). Insert (traced): the chapter result driver (0x492860, phase 4) jumps to 0x491A30: unless a network session (0x9E1B80) or 0xA39F40 is set, it asks `4A0F80(5, chapter 0xA0C3E8, &score)` with the player's chapter points (0x87714C[player]); rank != -1 opens the name popup (0x497EE0, 5 characters) and 0x491B70 then calls `4A0FF0(5, chapter, rank, &{score, name[12]})`. Only chapters 1-5 (index < 5). Port: `TaskTypingFlow` phase 4/5 (`world_typing.cpp`) -> `BeginTypingChapterName` / `TypingChapterNameFrame` (`world_typing_report.cpp`, same popup as the report), Arcade (gameType 0) player 1 only, `TypingModeController::storeChapterRank`. 0xA39F40 is only ever written 0 in the code I saw, so it is treated as clear. Page 6 reads `modes->tables[2+boss]`.
Radar colour (owner, 2026-12-02): the polygon's colour shows which area the player is strongest in (reflexes, speed, ...), so it varies with the record; the pale pink original screenshot and the saturated red port frame come from different data and are not a defect. Not otherwise verified against the original's colour mapping.
