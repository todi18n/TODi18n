# Boss 9 (Emperor), Arcade stage 6, 2-player (worktree p3w-boss9)

All addresses are Tod_e.exe (Ghidra `ghidra-tode`), checked by decompile and disassembly (`/tmp/tod.dis` style objdump).

## Boss 9 gaps

1. **0x200 typing-window bypass on the orbs** (was "not ported"). The orb task `0x00416AE0` clears
   `+0x194 &= ~0x200` at the top of every frame (`and $0xfd,%ch` at 0x416AEE). The flight states set it again:
   * pattern-3 orb, state case 2 (`0x00416EC0`, write at **0x41723F**): while `t != 0 && t < f1338-10` inside the flying branch;
   * pattern-4 even orb, state case 4 (`0x00417520`, write at **0x417CED**): `t != 0 && t < f1338-0x1E`, after the branch chain (odd orbs never set it).
   Effect: `TypingTargetSpec` gating in `world_typing.cpp` (flag 0x200 skips the off-screen / event-camera visibility checks), so a
   flying orb keeps its word while it is off the visible prop window. Port: `TaskOrb` clears, `OrbState3` / `OrbState4` set.
   Visible effect on the autotyped Boss 9 run: none (still 1:29.83, same as before), as expected for a visibility gate.
2. **Item 0x13 (molotov) effect.** `0x00418D40` (called when an orb's flag 8 is set) in boss sub-state 2 accepts
   "`n_live_orbs == 1` **or** `DAT_00A372B0 & 0x800`". `0x800` is set by the item use `0x004ACF30` case 0x13
   (`A372B0 |= 0x800; A372B4 = -1; 0x004B1370`) and cleared by `0x004ACDE0` once `0x004B1370` has counted >0x3C frames
   (`DAT_00834A00`, counted only while `DAT_00833F4C[player] == -1`). The use also needs a live typing target (`0x004ACDA0`).
   Port: `World::Impl::itemFlameFrames` (61) is set when the Original-mode inventory uses `MolotovCocktail`
   (`world_typing.cpp`), decremented per typing step, and read in `OrbHitsBoss` (sub-state 2 only, sub-state 1 still needs the last orb).
   **Ordinary enemies (2026-12-07, Ghidra):** the same flag drives `0x004ACDE0` every frame -> `0x004B1370` sets the player's state flags 4 (select), 8 (type) and 0x40 (finish, `0x004B12D0` / `0x004B12F0`), and `0x004B1E60` then types the next word's expected character (`0x004B2CE0` mode 1) and completes it: one word per frame, scored like typed words. `DAT_00834A00` counts the frames without a selected word; past 0x3C `0x004B1350` clears the flags. Port: `molotovCount` + the block after the item keys in `world_typing.cpp` (select the next lockable word, queue its remaining characters; ordinary words first, then boss/orb words). It replaces the old "complete every target in one frame, unscored" shortcut. Tested in Original mode (unlocks flag 0x08): 3 zombies -> words 3, points 135, killed on consecutive frames. Sulphuric acid (case 0x14, task `0x004B1400`): 6 frames wait, up to 6 frames selecting the next word, then type and finish exactly one word (flags 8 | 0x40), 5 frames rest; the player's own typing is locked meanwhile (state flag 0x20). Port: `acidPhase` in `world_typing.cpp`; tested by temporarily mapping the molotov key to acid (1 word per use, scored). A running molotov also refuses further item use (`0xA372B0 & 0x3C00`).
   **Use gate (2026-12-07, Ghidra):** `0x004ACDA0` walks the 14-slot word-box table `0xA36A60` (box task tag 0xDC, `0x004AD4F0`) and requires a non-empty word (+0x98) - bosses, orbs and quiz answers count. The port's gate used to ignore boss words, so the item never fired during a boss fight; it is now `typing.hasWord()`. Tested in Original chapter 6 (autotype stopped at frame 17200, resumed 17900 with `TOD_AUTOTYPE_STOP_FRAME` / `TOD_AUTOTYPE_RESUME_FRAME`): the molotov completed the boss phrase "Knife hidden in a cake" and typed the following words.
   **Cutscene drop (2026-12-07, Ghidra + port run):** `0x004ACDE0` runs `0x004B1370` only while `DAT_00A39F94 == 2`; otherwise it calls
   `0x004B1350` (clears the flags and the counter) and the effect is over at once. `A39F94` is the letterbox state (port: `letterbox`; 1 bars opening,
   2 open = normal play, 3 closing, 4 bars shown; set by event op 0x1F / `0x44E6A0` and `0x480580` op 0x1B). The `833F4C == -1` gate was already
   modelled (`!selected`). The port now ends the molotov when `letterbox != 2`. Port run (Original chapter 6, seed 1, autotype, molotov key injected
   by a temporary debug patch): at frame 828, letterbox 2, the molotov completed the word at once and ended 60 frames later; at frames 2584..2616,
   letterbox 1 (bars opening) with a word on screen, nothing was typed. Not compared with an original run. The `DAT_00A37038 != 5` test in
   `0x004B1370` (that is the game mode id, set by `0x4717B0`) only withholds the finish flag 0x40 in mode 5; not modelled, mode 5 was not identified.
   Boss mode and Arcade have no molotov; it needs Original mode with the item (password flag 0x08 gives two) in chapter 6.
3. **Creature-2 flame draw: already present, nothing to do.** Tod `0x00419F15..0x419FB4` (case 3 of the pattern-2 creature,
   `tick < 0x32`): translate (7, -4.5, 0), RotY 0x4000, RotX 0x2000, scale 1.5, then models `0x9AB + A0D228 % 0x27` and
   `0x1A50 + (A0D228 & 0x1F)`. `TaskCreature2` case 3 in `world_st6_boss.cpp` draws exactly these two. The old note "not ported" was stale.
   Not seen in a still of the autotyped run (short window), so the image itself is unchecked.

Boss mode 1..9 (warp 16 + autotype, `--boss N`) all reach the ranking book: 0:36.05, 1:02.58, 0:44.53, 0:49.38, 0:48.03, 0:34.23,
0:36.10, 1:30.15, 1:29.83 (Emperor).

## Arcade stage 6

Original (laptop Wine, warp 8 + autotype, Arcade from the title, own prefix): clears chapters 1..6, the ending, the credits roll
(capsule hall, "PROGRAMMERS"), the report ("Original Sin 9762 pts") and profile entry.

Port, `--arcade 6` autotyped: it stopped in GAME OVER after the corridor mission. Cause (not the warp, not the boss):
* The corridor mission (`typing_challenge`, "Repel all zombies in 30 seconds", quota 0, deadline mode) spawns a zombie every
  `interval` frames. At frame 11271 (seed 1) the spawn and the deadline fell into the same frame. `result()` ended the new,
  not yet initialised zombie once (hp 0, behaviour 6, `typingFlags |= 0x400`, `EnemyOnDeath`), then its first run set hp 230 /
  behaviour back; it stayed as an attacker with a hidden word box (flag 0x400 hides the post, see `world_typing.cpp:153`) and
  killed all lives after "MISSION COMPLETED".
* The original's result states (`0x00496510` / `0x004966A0`) do not loop over enemies at all; the zombies are presumably ended on their
  side by the mission flag `DAT_0087713C == 0` (cleared in `0x004966A0`; the enemy-side check was not looked up). The port emulates this with the loop. Fix: the loop
  (`endEnemies`) runs every result frame, and an enemy that was ended and came back alive is ended again (set `challenge.ended`).
* After the fix the autotyped run goes corridor -> hydra quiz -> Emperor dialogue -> boss fight -> ending camera -> credits roll
  (typed staff roll in the capsule hall) -> report with chapter 6 "9999pts" and the name entry. Shots in
  `~/todi18n-inv/p3w-boss9/out/a6e`.

Re-check 2026-12-07 on current main (`--arcade 6`, `TOD_WARP=4`, `TOD_AUTOTYPE=1`, seed 1): chapter 6 played through all 13 sections (5 lives kept), boss, ending, typed staff roll, and the AGENT RANKING REPORT with 1st "9999pts" - no game over, no hang (about 100 s wall time).

Autotype note for runs: `TOD_WARP=8` types one character per presented frame, i.e. 1/8 of the original's characters per
simulated frame; timed missions are lost at high warp. Use warp 2-4 for Arcade 6 (the original's warp build types per simulated frame).

## 2-player Arcade

The 2P result screens are ported and checked against two original 2P runs (2026-12-04), see `two-player-results.md`
(two-column chapter result with WIN/LOSE and life bonus, final report with AGENT 1 / AGENT 2 books, no name entry and no chapter-ranking popup in 2P).
Port-side checks of 2026-12-07 with `TOD_AUTOTYPE=2` (second typist joins by itself) plus ctl `type2` / `enter2`, `--arcade 1` and `--arcade 4`, warp 4-8:
both HUD sets present: PERFECT counters left (P1, red lives) and right (P2, blue lives), "2P" tag, both life rows, boss bar.

Open items are listed in `two-player-results.md` (P2 No Clear prediction, no pixel diff).

**Superseded:** an earlier version of this section said the port showed a single "AGENT-1" panel with one name entry and that the original's
behaviour was unknown. That described a state before the 2P result commits (`26a6a78`, `7928bee`, `98b8970`) and is no longer true.
