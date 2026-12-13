# Two-player Arcade result screens (Todus = Tod_e.exe, image base 0x400000)

Source of the observations: `~/todi18n-inv/p3x/orig2p/FINDINGS.md` (original run, screenshots). Code addresses below are from the
pristine Tod_e.exe (file offset = VA - 0x400000), disassembled with objdump.

## Handover (2026-12-04)

**State.** Port side is done for 2P result screens: chapter result (two columns, WIN/LOSE, life bonus), final book (radar spread, chapter spread, no name
entry), no chapter-ranking popup. Commits on branch `p3-merge` (local, not pushed): `de52df8` (superseded), `e8a04c6` (always flip), docs
`a0cc091` `61705cf` `5672dfd`. The addresses below are `Tod_e.exe` (EU, the Ghidra project `ghidra-tode`, now with names, see the last section); the game that the
tools patch is the US `TODUS.EXE`, whose code is shifted (the Hydra code is 0x170 later) and whose globals differ.

**Settled by the original, 2026-12-04.**
* No chapter-ranking popup in 2P: `g_isVersusOrNetwork` is 1 for two players (`0x4837CC`), state 4 skips the popup (`0x491A30`).
* Book in a 2P Arcade run that reaches the credits: radar page, Enter, chapter page, Enter, game over. `g_reportEndingCleared` stays 0; the port always
  flips for two agents (an earlier `!cleared` condition was wrong and is reverted).
* WIN/LOSE and life bonus x1 / x0 on the 2P chapter result agree with the port.
* The stage records are wiped by `Player_JoinInit` for a player who is (re)started: start kinds 0 and 3, i.e. a join or a continue. The first original run
  (P1 joined late, one game over at the chapter 3 quiz boss) showed No Clear for P1's chapters 1-5, which fits.

**Open (small).**
1. P2 No Clear prediction: in a run where P2 continues in chapter 5, the chapter page should show No Clear for P2's chapters 1-4 and points for 5-6. The run of
   2026-12-04 had exactly that setup, but nobody looked at the chapter page. Cheap to confirm: repeat the run and capture the chapter page.
2. No pixel diff of the 2P final report and the 2P chapter result against the original (only by eye). Frames of the run: `/tmp/qt/run` (temporary, gone after a reboot).
3. When `g_reportEndingCleared` can be 1 (stage index 6 cleared; 7 stage slots per player) is unknown. It may be another mode; it is irrelevant for Arcade.

