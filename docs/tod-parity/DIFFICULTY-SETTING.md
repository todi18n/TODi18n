# The Difficulty setting in the original (Tod_e.exe)

Static analysis with Ghidra (`ghidra-tode`, pristine `Tod_e.exe`, md5 66f4dcd3dba03b0d779084c91f74fe9d) and `objdump -d -M intel`.
The original was started with the `todus` alias (patched `Todus.exe`); it was **not** played at different difficulties, so
everything below is read from the code. Addresses are `Tod_e.exe` addresses.

Note: addresses cited in older port comments (0x009C8E94, 0x009C9F20, 0x005679F4, 0x00460770) do not exist in this binary
(no instruction references them); they come from other builds (Todus / Hod2). Use the addresses here for `Tod_e.exe`.

## Where the setting lives

- Options row "Difficulty": table at 0x005012F8 (8-byte entries: item pointer, handler); row 0 is Difficulty, handler
  `0x0047B3D0`. Left/right (sound 0xA9) steps 0..4 with wrap (Very Easy .. Very Hard, names at 0x00501364, stride 10).
- The options screen edits a scratch copy of the settings block: `0x0047AFEC..` copies 0x2C00 bytes from 0x00A37340 into a
  malloc'd buffer (pointer 0x00813884). The row writes `[buffer + 0x680]`; the real byte is 0x00A37340 + 0x680 =
  **0x00A379C0**. Life is the next byte (0x00A379C1). Defaults (`0x00403010`): difficulty 2, life 2.

## Readers of 0x00A379C0

| Reader | What it does | Port |
|---|---|---|
| `0x004B0025` (attack timer) | Attack delay from `PTR_DAT_005E5320[difficulty]`, five 16-entry tables (0x589D70, 0x589DB0, 0x589DF0, 0x589E30, 0x589E70) indexed by rank (`0x004376D0`). If `[0xA37038] == 6` and game type is 3 or 4 the Normal table (index 2) is used. | Matches: `delays[5][16]` in `world_typing.cpp` is byte-identical |
| `0x00484350`, called by `0x004843B0` and the result screens `0x004901B3`, `0x00491DF2` | Base points of a chapter x `"<Pdnx"` = 60, 80, 100, 110, 120 % | Matches `TypingDifficultyPercent` |
| `0x0044DD40` (start of play) | Copies the value into a short at 0x00A37034; also life -> 0x00A0D23C via table 0x004EFB48 {1,2,3,4,5} | The short has no reader (one write, no reads) |
| `0x004AD5E0` (stage start) | `[0x005E569C] = float table 0x005895F8[difficulty] * 0.1` for game types 0 and 1, else 0.1; 0.2 if `[0x00834148] == 1`. Table: 0.6, 0.8, 1.0, 1.0, 1.0 | Ported: `World::Impl::TypingPlayerStep` -> `TypingModeController::setWordScale` -> `TypingWordBankLevel(..., scale)`; the `[0x00834148] == 1` case (0.2) is not ported |
| `0x00476515/25`, `0x00476CDA..`, `0x0047B00E` | Save / load / options plumbing | n/a |

## The unported effect

`[0x005E569C]` is read once, in `FUN_004B0280(int amount, int mode)` (0x004B0280). Its only caller is `FUN_004B00F0`
(0x004B00F0), which has 31 callers. Effect of the difficulty: Very Easy scales the input by 0.6 and Easy by 0.8; Normal, Hard
and Very Hard are identical here (the 0x004DB158 factor that is multiplied in was not read).

### What FUN_004B00F0 / FUN_004B0280 do (analysed, static)

