> **2026-11-22: the consolidated, corrected port specification is `VSCPU-SPEC.md`. This file is the chronological working log; where they disagree the spec wins (list of superseded statements: spec section 12).**

# VS CPU mode in the original (session s90, 2026-11-21) - reconnaissance

Reach it: unlock with password `BBCDTBC` (see ../password/PASSWORDS.md), the drum then shows "VS CPU mode" between Boss and Rankings
(cursor lands on it after the paper card). Scratch driver: `k.sh` / `k.py` (XTEST, Shift via `S-x`), original on Xephyr :907.

## Flow seen (all screenshots in this directory)
1. Paper "ATTENTION - VS CPU Mode is..." (`original-attention-paper.png`): competes against a computer character for the best general score;
   1. one player mode, 2. final chapter cannot be selected, 3. unlimited lives but **-100 points for any damage taken**. "Press the Enter key to skip".
2. Character select "VS CPU MODE" (`original-character-select.png`): film strip with arrows, name label ("A CITIZEN" first), neighbours show
   CAN'T PLAY stamps (locked opponents), speech box "Select a character to compete against in this mode!" with the agent figure bottom left.
3. Chapter Select (`original-chapter-select.png`): normal Chapter Select, number 1..6 with countdown; chapter 6 is CAN'T PLAY.
4. Play: the stage runs as in Arcade with typing prompts; the HUD shows two `PERFECT nn` counters - left = player, right = the CPU opponent
   (`original-ingame-hud.png`, CPU already at 03 while the player is at 00).

## Open (next steps)
- Todus.exe handler for menu type 5 (cursor index -> 0xA3CAE0 = 5), the opponent unlock rules, how the CPU "types" (timing per word? accuracy per character?),
  the result screen comparing both scores, damage -100 rule, `scr_tod_vscpu.bin` / `scr_tod_vscpu2.bin` content (character select / result art?).

## Static decode, round 1 (Todus.exe, `objdump -M intel`, VA as in PASSWORDS.md)

- **Game type = 5.** Return on the drum stores the cursor index in `0xA3CAE0` (0x49858D); the same dword is read in 141 places. Sites that
  test `== 5` (the VS CPU specifics): 0x451812 (dispatch table 0x451870 on game type 0..5, pushes the intro/paper screen: type 5 -> 0x496580),
  0x4784AE + 0x479873 + 0x487408 (enemy / actor creation), 0x4848FB, 0x487E8E, 0x4921D9, 0x4963A0, 0x496435, 0x4964E7, 0x4B35E5.
- **Opponent select** (state at 0x4A5EA0.., object fields `[+0x135C]` = selected character, `[+0x1354]` = group): on confirm 0x4A5EE0 stores
  `0xA0FBF0 = sel`, `0xA0FBE0 = sel + 0x39` (actor type id), `0xA0FBE4 = sel + 0xC4`, `0xA0FBE8/EC = table 0x58CED0[group*8]` (model ids).
  The first character is "A CITIZEN" (type 0x39); the others are CAN'T PLAY until unlocked (unlock rule not found yet).
- **Opponent card** (`original-opponent-card.png`, screen texture, text is baked into `scr_tod_vscpu*.bin`): name, level (Beginner), age + blurb
  ("61 years old. Can't touch-type, but tries as hard as he can."), five grade letters: Typing speed D, Special key D, Decision making D,
  Reflexes E, Accuracy E. These five are the AI parameters; the numbers behind them are not found yet.
- **Actor creation** (0x4784AE / 0x487408): when game type is 5 and the stage actor's type equals `0xA0FBE0`, its model is replaced with `0xA0FBE8`
  (so the CPU opponent is an actor of the chosen character type placed in the stage), and flag `0xA0FBF0` marks which slot is the CPU.
- **Damage** (0x4848FB): game type 5 calls `0x484D50(player, -100, 0)` = score -100 per damage (matches the paper: "lose 100 points").
- **Input** (0x4B35E5): in type 5, the slot equal to `0xA0FBF0` gets its keyboard byte forced to 0, i.e. the CPU slot ignores the keyboard and is
  fed by the AI instead (the AI feed itself not located yet).
- **Result** (0x4921D9): in type 5 compares the two scores `0x879CEC` (player) / `0x879CEE` (CPU); equal -> branch 0x4922DD (draw), else
  calls 0x484BB0(win/lose) and shows the matching result art.