**How to repeat the original 2P run** (needs the user at both keyboards; the Windows box is the user's personal desktop, ask first, never type blind):
1. `todi18n` repo, `win/`: `python3 win/todwin.py serve de` (server, pid file), `python3 win/todwin.py start` (types the agent loader into Win+R), `send ping`.
2. Build the exe: `python3 tools/todpatch.py --lang de --fontbin ~/tod-work/install/word/font.bin ~/tod-work/cd/TODUS.EXE /tmp/Todus.exe` (needs the 2P keyboard row;
   `kbd1` / `kbd2` stay in the box's `todi18n.ini`). `send kill`, `put /tmp/Todus.exe install/Todus.exe` (keep the original as `Todus.orig.exe`; `launch` only accepts the name `Todus.exe`).
3. Set `autotype=1` and `warp=4` in the box's ini, English: `language=en`, mount `TOD.iso` (all through the PowerShell window the previous session left open, after a screenshot to
   check the focus; keep a `todi18n.ini.bak`). `send launch`. P1 starts Arcade with the laptop keyboard, P2 joins with the external one at the first scene.
4. Captures: `win/vnc.sh capture FILE`, black frames are normal (fullscreen DirectDraw), repeat until bright. Page turns of the final book need real key presses (the agent's Enter
   did not turn the page in 2P).
5. Restore at the end: `send kill`, original exe back, ini back, `Dismount-DiskImage`, `send exit`, stop the server.

**Autotype traps found on the way** (`todi18n` `tools/todpatch.py`, notes in `wine/WARP.md`): it now types the right quiz answer by the head flag (`0x1000000` in
owner+0x194; a quiz round = one head with it, two with `0x800000`); the Ghidra project is the EU exe, so every address read there must be re-found in `TODUS.EXE`
(search the code bytes) before it goes into the patch; box+0x20 is not always a pointer; slots 0/2/4 of the object table are ordinary objects outside the Hydra fight. Test bench:
a full 1P Arcade pass in Wine at warp 8 (`wine/warp_launch.sh 8 1`, then Return x5), the name entry needs Return, Up, Return after every chapter. Verified: all six chapters,
both quiz bosses, Rank S.

## 1P versus 2P

* Result task init `0x491E60`: at `0x491ED1` `cmpw $1,0xa37020` (player count) and `0x9e1b80 == 0` (no network) give the 1P task
  (`+0x36` = player index). Otherwise `+0x36 = 2`: the two-player layout (visibility init `0x491F70`, 2P branch `0x4922BD..0x492850`).
* Driver `0x492860`: state machine on `task+0x34`, 11 states (handlers `0x490830 0x490f40 0x491050 0x491590 0x491a30 0x491b70 0x491be0
  0x491950 0x491c10 0x491c10 0x491c20`); sub-state `+0x35`, timer `+0x38`, index `+0x3c`, alpha `+0x70`.
* Piece tables (0x24-byte pieces, `+0x22` visible, `+0x23` linked): left `0x5B8CFC` (227 pieces, category page, states 0/1), right
  `0x5BB814` (153 pieces, WIN/LOSE card, state 2 on). Helpers: `0x495220` visibility, `0x4952c0` number, `0x495270` glyph link,
  `0x4901e0` number into the table of the current state (font 0 `0x5bb99c`, 1 `0x5bbb24`, 2 `0x5bbcac`, 3 `0x5bbe58`).
* Reveal functions `0x490190` base, `0x490280` rescue, `0x490330` accuracy, `0x4903d0/4a0/570/640/710` rank rows E..A take
  (task, side, mode); 3-element arrays indexed by mode (0 = 1P, 1 = P1 column, 2 = P2 column).

## Chapter result page (item 1)

Two columns AGENT-1 / AGENT-2, one gauge per side (x = 61 + side*518, thermometer from the running totals at `0x877148[side]`,
graph `0x490950`: ticks 5+i / 15+i, best markers left 123/124 + 121/122, right 80/81 + 78/79, mean markers left 223-226, right 133-136).
Category wait is 0x82 frames (1P: 0x1E). Port: `DrawTwoPlayerResults` (world_typing_results.cpp), layout tables extracted by
`tools/extract_two_player_result_layout.py` into `src/game/typing_result2p_layout.inc`.

## WIN!! / LOSE card (item 2)

State 2 timeline (age from the transition): decorations at 2,4,6,8,11,15,18,21,23,25,27; totals at 55 (pieces 126/69, visible 120/63);
second decoration group 87..114; WIN/LOSE at 154 through `0x491520` (right pieces 151/152, glyphs `0x5b4e84`); Life Bonus at 254
through `0x4913B0` (pieces 132/75, glyphs `0x5b4e18`, labels 131/74; the better side gets a life through `0x483f80`); state 4 at 314
(the grade state 3 is skipped). Port: `TypingResultTask::two`, phase 2 = 314 frames, TypingAddLife for the better side (both if equal).

## Final report (item 3)

Task `0x47DFC0`, init `0x47D9F0`. Kind `0x813930`: bit0 = player 0 played (`0xa0fcec`), bit1 = player 1 (`0xa0fef4`); kind 3 = both.
Draw `0x4A1BA0` (2P) versus `0x4A19F0` (1P); page `0x4A2700` (table `0x5d3bc4`, side*25), chapter lines `0x4A2920` (`0x5d349c`; no-clear
`0x5d051c`, game over `0x5d034c`), photo `0x4A25E0`, radar `0x4A2A00` (model 0x156C+player, x `0x5E4924[side]`). Book pages through
`0x5880A4`: spread 1 = pages 8/9 (models 0x156F/0x1570), spread 2 = 6/7 (0x156A/0x156B). Name entry at `0x47E0B9` requires kind < 3, so
no name entry in 2P. After the closing the original goes to mode 0xD only when `0x484060` gives a rank, otherwise mode 7 (title).
Port: `world_typing_report.cpp` (`ContentsTwo`, flip leaf, `typingPlayed[2]` set in world_player.cpp when a player joined).

## Zeal (item 5)

CH1-BOSS.md: rider hp 90 -> -30, three kills of 40. The port had a shortcut in `BossHits2` (`hp < 1 + hpMax/30 -> 0`) that killed Zeal
on the second word (90 -> 50 -> 10). Removed; the original death test is `hp < 1` (`0x49D4F8`). With two players 35 per word:
55, 20, -15 = still three words.

## Not verified / open

* Page flip (`g_reportEndingCleared`, `0x813934`): `FinalReportTask_Init` (`0x47D9F0`) sets it to 1 when `g_player0_finalStageStatus` /
  `g_player1_finalStageStatus` (`0xA0FD54` / `0xA0FF5C` = player struct +0x68 = the status byte of stage index 6) equals 1. With kind 3 and the
  flag 0 the book turns to the radar spread first (`0x47E1B6`), then on Enter to the chapter spread, then closes; with the flag 1 it goes straight
  to the spread after. The writer is `ChapterResult_StoreStageRecords` (`0x492910`): byte 0 of `record[g_stageIndex]` = `g_chapterResultComputed[side*7 + stage]`
  (`0x813F50`, set by `ChapterResult_ComputeScore`), written for stage indices 0..6; status 2 = game over (`0x48300F`, `Arcade_GameOverCountdown`).
  **Observed (original, 2026-12-04, Windows box, 2 players, full Arcade to the credits):** the final book showed the radar page, then the chapter
  page after an Enter, then game over after another Enter. So the flag was 0 although the ending was reached: stage index 6 is not a stage
  an Arcade 2P run clears (an earlier reading "flag = ending cleared" was wrong). The port always flips for two agents, which matches;
  where the flag can be 1 (another mode with 7 stages?) is unknown.
* Chapter-ranking name popup: RESOLVED, the port is right. State 4 (`0x491A30`) skips it when `g_gameModeType != 0` or
  `g_isVersusOrNetwork != 0`; the start task `0x4837B0` sets `g_isVersusOrNetwork = 1` and `g_activePlayerOrTwoPlayer = 2` for two
  players (cleared again by `Game_ResetNetworkFlags` `0x482B50` and at the end of the result `0x491C20`). So 2P never shows it.
  (Had it run, it would test player `g_activePlayerOrTwoPlayer & 1` = P1 with `g_chapterScore` against `g_chapterRankingTable`, chapters 0-4 only.)
* The original showed "No Clear" lines for chapters 1-5 on P1 in one run (P1 only had ch6, 7640 pts; P2 had all chapters). Likely cause,
  found statically 2026-12-04, NOT verified in a run: the stage records of a player live inside the range `Player_JoinInit` (`0x483360`)
  zeroes (player struct +0x0C..+0xA8, 0x27 dwords) for the start kinds 0 and 3 (kind 3 = `FUN_00482c30`, which also resets the continue
  fields), and `ChapterResult_StoreStageRecords` only writes a record for a player whose played byte (+0x14C) is 1 at the end of the stage.
  So a player whose slot is (re)started in the middle of the game (a join or continue by Enter) loses the earlier chapters' records and the
  report shows No Clear for them, keeping only the later ones. Needs the original's run log (did P1 game-over/continue or re-enter before
  chapter 6?) or a second original 2P run. CONFIRMED by the player of that run (2026-12-04): the game was started with P2's keyboard,
  P1 joined later, and P1 also lost all lives once at the chapter-3 quiz boss (the continue re-enters via kind 3 and wipes the records). The port keeps the records per player from the start, which is right unless a (re)join happened.