It is **not** an item or bonus roll. It selects a **word list file** (typing text) from the `word\` folder.

- `FUN_004B00F0(category, amount)`: records the request in 0x008349A4/A8, clears active slots (`FUN_004B27E0`), then
  - `amount == -2` is a forced pick. Category 7 picks from fixed tables (0x589F18, 35 entries when `g_stageIndex < 3`;
    0x589FA8, 41 entries otherwise). Other categories pick a random variant via `FUN_004B05B0`, which rejects the last
    16 picks (ring buffer at 0x008349B0, index 0x008349F0) so lists do not repeat. Categories 9 and 10 use 0 or 1
    depending on `[0x5E53E0] != 'A'`.
  - otherwise `amount` (-1 becomes 100) goes to `FUN_004B0280`. The category -1 case passes mode 1 and category 0.
  - flags in 0xA372A0: bit 8 with category 0 forces category 5; bit 4 with category 0 forces category 7 once (bit 0x100).
  - the result (0 = none, 1..19) is passed to `FUN_004B2B30(category, variant)`.
- `FUN_004B2B30` looks up the category's file range in the `ushort` table at `*0x005E5764` (cumulative offsets, e.g. 0x58AAB8:
  0, 0x14, 0x18, 0x22, 0x84, ...) and `FUN_004B2B80` loads file `variant` of that range from the name list at 0x004F0B78
  (`word\%s`, names `Z000L010.bin` ...), XOR 0x41, 0xD000 byte buffer at 0x00834A18.
- `FUN_004B0280(amount, mode)`: `v = amount * [0x5E569C]`; if `[0x5E53E0] != 'A'` also `* [0x4E21BC]`. With mode 0 a chain of
  about ten threshold compares (constants 0x4DA558, 0x4DB310, 0x4DA67C, 0x4F4578, 0x58A248, 0x5143B8, 0x51439C, 0x4DBC68,
  0x4F458C, 0x4DAF3C, values not read) either adds a per-rank signed byte (0x5E5378 / 0x5E5388) or multiplies by
  `(rankfloat[rank] * const + [0x4DA4F0])` with rankfloat = 0x5E5338 (16 floats from -0.4 to +0.3). Then clamp to
  `[0x834994 .. 0x5E53E4]`. Below `[0x4DA4C4]` it returns 0, else `ftol(v)` capped at 19 (`FUN_004C41B4` is the compiler's `__ftol`).
  It never returns negative, so the `< 0` branch in the caller is dead. (Mode 1 skips the chain.)
- So the 0.6 / 0.8 scale lowers the variant index (an easier or shorter list) at Very Easy / Easy. The exact meaning of the
  variant order is **not confirmed** (inferred from the file layout below, no run on the original).

### The word files (`word\*.bin`, opened and decoded)

XOR 0x41 over the whole file. Array of 12-byte records `{int score, ptr text, ptr alt}`; pointers are file offsets to NUL
strings; record count is `first_text_offset / 12`; a record with score -1 ends it. `alt` is a differently encoded copy of the
text (not needed for the parity question).

| Files | Content |
|---|---|
| `Z000L010..L200` (20) | typing lists: L010 words / letter pairs (`I`, `Ay`, `DH`, `Ash`), L100 phrases ("Born in the backseat of a car") |
| `ZE00L1xx`, `ZE02L101` | letter drills (`A`, `B`, `C` ...) |
| `ZE01L1xx` | multiple-choice quiz: first record is the question ("Which is a State in the US?"), rest are answers |
| `ZE03L101` | misspelled words ("Abracadaver", "Alamaby") |
| `ZE04L1xx` | free sentences ("The quick brown fox jumped over the") |
| `ZE05L101` | names (Molly, Holly, Ally ...) |
| `ZE06L101` | question and answer text |
| `ZB01L1xx` | tiny boss-name tables (`ZEAL`, `QUAR`, `1st BOSS`) |

Category -> file range (table at 0x0058AAB8, `ushort` cumulative offsets into the name list at 0x004F0B78; variant n loads file
`offset + n - 1`, variant 0 loads nothing):

| Cat | Files | Count | Content |
|---|---|---|---|
| 0 | `Z000L010..L200` | 20 | typing lists (variant 1..19 reachable by the amount path, L200 only by a forced pick) |
| 1 | `ZB01L101,L201,L202,L301` | 4 | boss-name tables |
| 2 | `ZE00L101..L110` | 10 | letter drills |
| 3 | `ZE01L101..L198` | 98 | multiple-choice quiz |
| 4 | `ZE02L101` | 1 | |
| 5 | `ZE03L101` | 1 | misspelled words |
| 6 | `ZE04L101..L287` | 187 | free sentences |
| 7 | `ZE05L101..L188` | 88 | names (forced pick via 0x589F18 / 0x589FA8 tables) |
| 8 | `ZE06L101..L175` | 75 | question and answer text |
| 9 | `ZE07L101..L102` | 2 | forced pick: variant 1 or 2 by `[0x5E53E0] != 'A'` |
| 10 | `ZE07L201..L202` | 2 | same |

### The three globals the call sites test

- `0x00A0C3E8` = `g_stageIndex` (a word; the same variable `FUN_004B00F0` compares with 3 for the forced-pick tables, and that
  `FUN_00401000`, `FUN_00411580` and `FUN_0047CBC0` assign, e.g. 0xC for the comevtbl screen). The 400/500, 500/700 and 550/700 splits
  are stage 0 vs later, and stage 1 vs others.
- `0x00A37020` = `g_playerCount`: zeroed by `FUN_0044DA70`, `FUN_004717B0`, `FUN_00488FE0`, `FUN_004518F0`; `Player_JoinInit`
  (0x00483360) increments it for each joining player whose entry in the type table at 0x005B46B0 (stride 0x18) has flag 0x10
  (types 0, 1, 3, 4, 5).
- `0x00A37024` = a second counter, same places; `Player_JoinInit` increments it for entries with flag 0x20 (kinds 0, 3, 4 and the unused 5), see below.
  The stage-script opcodes 100 / 101 test it for 1 / 2, so it is the number of players of those types (one or two).

#### What the types are (`Player_JoinInit(player, type)` at 0x00483360)

The second argument is the *start kind* of a player task; it indexes the 7-row table at 0x005B46B0 (`{flags, state, hit timer, cb7C,
cb80, task fn}`, stride 0x18; the port's `PlayerInit(t, row)` in `world_player.cpp` is the same function). Flags: 1 = reset lives to the
setting, 4 = reset score, 0x10 = `++g_playerCount`, 0x20 = `++[0xA37024]`. The only callers pass 0, 1, 2, 3, 4 and 6 (never 5), each through
a thin task function:

| Kind | Caller (task fn) | Flags | Start state | Hit timer | Meaning |
|---|---|---|---|---|---|
| 0 | 0x482B50 (`Game_ResetNetworkFlags`) | 0x3D | 5 (playing) | 0x5A | the player's first start at the beginning of a game; also clears the 2-player result flags |
| 1 | 0x482B90 | 0x19 | 5 | 0xB4 | continue accepted: lives reset, score kept, counts in `g_playerCount` but not in `[0xA37024]`; consumes a credit (`[0xA37036]--`) |
| 2 | 0x482C20 | 0x08 | 5 | 0x5A | a player task recreated while the player's state is 2: nothing reset, nothing counted (see below) |
| 3 | 0x482C30 | 0x3D | 5 | 0xB4 | joined during the game (second player pressing Start): zeroes the stage records and the continue fields, longer hit timer |
| 4 | 0x483310 (via 0x4831B0) | 0x3C | 9 (idle / press Start) | 0x5A | the player slot in game mode 5, the attract demo (`demoFlag = gameMode == 5`); lives are not reset |
| 5 | none | 0x3D | 9 | 0x5A | unused row |
| 6 | 0x483320 (state table entry 12) | 0 | 12 | 0 | no counting, no timer, main fn 0x4AE620; not ported (port rows stop at 4) |

What the two counters are, from their decrements (the increments are the flags above):

- `g_playerCount` (0xA37020) is decremented at 0x482D1D in the player's main task `0x482C70` when its lives reach 0 (and
  `[0xA39F40] != 3`); the player then goes to state 4, the continue prompt. So it counts players **currently alive**. A continue
  (kind 1, flag 0x10) adds it back, which is why kind 1 has flag 0x10.
- `[0xA37024]` is decremented at 0x482FE3 in the out-of-game start function `0x483090` (state 6, game over) and not at the continue
  prompt. The port's `PlayerContinue` does the same: `--route` only when the continue timer runs out. So it counts players **still in the
  game**, including those waiting at a continue prompt. A continue therefore must not add to it again, and kind 1 has no flag 0x20.
  Closes the open question "is a continued player counted twice": no. Kinds 0, 3 and 4 (flag 0x20) are a fresh or late join; a player who
  game-overs (state 6) and joins again later is counted once more.
- Opcodes 100 / 101 therefore pick the script's word-list amounts by the number of players still in the game (1 or 2).

Kind 2 (state 2): `FUN_00450DF0` is sub-state 1 of game mode 6 (the table at 0x004F1318: 0 = 0x450C90, 1 = 0x450DF0, 2 = 0x450F50 =
the play frame, which waits until both players are in a state whose state-table field +4 is nonzero, 11 = the result report 0x47D9F0 ...).
It changes every player in state 5 (playing) to state **2** and calls the stage setup `FUN_00450E30`. That setup creates the stage-intro
task `0x451650`, which runs `0x483780`, **`0x483720`** and `0x483820`. `FUN_00483720` creates each player's task with the function
`table[state]` (state table at 0x5B4598), so a player still in state 2 starts through `0x482C20` = kind 2: back to state 5 with lives,
score and the counters untouched. So kind 2 is "a player who was playing carries into the next stage". No call site passes state 2 to
`FUN_00483910`, and nothing else writes it. The port does this: `World::Impl::ChainStage` (`world_st2.cpp`, called from `Step` when
`subState == 1 && nextEventMode >= 0`) builds a carry, and `ApplyCarry` maps state 5 to 2, sets the task function from the state table
(0x5B4598) and carries `players` / `route`; the task then runs `pfn::kRow2` -> `PlayerInit(t, 2)` (flags 0x08, nothing reset or counted).
(An earlier version of this note said nothing sets state 2; that was wrong, the comments there cite the other build's 0x0045FFF0.)
Two more things in `Player_JoinInit`, checked (static):

- **Lives test.** The original has `1 < g_gameModeType (0xA39F40) < 5`, the port `1 < gt < 4`. The port's `gameType` is a different
  numbering: original 2 = tutorial (`FUN_00450C90` sets `g_stageIndex` 8), 3 = the PC drill (stage index 7), 4 = Boss mode (stage 0 with
  `[0xA0D054] = 0x10`); the port's type 2 is the tutorial and the drill, its 3 is Boss mode, so the two tests select the same modes.
  Training Mode is not one of them: it is game type 0 with `g_stageIndex` 6 (`phase3/training-mode.md`), so its kind 2 start does not
  reset lives in the original; the port's `gameType == 2, eventMode == 6` branch of `GameStartFrame` (HOTD2-era) would, but nothing in
  the Tod front end reaches it (not verified by a run). The main menu `FUN_004973D0` also stores 0..5; the original has a type 5 with
  no port counterpart (no lives reset, `FUN_00450E30` treats it like 0 / 1).
- **Word-list re-issue.** When `[0xA37024] == 1`, after the row callbacks, every kind (including 2) runs `FUN_00495B20` (sets the two
  per-player selected-word slots 0x833F4C / 0x833F50 to -1, i.e. no word targeted), `FUN_004B0560` and `FUN_004BD820` (empty).
  `FUN_004B0560` clears the active word slots (`FUN_004B27E0`) and calls `FUN_004B00F0([0x8349A4], [0x8349A8])`, the last request.
  Guard: skipped when `g_stageIndex` is 2 or 3 and `[0xA0FB88] != 0`, or `g_stageIndex == 5` and (`[0xA0D054] == 2` or
  `[0xA0FB88] != 0`). The only writer of the request pair is `FUN_004B00F0` itself, so it survives stage changes. For a one-player
  stage carry the original therefore starts the new stage with the previous stage's word list and no word targeted, until the
  script's own opcode 100 / 101 or a code call replaces it. Port: `TypingModeController` keeps `wordGroup_` / `wordSelector_` across
  `ChainStage` (`beginChapter` does not reset them), and `StartStage` with a carry clears the target caches and input buffers, so the
  visible state is the same.
  Closed in the port (`World::Impl::TypingReissue`, called from `PlayerInit` when `route == 1` and `portTyping`): `World::Impl::TypingWords`
  records the last request (`typingLastGroup/Selector`, never reset, like 0x8349A4/A8); the re-issue drops both players' targeted
  words, applies the guard above (`g_stageIndex` = `TodEventMode(eventMode)`, `[0xA0FB88]` = `kHitsNotCounted`, `[0xA0D054] == 2` taken as
  `runner->scene == 2`, an assumption: 0x44F430 / 0x4A5910 / 0x450C90 write it as the scene index, boss 0x10 and training 0 match the
  port's scene) and calls `TypingWords` again, which also redraws a forced pick (-2) through the 16-entry ring. Differences left: a request
  that was never made is not repeated (the original would repeat (0, 0), which loads nothing); compiled for syntax only (the build is
  32-bit Windows), not run.

The nine callers of `FUN_00483720`. Each is the same trio `0x483780` (creates an HUD task), `0x483720`, `0x483820` (creates the
task `0x4837B0` that sets the camera layout from `g_playerCount`: 0 players -1, one player 0 or 1, two players 2), inside the start code
of a scene. The player tasks get `table[state]` of whatever state each player is in at that moment:

| Caller | Scene | State of the players then |
|---|---|---|
| 0x4769F3 (`FUN_00476860`) | full game reset | both set to 0 just before: kind 0 (join) |
| 0x401229 (task 0x401210, made by `FUN_00401000`) | the `g_stageIndex` 0xC screen (comevtbl) | as left by the previous scene |
| 0x41E83F (task 0x41E830, made by `FUN_0041E670`) | `g_stageIndex` 0xB, the ending | every player not in state 9 is set to 7 just before: `0x483190`, no body |
| **0x451669 (task 0x451650, made by `FUN_00450E30`)** | **stage start** (called from `FUN_00450C90` = mode 6 sub-state 0, `FUN_00450DF0` = sub-state 1, and the attract demo `FUN_00411580`) | **after `FUN_00450DF0`: state 2, so kind 2.** From sub-state 0 and the demo: as left by the join code (0 / 3 / 9 -> kinds 0, 3, 4) |
| 0x451A75 (task 0x451A70, made by `FUN_004518F0` case 0 and `FUN_004AE580`) | the GAME OVER scene (mode 7) | players in state 4 are set to 6 next (`FUN_00483910(6, 1, ...)`): `0x483090`, out of the game |
| 0x47D865 (task 0x47D860, made by `FUN_0047D7E0`, which `FUN_0047CE00` calls) | the result report | as left |
| 0x496B5F (task 0x496B50, made by `FUN_00496980`, called from `FUN_004517E0`) | a scene with `g_stageIndex = 10`, asset 0x92, ends through `0x4718B0`; skippable | as left |
| 0x4972BF (task 0x4972B0, made by `FUN_00497209`, no caller found, so a table entry) | a scene that sets `g_gameModeType = 0` | as left |
| 0x4AADC7 (code at 0x4AADA0, made by `FUN_004AA4D0`) | the typing stage start: `g_stageIndex = 10`, `[0xA37036] = 7`, then `0x4ABE00`, `0x4ABDB0`, `0x4ADB60` (the word-list call at 0x4ADB89) | as left |

Only the stage-start caller 0x451669 reached through sub-state 1 produces kind 2. Static reading only; the sub-state numbering comes from
`gameover-ids.md` and the table dump, not from a run.

### The 31 call sites of FUN_004B00F0 (category, amount)

All 31 are read from the disassembly (`objdump`, and Ghidra where it has a function). A category held in a register is `xor reg,reg` = 0
at every site, and the registers are not rewritten before the call (checked per function). Sites 0x406B9E, 0x4A697D, 0x4ADB89, 0x49AF96
lie in code Ghidra has not turned into a function; their instructions are read directly. The amount selects a list through
`FUN_004B0280`; category -1 with an amount other than -1 means category 0 with mode 1 (no rank chain); amount -2 is a forced random pick;
**category -1 with amount -1 loads nothing** (amount becomes 100 but the category stays -1, and `FUN_004B2B30` rejects it).

| Call site (function) | Category | Amount |
|---|---|---|
| 0x405085 (`HydraQuiz_BeginRound_PickRightHead`) | 3 (quiz) | -2 |
| 0x415604 (0x4155D0) | 8 (Q&A), sets flags 0x104 | -2 |
| 0x48B5BD (0x48B5A0) | 6 (sentences), sets flags 0x104 | -2 |
| 0x44F17D (0x44F170), reached from script opcodes 100 (0x44F1A0, runs when `[0xA37024] == 1`) and 101 (0x44F1C0, `[0xA37024] == 2`; otherwise both skip the 12-byte command) | `[cmd+4]` | `[cmd+8]` of the 12-byte stage-script command; see below |
| 0x414C71 (0x4146C0) | 0 | 100 / 300 / 500 / 600 / 700 by `[esi+0x1324]` (0..4) |
| 0x413B36 (0x413820) | 0 | 350 |
| 0x413F0D (0x413820) | 0 | 150 |
| 0x414042, 0x4140D4, 0x41411C (0x413820) | 0 | 850 |
| 0x4401B8 (0x440000) | -1 | by a counter `ebp`: <=5: 400, <=15: 300, <=30: 200, else 150; one call in 16 adds 100 (`ebp` <= 50) or subtracts 100 |
| 0x466F57 (0x466C90) | 0 | 550 if `g_stageIndex == 1`, else 700 |
| 0x46DD6D (0x46DD00) | 0 | 600 |
| 0x468737, 0x46877A (0x4686B0) | 0 | 350 |
| 0x468863 (0x4686B0) | 0 | 500 |
| 0x46E731 (0x46E500) | 0 | 300 if `g_playerCount == 2`, else 200 |
| 0x46E8DB (0x46E500) | 0 | 700 |
| 0x4B3F0B (0x4B3E70) | 0 | 400 if `g_stageIndex == 0`, else 500 |
| 0x4B36BC (0x4B35D0) | 0 | 500 if `g_stageIndex == 0`, else 700 |
| 0x406B9E (unnamed code, `ebp` = 0 from 0x406B4C) | 0 | 150 |
| 0x4AEAE1 (`FUN_004AE990`, stage init) | 0 | 100 |
| 0x48A5A8 (0x48A510), 0x4ADB89 (unnamed code) | -1 | 100 |
| 0x48A9B3 (0x48A670, case 6) | -1 | counter `n` (`[0xA0FBC6]`-based): `n` < 5: 100, else (`n` / 5 + (n < 35 ? 1 : 0)) * 100 |
| 0x4324F0 (0x432130, case 2) | -1 | counter `[0x5F548C]`: < 10: 100, < 40: 200, < 80: 300, else 400 |
| 0x4AA190 (0x4A9FB0) | -1 | by `[0x834248]`: < 4: 50, < 24 (0x18): 100, < 48 (0x30): 200, else 300 (the 0x24 and 0x30 steps give 200 both) |
| 0x499B5D (0x499B30, `param`) | -1 | `t[p] + rand % (t[p+1] - t[p])` with t = {100, 300, 500, 700, 900, 2000} at 0x588638; callers 0x4993D0 (`p` = `[ebp+0x1360]`) and the unnamed code at 0x49AF96 (`p` = `[ebp]`) |
| 0x4A697D (unnamed code near 0x4A68xx) | -1 | only if it differs from `[0x8349A8]`; by `ushort [esi+0x136]`: <=16: 200, <=24: 300, <=40: 400, <=50: 500, <=60: 600, else 700 |
| 0x4B0552, 0x4B059E (0x4B0540, 0x4B0560) | last request | re-issue `[0x8349A4]`, `[0x8349A8]` |

Stage-script commands (opcodes 100 and 101 in the table at 0x0059D700, dispatcher 0x0044E000): the commands are `{opcode, category, amount}`
in `game/evt/st*evtbl.bin`, found by scanning the files for the triple (the scan may miss odd alignments; no other
call can supply these). Opcode 100 applies when `[0xA37024]` (the typing-player count, see below) is 1, 101 when it is 2; the pairs have different amounts (for example 600 / 650).

| File | (op, category, amount) x count |
|---|---|
| `st1evtbl.bin`, `trnevtbl.bin` | (100, -1, -1) x 2 each: loads nothing |
| `st2evtbl.bin` | (100, 0, 64) x2, (100, 0, 65) x3, (100, 0, 200), (100, 0, 250), (100, 2, 48) x3, (101, 0, 64), (101, 0, 250), (101, 0, 300) |
| `st4evtbl.bin` | (100, 0, 300 / 310 / 400 / 410 / 600), (101, 0, 400 / 410 / 500 / 510 / 700 / 800) |
| `st5evtbl.bin` | (100, 0, 600 / 700 / 800), (101, 0, 650 / 750) |
| `st6evtbl.bin` | (100, 0, 250 / 550 / 800), (101, 0, 350 / 800 / 900) |
| `st3`, `adv*`, `com`, `end`, `les`, `tra` | none |

So nearly all calls are category 0 (typing lists Z000L010..L190) with an amount of 50..900 (2000 at most from the 0x588638 table). At the Normal scale 0.1 the value
is 10..85, the rank chain shifts it, and `(v + 5) * 0.1` gives variant 1..9, i.e. `Z000L010..L090`; at Very Easy (0.06) the value
is 6..51 and the variant is 0..5. The difficulty therefore shifts the typed text towards the shorter lists. Calls with
categories 3, 6 and 8 are forced picks (-2) and do not depend on the difficulty; the only other non-zero category is the script's (100, 2, 48), a letter-drill list in stage 2.

## Port status

- Story / Arcade / Boss mode copy the option into `cfg.difficulty` (`world_tod_menu.cpp`), which drives the attack delay and the
  scoring percentage; both match the original.
- Tutorial and Boss mode use the Normal attack table, as in the original (`gameType` 2/3 forced to index 2 in the port).
- The starting-rank lookup in `World::Impl` (`kEnemyInitialRank[difficulty]`) is overridden to 1 / 7 for port typing play; the
  original has no difficulty dependence there, so that is harmless.

## Open

1. Done: the port's counterpart of `FUN_004B0280` is `TypingWordBankLevel` (`typing_words.cpp`; it already had the rank chain). It
   multiplied the selector by a fixed 0.1; it now takes the scale of 0x004AD5E0 (0.06 / 0.08 / 0.1 by difficulty in game types 0
   and 1, else 0.1). Resolved by reading the constants and the x87 code (the decompiler hides the last step):
   - `[0x00834148]` has one reference in the whole binary (the read at 0x004AD671), no writer, so it stays 0 and the 0.2 scale is
     dead code. Nothing to port.
   - `[0x4E21BC]` = 1.2. `[0x5E53E0]` is 'A' in normal play (set by `0x004AE990`, `0x004ADBF0`). Only the attract demo
     (`0x00411580`, `g_gameModeType` 0) sets it to 'K' on odd demo indices, so the 1.2 factor never applies to real play.
   - Thresholds (v = amount * scale): 15, 30 add a per-rank byte; 45, 65, 85, 120, 150, 180, 210, 240 multiply by
     `1 + rankfloat * {1.5, 1.4, 1.3, 1.2, 1.0, 0.9, 0.8, 0.7, 0.6}`. Clamp to [0, 2000]. Result `ftol((v + 5.0) * 0.1)` capped at 19,
     0 if v < 3.0. `TypingWordBankLevel` matches all of this (rank floats and both byte tables compared with 0x005E5338..).
   - One difference found and fixed: the original returns 0 for v < 3.0, the port returned 0 for v <= 3.0.
   The 31 callers' category map is in the section above (static reading; the exact meaning of the variant order is still unconfirmed on the original).
2. Measure on the original (`todus`): attack delay at Very Easy vs Very Hard, to confirm the table reading.