- **Observed**: after Chapter 1 (nobody typed, 40 s) the game returned to the opponent select screen, i.e. the mode loops
  opponent select -> chapter select -> chapter -> (result?) -> opponent select. Result screen not yet seen.

## Next
1. Locate the AI (what writes the CPU's keystrokes / kills): xref `0xA0FBF0`, `0xA0FBE0`, `0x879CEC`; watch the CPU counter in memory during a run.
2. Result screen: run a chapter with the warp/autotype build so the player scores something and capture win/lose/draw art.
3. Unlock rule of the other opponents (arrays 0xA3C94C[14] / 0xA3C95F[5] from PASSWORDS.md are suspects).
4. Port in this order: drum entry + paper (small), opponent select with only the Citizen, chapter run with a CPU counter, result screen.

## Round 2 (dynamic, 2026-11-21): the CPU scores through the normal kill path
Method: `sample_scores.py PID SECONDS` reads `/proc/PID/mem` (ptrace_scope 0): per-slot score struct `0xA12740 + slot*0x208`
(`+0x148` score dword, `+0x12A..` six word score-by-category, `+0x136..` six word counters) and `0x879CEC` (two words, result compare).
- `0xA3CAE0 = 5`, `0xA0FBF0 = 1`: **the CPU is player slot 1**; the human is slot 0. Both slots are ordinary player tasks (0x13F8 bytes, `0xA39638 + 4*slot`);
  the CPU is not a separate actor with its own AI task, it only has its keyboard byte forced to 0 (0x4B2D32 / 0x4B35F0) and its model swapped.
- Score adds go through `0x484D50(slot, points, category)`: category 0 = base, 3/4/5 = speed bonus 15/10/5 (a kill also bumps the counters).
  The kill scoring is the one function 0x40AA90 (prompt completion): grade 0..4 from `time[slot] / par`, base points from 0x484DC0
  (par<=20 ->10, <=30 ->12, <=50 ->15, <=70 ->17, <=100 ->20, <=120 ->25, <=150 ->?, else 35), bonus from table `0x5B86FF[grade+1]`, rank popup "RANK D" over the zombie.
- Chapter 1 vs A CITIZEN (all D/E grades), CPU kills at t = 21.1, 23.1, 26.5, 37.4, 40.2, 44.7, 53.1, 58.5 s after the chapter was entered
  (first kill after ~21 s, then one per 2..10 s); points per kill 22, 25, 17, 17, 22, 17, 17, 15, i.e. base 12 + bonus (grades mostly 4/5 = slowest, one grade 3). Human stayed at 0.
- 0x453F10 (slot -> key byte `0x814F05+slot*20`) is the keyboard device state only; the CPU's input does NOT come through it, so the AI injects at prompt level.
- Not found yet: what writes the CPU's `time[slot]`/completion. 0x40AA90 is only reachable through a function-pointer table (file offset 0x196A78), no direct caller.
- No debugger on this box (no gdb/winedbg); further decode = static (xref table at 0x196A78) or a memory watch with a polling sampler on the prompt objects.

Plan if the AI stays hidden: port with a fitted model (one kill per N s per enemy, grade from the opponent's five letters), run the real prompt/kill path for slot 1.

## Handoff (end of session s90 round 2)
State: worktree `~/projects/hotd2-re-s90` (branch tod-parity-s90, local commits 9db6e3a, 31dbef4, e5a9306, NOT pushed), build `~/build/hotd2-s90`, scratch `~/s90-work`.
Original may still be running on Xephyr :907 (`k.sh Return` etc. drives it; at last check it was mid chapter 1 of VS CPU; restart via start_original.sh + unlock BBCDTBC).
Recommended next session (option 2): port the visible flow first with a fitted CPU model, then swap in the real logic if found.
 1. drum entry "VS CPU mode" + paper (reuse s89 password paper card), game type 5
 2. opponent select (film strip, A CITIZEN only, card with grades D D D E E, others CAN'T PLAY)
 3. Chapter Select (ch 6 locked) then Arcade run: second player slot with CPU kills (~21 s lead-in, then one per 2-10 s, base 12 + bonus 15/10/5, mostly slowest grades), -100 per damage, unlimited lives, two PERFECT counters
 4. result screen (still never seen: win/lose/draw art at 0x4921D9) - capture first with the warp/autotype build
Alternative: keep decoding the AI (table at file offset 0x196A78, prompt-object polling, no debugger available).
Still unknown: other opponents' unlock rule (arrays 0xA3C94C[14] / 0xA3C95F[5] suspects), result art.

## Round 3 (2026-11-22, on refbox): debugger + the CPU's typing record
**Addresses in this document are for the exe refbox runs (`refbox:~/tod-work/install/Todus.exe`, copy in `~/s90-work/refbox-exe/`), NOT `~/tod-en-src/Todus.exe`** (a different build:
the rank-popup function is 0x40ABA0 there, 0x40AA90 here). Disassemble with `objdump -D -b binary -m i386 -M intel --adjust-vma=0x400000` (file offset = VA - 0x400000).

**Tooling on refbox** (`refbox-tools/`): `vscpu.sh` restarts the original and walks title -> Password Entry (BBCDTBC typed with explicit Shift_L down/up) -> drum.
Menu order from Arcade: Arcade, Original, Tutorial, Drill, Boss, VS CPU (5x Down), then Return x3 = paper, opponent select, Chapter Select, Return = chapter.
gdb 17 + gdbserver work on the 64-bit WoW64 Wine process (`ptrace_scope` 0, guest memory is plain low addresses). Must `handle SIGSEGV/SIGUSR1/SIGUSR2/SIGALRM nostop noprint pass`
(Wine uses them; passing one on detach killed the game once). `hbreak *0x40AA90` hits correctly, but **resuming from a hit crashes the game** (c0000005, Wine mishandles the
single-step over a hw breakpoint). So: break, dump in `commands`, `detach`, `quit` (`g2.gdb`), one sample per attach. Memory polling via /proc/PID/mem (`watch*.py`) needs no debugger.

**Typing record per slot**: `0x879960 + 0x150*slot` (slot 1 = 0x879AB0), read by the prompt task 0x4B2C80 (task fn of every typing prompt; 0x40AA90 is the rank popup it spawns).
Idle: `+0` = 0x00593078, `+0x44` = 0xB4. While typing: `+0` = pointer to the target word object (string at obj+8, e.g. "BONY HANDS"), `+4..` the word obfuscated,
`+0x44` = 0xB4 + characters typed so far. The record resets when the word is done.
**Key source**: 0x4B3540 (per slot, per frame) chooses the char: flag word `0x836BCC[slot]` bit 8 -> `0x4B4500(buf, slot, 1)` = the CORRECT next char taken from the word (`[obj+8+idx]`);
else game type 5 and `slot == 0xA0FBF0` -> keyboard byte forced 0; else the real key. (CORRECTION in round 4: the CPU does mistype, see below.)
The code that sets bit 8 for the CPU slot is NOT found: all 0x4B29B0 (set bit 8) callers are menu screens (0x4A4B..0x4A56E8), 0x4AD580, the demo auto-typer 0x4B2A30/0x4B2AC0 (5-frame cadence, too fast) and continue/result handlers.
Open: who paces the CPU (likely a timer in a task not yet found; slot-1 record is the observable).

**Measured behaviour, A CITIZEN (D D D E E), chapter 1** (`watch3.py`, 5 ms polling): per word 1.5-7.4 s for 9-18 chars; per-char interval mostly 0.2-0.3 s with occasional 0.5-1.0 s stalls
(= about 3.5 chars/s average, 200 cpm); idle time between words 5.7-9.4 s (mean ~7 s) = the enemy waits to be targeted; first word ~35 s after the chapter starts in this run (21 s in round 2).
No wrong characters ever appear. This is only OBSERVATION. **Decision (user, 2026-11-22): do NOT port a fitted model; the goal is to understand how the original decides.** The pacing logic is still to be found.

## Round 3b (2026-11-22): result of a chapter, captured on refbox with warp 16
Setup: `refbox:~/tod-work/install-warp` (copy of install + the warp exe + `warp=16`, `autotype=1`), `TOD_INSTALL=... vscpu.sh`, `cap.sh` (screenshot every 1.5 s, keeps changed frames), `poke0.py` (autotype off: write 0 to 0xA43004).
- A chapter at warp 16 is over in ~20 s. Sequence: stage (HUD "PERFECT 58 | PERFECT 01") -> end cutscene ("Press the Enter key to skip") -> **straight back to the opponent select. There is NO separate result screen.**
- **The result is a star on the opponent's portrait** (top left of the picture): none before the first win; after a win (autotype on, player 58 vs CPU 1) a star appears; after the next win-less run (autotype off, CPU won) the star stayed;
  at the end of the session it shows a small "1" (`original-opponent-card-after-win.png`) = win counter, only the win added. So 0x4921D9 sets/increments a per-opponent win count; the "win/lose art" of my notes is not a screen.
- Open: where the count is stored (candidates 0xA3C94C[14] / 0xA3C95F[5]), whether winning N times unlocks the next opponent, what a draw does, and the CPU pacing (bit 8 of 0x836BCC[1]):
  a gdb probe `hbreak *0x4B29B0 if slot==1` fired only at the opponent select (caller 0x4A4C70 <- 0x4A5ED3, the confirm), and not during the stage, but the stage may have been over before gdb attached (warp 16) - redo with warp 1 and attach at once.

## Round 4 (2026-11-22): THE CPU AI decoded (opponent-select task = the CPU brain)
Found with `hbreak *0x4B29B0 if slot==1` at warp 1 (g3.gdb, caller 0x4A4C70 <- 0x4A5ED3). The **opponent-select task object stays alive during the stage** and feeds slot 1 through the per-slot
flag word `0x836BCC[slot]` (read by 0x4B3540 / 0x4B32D0): bit 4 = lock-on / next-target key (0x4B2990), bit 8 = type the CORRECT next char (0x4B29B0 -> 0x4B4500 mode 1),
bit 0x80 = a WRONG key (0x4B29D0 -> key byte 0x10). `0x4B29C0` clears the word every frame, so the CPU produces at most one input event per frame.

Per frame task 0x4A5E40: if `[0xA377C8]==1` reset and return; if slot flag 0x20 (0x4B2980) not set: `++obj[0x1324]`, call 0x4A5EA0 (clear flags, `0x4AE410()` = game running? else `obj[0x132C]=0`),
then `call [0x5E8B7C + 4*opp]` with `opp = obj[0x1354]`, `slot = obj[0x135C]` (the CPU's player slot, 1). Table 0x5E8B7C = five handlers, one per opponent:
`0x4A4AE0, 0x4A4C90, 0x4A4E90, 0x4A50C0, 0x4A53B0`, each with its own divider byte `0x5E8B75..79`.

**Skill table** `0x5E8B5C + 5*opp`, five bytes `P0..P4` (opponent 0 = A CITIZEN):
`opp0 = 2 1 1 3 2`, `opp1 = 3 3 3 3 4`, `opp2 = 4 2 3 4 3`, `opp3 = 4 4 5 5 4`, `opp4 = 5 5 5 4 5`. Only **P0, P3, P4** are read by code (xrefs to 0x5E8B5C/5F/60 only); P1, P2 are never read
(the card letters Special key / Decision making have no effect in the code; the card text itself is baked into the screen texture).
- P0 = typing speed, P3 = reflexes (reaction), P4 = accuracy. Accuracy denominator table `0x58CEF7 = {0, 3, 15, 30, 50, 100}` indexed by P4.

**Handler 0 (A CITIZEN), exact logic** (`0x4A4AE0`), `t = 0x496A00(slot)` = slot's current lock-on target (-1 = none):
1. `t == -1` (no target): `c = ++obj[0x132C]`; `limit = 200 / P3`; `c < limit` -> wait (return). In game kind `[0xA0EF88]==5` with `[0xA0FBF4]==2` the wait is `2*limit`.
   Then press bit 4 (lock on), `obj[0x132C] = 0`. (A CITIZEN: 200/3 = 66 frames = 1.1 s.)
2. target locked: `++byte[0x5E8B75]`, only if it is now > 4 go on (so >= 5 frames between two characters; the byte is cleared only after a successful character, so after the first 5 frames EVERY frame is a trial).
   `x = (rand()%5 == 0) ? rand() : [0xA0FDC8]` (global frame counter); trial succeeds when `x % (35 / P0) == 0` (A CITIZEN: 35/2 = 17, so ~1/17 per frame = ~3.5 characters/s at 60 fps, matching the measured cadence).
   On success clear the divider and draw `r = rand()`: `r % acc != 0` -> bit 8 (correct char), else (probability 1/acc, acc = 0x58CEF7[P4]; A CITIZEN: 1/15) a WRONG key: bit 0x80 (in game kind 4 extra conditions via 0x4A4990/0x4A4C41 first).
3. Between words the delay is not in the AI: it is `200/P3` frames to lock on plus the time until an enemy can be locked (~7 s measured in the stage).
Handlers 1-4 (0x4A4C90..) have the same shape (same P0/P3/P4 reads, own divider byte); differences not yet read. Not yet known: which opponents unlock when, the win-count storage, game kinds 2/4 branches.
Probe tooling: `refbox-tools/g3.gdb`. Verified so far: cadence (3.5 chars/s) matches the formula; the 1/15 mistake rate is not yet measured.

## Round 5 (2026-11-22): handlers 1-4 (the five opponents differ in BEHAVIOUR, not just numbers)
Common to all five: same wait-for-target part (`200/P3` frames, doubled for `[0xA0EF88]==5 && [0xA0FBF4]==2`, then bit 4 = lock on), same trial `x % (35/P0) == 0` with `x = 1/5 rand() else [0xA0FDC8]`,
same >4-frame divider byte (`0x5E8B75+opp`), same accuracy draw `rand % 0x58CEF7[P4]`. Flag 0x80 (0x4B29D0) turns into key byte 0x10 in 0x4B3540, i.e. NOT a random wrong letter but the
"other key" (the one the Special key row of the card is about). Flag 0x100 + `[0x5E9818]` (0x4B29F0 slot, target) = "go for that target"; bit 2 (0x4B29A0) = a menu/confirm bit that goes with it. Helper fns:
`0x4A4990(slot)` = the task of the slot's locked prompt, `0x4A49C0(slot)` / `0x4A4A40(slot)` = pick another free prompt (index or -1).
- **H0 A CITIZEN (0x4A4AE0)**: only the above. Error draw -> key 0x10.
- **H1 (0x4A4C90)** adds *special-key mashing* state `[0x83638C]`: the error draw (after checking the locked prompt's owner flag 0x200000) sets state=1 and presses 0x80;
  while in the state, every game frame with `[0xA0FDC8] % 10 == 0` presses 0x80 again and 1 in 20 ends the state. Typing is suspended meanwhile.
- **H2 (0x4A4E90)** adds *target contest*: per trial 1 in 12 compares its own locked target with the human's (`1-slot`); if they differ it takes the human's target (bit 2 + 0x4B29F0).
  Error rate depends on the character about to be typed: letters A-Z and space use the accuracy table; for any other character (digits, punctuation) SPECIAL is raised 13 times in 14 and the character is typed only 1 in 14 (corrected in VSCPU-SPEC.md 4.5).
- **H3 (0x4A50C0)** adds a *panic/burst state* `[0x836394]` (set 1 in 5 when the word's counter `[prompt+0x9E] < 0x1E`): while set the success trial is `x % 6 == 0` (~10 chars/s) and the divider is 5; target contest 1 in 7
  incl. choosing another prompt via 0x4A49C0; sloppy tail: once the typed count `[prompt+0x99] > 10`, 1 in 5 trials gives up (1 in 13) or errs with p = 1/4 instead of the accuracy table.
- **H4 (0x4A53B0)** like H3 with burst state `[0x836398]` (set when typed count > 10, 1 in 5): trial `(x & 3) == 0` (~15 chars/s), plus contest logic that also compares progress counts (`human typed - own typed > 5` -> retarget via 0x4A4A40).
Confidence: H0-H2 read line by line; H3/H4 read structurally (my filtered dump dropped some pushed arguments, re-read before porting). P1/P2 of the skill table are never read by any handler.
Still open: unlock rule + win-count storage, the exact meaning of `[prompt+0x99]`/`+0x9E`, game-kind 2/4 branches.

## Round 6 (2026-11-22): win bookkeeping, stars, unlock rule (decoded from the exe, bit 0 verified live)
- **Round wins**: `0x484BB0(slot)` (called from the type-5 result code 0x4921F2 as `0x484BB0(player_score_not_greater ? 1 : 0)`; a draw returns without calling it) increments the word `0xA12746 + 0x208*slot`
  (capped by `[0xA0F6C0]`; at the cap it gives +300 points instead, category 0x96). These words are per-stage wins: observed 3:3 -> 4:3 after a won chapter 1.
- **Chapter cleared** (opponent-select task, state at 0x4A57C5): `0x83639C` = CPU slot (1), `0x8363A0` = opponent index, `0xA3CB4C` = chapter number. If the CPU slot's wins are STRICTLY LESS than the human's
  (`0xA1294E - slot*0x208` is the other slot's word), set bit `(chapter-1)` in the byte `0xA3C95F[opponent]` (if not yet set) and call `0x403140` (save). Loss or draw: nothing is recorded.
  Live: `A3C95F[0] = 0x01` after winning chapter 1 against A CITIZEN, still `0x01` after restarting the game (saved); `A3C95F[5] = 0x09` belongs to another mode (not read by this screen).
- **Stars**: 0x4A6290 draws one star icon (sprite `0xF24 + chapter bit`, x = 0x92 + 0x19*i) per set bit of the selected opponent's byte, bits 0..4 (chapter 6 is locked, so no star slot for it); the number inside is the chapter number.
  The original "1" on the portrait = chapter 1 cleared, not a win counter (earlier note corrected).
- **Unlock rule** (0x4A58BA): `unlocked = 1 + number of opponents i in 0..3 whose byte has >= 3 of its 6 low bits set` (stored in `[select+0x1370]`). So opponent k+1 opens after clearing 3 different chapters against opponent k;
  `unlocked > 4` selects the other arrow/text variants (0xF0A vs 0xF09).
- `0xA3C94C[14]` (read at 0x4A0DD7/0x4A0F16...) is not part of the VS CPU screens (other menu, not traced).
Open: what the 5th opponent needs (the loop is over i < 4 only), `0xA0F6C0` value, and what `[prompt+0x99]/0x9E` mean for H3/H4; special-key effect (key byte 0x10) in play.

## Round 7 (2026-11-22): open items closed (and one naming error fixed)
- **CORRECTION: the words at `0xA12746 + 0x208*slot` are LIVES, not "round wins"** (Round 6 text above). Evidence: stage init 0x4A4600 sets them to 4, the damage code decrements them (0x48483E),
  the task 0x4A5E40 forces both to 3 every frame while the VS CPU stage runs (= the paper's "unlimited lives"), and the cap `[0xA0F6C0] = 5` is written once in 0x44E69C (max lives).
  `0x484BB0(slot)` therefore gives the WINNER of the score compare one extra life (3 -> 4, capped at 5; at the cap +300 points instead). The chapter-cleared test of 0x4A57C5 is then
  "CPU lives < human lives" = exactly one extra life for the human, so a **draw (no extra life for anybody) and a loss record nothing**. Rule otherwise as in Round 6.
- **5th opponent**: no extra rule. `unlocked = 1 + #(i in 0..3 with >= 3 chapter bits)`, so opponent 5 (index 4) opens when opponents 1-4 each have >= 3 chapters cleared; nothing unlocks after it.
- **Prompt fields** (from 0x40AA90 / handlers): `+0x54` string pointer (copied to `+0x58..`), `+0x98` byte = word length, `+0x99` byte = characters typed so far (index into the string at `+0x58`),
  `+0x9E` word = par time in frames of the word, `+0xA0 + 2*slot` word = elapsed frames of that slot (grade = elapsed / par, see Round 2). So H3's "word counter < 0x1E" means a short word (par < 30 frames),
  and "typed > 10" is the typed-character count; both descriptions in Round 5 stand with this wording.
- **Key byte 0x10 (flag 0x80)** in 0x4B3540 (stage, `[0xA39BD8] != 5`): clears the per-slot counter `0x836B98[slot]`; if the player has state bit 0x200000 it runs the special action (0x40A330 + 0x4B40B0);
  otherwise it sets bit 2 (slot 0) / 4 (slot 1) in the locked prompt's `+0x4C`, sets the slot's byte `0xA1288E + 0x208*slot = 1`, plays sound 0x5517A9 / 0x5617A9 and counts toward `+0x178` when state bit 0x400000.
  Live: it leaves slot 1's typing record untouched (progress never drops), so it costs the CPU time only, no characters.
- **Measured (refbox, warp 1, 150 s, autotype off, poll of the slot-1 flag word 0x836BD0)**: rising edges bit 4 (lock-on) 16, bit 8 (correct char) 71 seen of 110 typed (the flag only lives a fraction of a frame, so ~35% are missed),
  bit 0x80 (special key) 7. 7 / (71 + 7) = 9% against the expected 1/15 = 6.7%: consistent within sampling error, not a precise measurement.
- Not verified live: a second chapter bit (the Chapter Select countdown starts the chapter before a key press lands from the opponent select; do it right after the cutscene with the select timer in view).
  Handlers 3/4 were re-checked only for their slot arguments; their behaviour list in Round 5 stands.