* The final report was compared with the original screenshots by eye only, no pixel diff. A second original 2P run was made 2026-12-04
  (Windows box, autotype for P1, P2 joined by hand and used one continue in chapter 5, credits reached): the 2P chapter results showed WIN/LOSE with
  life bonus x1 / x0 as in the port, the book showed radar page -> chapter page -> game over (see the page-flip item). Not captured: the chapter
  page of that run (whether P2 showed No Clear for chapters 1-4, as the Player_JoinInit explanation predicts), and no pixel diff was taken.

## Names given in Ghidra (project ghidra-tode, 2026-12-04)

Functions: `FinalReportTask_Init` 0x47D9F0, `FinalReport_DrawTwoPlayer` 0x4A1BA0, `FinalReport_DrawOnePlayer` 0x4A19F0, `ChapterResultTask_Init` 0x491E60,
`ChapterResult_ComputeScore` 0x491C70, `Ranking_FindInsertSlot` 0x4A0F80, `Ranking_FinalRankOfPlayer` 0x484060, `Arcade_AdvanceToNextStage` 0x4511C0,
`Arcade_GameOverCountdown` 0x4513B0, `ChapterResult_StoreStageRecords` 0x492910, `Game_ResetNetworkFlags` 0x482B50, `Player_JoinInit` 0x483360.
Data: `g_reportEndingCleared` 0x813934, `g_reportPlayerMask` 0x813930, `g_reportSpread` 0x813940, `g_isVersusOrNetwork` 0x9E1B80,
`g_activePlayerOrTwoPlayer` 0xA34D20, `g_playerCount` 0xA37020, `g_stageIndex` 0xA0C3E8, `g_gameModeType` 0xA39F40, `g_chapterScore` 0x87714C,
`g_chapterRankingTable` 0xA38CE8, `g_chapterResultComputed` 0x813F50, `g_playerStructs` 0xA0FBA0, `g_player0_played` 0xA0FCEC, `g_player0_stageStatus` 0xA0FD24, `g_player0/1_finalStageStatus` 0xA0FD54 / 0xA0FF5C.
`0x491A30` is not a defined function in Ghidra, so it carries a comment instead of a name.
