# VS CPU mode of The Typing of the Dead (original) - port specification

Status 2026-11-22 (session s90). This document is the single, corrected source for porting VS CPU mode. `VSCPU.md` in the same directory is the chronological
working log (rounds 1-7); where the two disagree, **this document wins** (the log contains superseded statements, listed in section 12).

Everything below was decoded from `Todus.exe` and checked on the running original under Wine unless marked **[static only]** (read from the disassembly, not
observed) or **[unverified]**.

## 0. Read this first

- **Which exe the addresses belong to.** All addresses are for the exe that refbox runs: `refbox:~/tod-work/install/Todus.exe` (copy: `~/s90-work/refbox-exe/Todus.exe`,
  2,076,672 bytes). `~/tod-en-src/Todus.exe` is a different build (e.g. the rank popup function is at 0x40ABA0 there, 0x40AA90 here). Do not mix them.
  Disassemble with `objdump -D -b binary -m i386 -M intel --adjust-vma=0x400000 --start-address=A --stop-address=B Todus.exe` (file offset = VA - 0x400000).
- Addresses are guest virtual addresses; the process is 32-bit code in a WoW64 Wine process, so `/proc/PID/mem` reads of these addresses work directly.
- Terminology: `slot` = player slot (0 = human, 1 = CPU in VS CPU mode). `opp` = opponent index 0..4 (0 = "A CITIZEN").
- Game-type word `[0xA3CAE0]` = 5 in VS CPU mode (it is the drum cursor index stored on Return, 0x49858D).

## 1. Player-facing flow

1. **Unlock**: password entry (title menu, 2 x Up from Arcade). Passwords `BBCDTBC`, `DOAKSIM`, `STKZJGH` give the VS CPU entry (see `../password/PASSWORDS.md`). The drum then shows
   "VS CPU mode" between "Boss mode" and "Rankings". Drum order from Arcade: Arcade, Original, Tutorial, Drill, Boss, VS CPU, Rankings, Options.
2. **ATTENTION paper** (`original-attention-paper.png`): "competes against a computer character for the best general score; 1. one player mode, 2. final chapter cannot be selected,
   3. unlimited lives but -100 points for any damage taken". Return skips.
3. **Opponent select** ("VS CPU MODE", film strip, `original-opponent-card.png`, `original-opponent-card-after-win.png`): portrait, name label, arrows, locked neighbours stamped
   "CAN'T PLAY", a paper card with name, level, age/blurb and five grade letters. A CITIZEN: "Beginner", "61 years old. Can't touch-type, but tries as hard as he can.",
   Typing speed D, Special key D, Decision making D, Reflexes E, Accuracy E. The card text is baked into the screen texture (`scr_tod_vscpu*.bin`); the grades are **not**
   computed from the skill table (section 5). One star icon per cleared chapter appears at the top left of the portrait (section 8).
4. **Chapter Select**: the normal screen with a countdown number (starts the chapter by itself when it runs out); chapter 6 is "CAN'T PLAY".
5. **The chapter** runs as in Arcade, one player on screen; the HUD shows two `PERFECT nn` counters (left = human, right = CPU). The CPU is a second player slot (section 3).
6. **After the chapter**: end-of-chapter cutscene ("Press the Enter key to skip"), then **straight back to the opponent select**. There is no separate result screen.
   Stars, the unlock state and the save happen silently (section 8).

## 2. Entry points and per-frame tasks (VAs)

| What | VA |
|---|---|
| type-5 sites (`cmp [0xA3CAE0],5`) | 0x451812 (dispatch table 0x451870, type 5 pushes the intro/paper screen: 0x496580), 0x4784AE, 0x479873, 0x487408 (actor creation), 0x4848FB (damage), 0x487E8E, 0x4921D9 (result), 0x4963A0, 0x496435, 0x4964E7, 0x4B35E5 |
| opponent-select object per-frame task (**the CPU brain**) | 0x4A5E40 |
| confirm of an opponent (sets the CPU slot / actor ids) | 0x4A5EE0 |
| clear flag word + "is the game running" test | 0x4A5EA0 (calls 0x4B29C0, 0x4AE410) |
| handler table (one handler per opponent) | 0x5E8B7C = `0x4A4AE0, 0x4A4C90, 0x4A4E90, 0x4A50C0, 0x4A53B0` |
| skill table | 0x5E8B5C + 5*opp |
| accuracy denominators | 0x58CEF7 = `{0, 3, 15, 30, 50, 100}` (bytes) |
| model/texture ids per opponent | 0x58CED0 + 8*opp: dword model, dword texture: opp0 (0x34, 0xBF), opp1 (0x3B, 0xC6), opp2 (0x07, 0x92), opp3 (0x3C, 0xC7), opp4 (0x3F, 0xCA) |
| typing prompt task (per prompt, per frame) | 0x4B2C80 |
| per-slot key source | 0x4B3540 (`0x4B3440` is a different helper), char fetch 0x4B4500 |
| flag-word accessors | 0x4B2950/80 (flag 0x20), 0x4B2990 (bit 4), 0x4B29A0 (bit 2), 0x4B29B0 (bit 8), 0x4B29C0 (clear all), 0x4B29D0 (flag 0x80), 0x4B29F0 (flag 0x100 + target) |
| rank popup task (scoring of a finished prompt) | 0x40AA90 (task table entry at 0x596A78) |
| score add `0x484D50(slot, points, category)` | 0x484D50 |
| result of the score compare | 0x4921D9 -> 0x484BB0 |
| chapter-cleared bookkeeping | 0x4A57C5 (state of the opponent-select object) |
| star drawing | 0x4A6290 |
| unlock count | 0x4A58BA |
| save | 0x403140 |

## 3. The CPU is an ordinary second player slot

- `[0xA0FBF0] = 1` = CPU slot; `[0xA0FBE0] = slot + 0x39`, `[0xA0FBE4] = slot + 0xC4` (actor type ids), `[0xA0FBE8]/[0xA0FBEC]` = model/texture ids of the chosen opponent (table above).
  When a stage actor of type `[0xA0FBE0]` is created (0x4784AE / 0x479873 / 0x487408, only in game type 5) its model is replaced by `[0xA0FBE8]` so the CPU opponent appears as that character.
- Both slots are normal player tasks with the normal per-slot score struct `0xA12740 + 0x208*slot` (score dword at `+0x148`; per-category words at `+0x12A..`, counters at `+0x136..`, **lives word at `+0x06`** = 0xA12746 + 0x208*slot).
- The CPU's **keyboard byte is forced to 0** (0x4B2D32 and 0x4B35F0); its input comes only from the flag word `0x836BCC[slot]` (0x836BD0 for slot 1), written by the opponent-select task each frame (section 4).
- The CPU scores through the **normal kill path**: a finished prompt spawns the rank popup task 0x40AA90 which grades it and adds points via 0x484D50 (rank popup "RANK x" over the enemy). Grade 0..4 from `elapsed/par`
  (elapsed `prompt+0xA0+2*slot`, par `prompt+0x9E`), base points from 0x484DC0 (par<=20 -> 10, <=30 -> 12, <=50 -> 15, <=70 -> 17, <=100 -> 20, <=120 -> 25, else 35), speed bonus from the table at 0x5B86FF [grade+1] (observed 15/10/5).
  Nothing about scoring is CPU-specific, so a port that already has 2-player scoring reuses it.
- **Damage** (0x4848FB): in type 5 `0x484D50(player, -100, 0)` = -100 points per damage. **Unlimited lives**: the per-frame task forces both lives words to 3 every frame (after the handler call, 0x4A5E82-0x4A5E90).

### 3.1 Type-5 scoring in the port (s92, ported + checked live)
Port reproduces the original: only word points and damage change the score (`AddScore` is gated by `vsCpuScoreOpen`; the shooter-engine kill scores 0x50/0x78/streak/400 never apply). Word = `base(par)` (category 0) + rank bonus 35/20/15/10/5 (0x5B86FF[grade+1]); damage = `-min(100, base points earned so far)` because 0x484D50 caps a negative amount by the category-0 sum (bonus points are never taken back). Port kills now read +45, +45, +25, +20, +20, +15, +22, +27 against the original's +45, +30, +30, +25, +20, +17, ...
Chapter end (`VsCpuChapterEnd`, once, at the result actor / StageEnd): higher score wins one life (cap 5; at the cap +300 points), tie nothing; `World::VsCpuOutcome()` 1 human / 2 CPU / 3 tie. Live: human 1100 vs CPU 407 -> human won, lives 4/3. Boundary note: the original grades with `ratio < limit`, the port's shared rule with `<=` (only differs on an exact tie of the float ratio).
Open: the compared words 0x879CEC/EE were taken as the two player scores; the original's chapter-cleared check (lives[cpu] < lives[human]) and the save are not ported yet.

## 4. The CPU brain (per-frame task 0x4A5E40)

Object fields (the opponent-select object, `obj`): `+0x135C` = CPU slot (1), `+0x1354` = opponent index, `+0x132C` = idle/wait counter (frames), `+0x1324` = frame counter, `+0x1370` = number of unlocked opponents.

Per frame:
```
if [0xA377C8] == 1:  obj[0x132C] = 0; return                  # paused/transition
if not slotFlag20(slot):                                        # 0x4B2980
    ++obj[0x1324]
    clear flagword[slot]                                        # 0x4B29C0, so at most ONE input event per frame
    if not gameRunning():  obj[0x132C] = 0; return              # 0x4AE410, meaning not identified (see 11)
    handler[opp](obj)                                           # table 0x5E8B7C
    lives[0] = lives[1] = 3                                     # unlimited lives
```
Input events a handler can raise for `slot` (consumed the same frame by 0x4B3540, `flag = 0x836BCC[slot]`):

| event | accessor | effect |
|---|---|---|
| LOCK | bit 4 (0x4B2990) | the "next target" key: lock onto the next enemy prompt |
| CHAR | bit 8 (0x4B29B0) | type the **correct** next character of the locked word (0x4B4500 mode 1 takes `word[typed]`) |
| SPECIAL | flag 0x80 (0x4B29D0) | key byte 0x10 = the Special key (section 7) |
| RETARGET | bit 2 (0x4B29A0) + flag 0x100 and `[0x5E9818] = target index` (0x4B29F0) | switch the slot's lock-on to that prompt index |

Helpers (all take a slot or work on the prompt list at 0xA39600..0xA39638, 14 entries of 4 bytes):
- `target(slot)` = 0x496A00: lock-on target index, -1 = none.
- `lockedPrompt(slot)` = 0x4A4990: prompt object of the locked target, or 0 (and raises bit 2 for the slot when there is no task).
- `singleLetterPrompt(slot)` = 0x4A49C0: first live prompt whose `+0x98` (length) == 1 and whose float `+0x48` is >= the constant at 0x4DD168 (it also copies that prompt's text into the slot's record); index or -1.
- `freePrompt(slot)` = 0x4A4A40: first live prompt that has text, no player bits in `+0x4C & 0xF0` and whose task flags `+0x194 & 0x810400` are 0; index or -1.
- `rand()` = 0x4C48C0 (CRT-style, non-negative), `frame` = `[0xA0FDC8]` (global frame counter), `mode` = word `[0xA0EF88]`, `kind` = word `[0xA0FBF4]`.
  **Corrected s95 (2026-11-22, polled `0xA0EF88/0xA12728/0x879C08/0xA0FBF4` through a whole Arcade run, warp 4):** `mode` is the **0-based chapter index** (the earlier "0 the whole chapter" was chapter 1 only). `kind` = the event scene id of the chapter (ch5: 0 1 2 3 4 5 7). `[0xA12728]` is a script flag (typing difficulty override via 0x4B4040) that is 1 in set-piece scenes: ch1 kind 0xE (boss), **ch3 kind 0xB from +388 frames of the scene to its end (7431 frames)**, **ch5 kind 1 from +426 (to +4791), kind 3 from +56 (to +2584), kind 7 from +583 (to the chapter end)**; ch2/ch4 never matter. `[0x879C08]` (set by the scene's first camera step at 0x403646, cleared at 0x406E31) is 1 in ch3 kind 0xB for frames 0..2956, so the **doubled WAIT (`mode == 2`) applies only for frames 388..2956 of the ch3 boss scene (2568 frames)**; in ch5 `0x879C08` stays 0. Chapter 6 (`mode == 5`, kind 2) cannot be played. The only other mode branch is handler 0's `mode == 4 && [0xA12728] != 0` special check (4.3). The port implements all of this in `typing_vscpu_brain.cpp` (`chapterMode / scriptTyping / sceneHold`) and `typing_vscpu_driver.cpp` (`SceneFlags`; ch5 by the port's scene numbers, which equal `kind`; ch3 anchored on the boss health bar because the port's ch3 scene numbers differ).

### 4.1 Skill table (`0x5E8B5C + 5*opp`, bytes P0..P4)

| opp | P0 | P1 | P2 | P3 | P4 |
|---|---|---|---|---|---|
| 0 A CITIZEN | 2 | 1 | 1 | 3 | 2 |
| 1 | 3 | 3 | 3 | 3 | 4 |
| 2 | 4 | 2 | 3 | 4 | 3 |
| 3 | 4 | 4 | 5 | 5 | 4 |
| 4 | 5 | 5 | 5 | 4 | 5 |

Only **P0** (typing speed), **P3** (reflexes) and **P4** (accuracy) are ever read. P1 and P2 are dead data (the card letters "Special key" and "Decision making" have no code behind them).

### 4.2 Parts shared by all five handlers

```
WAIT (no locked target, target(slot) == -1):
    c = ++obj[0x132C]; limit = 200 / P3
    if c < limit: return                                  # (H3/H4: also clear their burst state here)
    double = (mode == 2 && [0xA12728] != 0 && [0x879C08] != 0) || (mode == 5 && kind == 2)
    if double and c < 2*limit: return
    raise LOCK; obj[0x132C] = 0                           # (H1: also state1 = 0)
TRIAL (locked target):
    D = ++byte[0x5E8B75 + opp]                            # per-handler divider byte
    if D <= 4: obj[0x132C] = 0; return                    # >= 5 frames between two characters; D is cleared only after a success,
                                                          # so after the first 5 frames EVERY frame is a trial
    x = (rand() % 5 == 0) ? rand() : frame
    q = 35 / P0
    if x % q != 0: obj[0x132C] = 0; return                # failed trial, try again next frame
    D = 0
    ... handler specific part decides CHAR or SPECIAL ...
```
Measured for A CITIZEN: P0 = 2 -> q = 17 -> one success per ~17 frames = ~3.5 characters/s at 60 fps (matches the measured cadence, per-char interval mostly 0.2-0.3 s with occasional stalls).
Between two words the pause (~7 s measured) is **not** in the AI: it is `200/P3` frames (3 -> 66 frames) plus the time until an enemy prompt can be locked.

`accErr(opp) = rand() % table58CEF7[P4] == 0`  (probability 1/3, 1/15, 1/30, 1/50, 1/100 for P4 = 1..5; P4 = 0 would divide by zero and never occurs).

### 4.3 Handler 0 - A CITIZEN (0x4A4AE0)  [read line by line]
After the shared TRIAL success: `if accErr: raise SPECIAL else raise CHAR`. (For `mode == 4 && [0xA12728] != 0`, i.e. the chapter 5 set-piece scenes, the SPECIAL branch first checks `lockedPrompt` (none: return without resetting the idle counter) and its owner's flag 0x200000 (clear: idle = 0, no key) and then presses with 1/13 chance. The port never sets the owner flag, so A CITIZEN presses no SPECIAL in those scenes.)
Done: `obj[0x132C] = 0`.

### 4.4 Handler 1 (0x4A4C90)  [read line by line]
State byte `S1 = [0x83638C]`. LOCK clears `S1`.
```
locked:
  if S1 == 1:                                  # special-key mashing
      if frame % 10 != 0: obj[0x132C]=0; return
      raise SPECIAL
      if rand() % 20 == 0: S1 = 0
      obj[0x132C]=0; return
  TRIAL as above; on success:
      if not accErr: raise CHAR; return
      T = lockedPrompt(slot); if T == 0: return
      owner = T[+0x20] (player struct)
      if owner[+0x194] & 0x200000 == 0:  S1 = 1; raise SPECIAL; obj[0x132C]=0; return      # start mashing
      else: if rand() % 13 != 0: obj[0x132C]=0; return;  else: S1 = 0; raise SPECIAL; obj[0x132C]=0; return
```
(bit 0x200000 of the owner's flags: meaning not identified; it is the same flag that makes 0x4B3540 run the special action instead of just marking the prompt.)

### 4.5 Handler 2 (0x4A4E90)  [read line by line; **corrects Round 5**]
Idle part as in the shared WAIT (with a small variant for `mode == 2`: LOCK immediately at `limit` when `[0xA12728] == 0`). TRIAL success then:
```
T = lockedPrompt(slot); if T == 0: return
D = 0; copy T's text into the slot's record (0x401CE0, to 0x879960 + 0x150*slot)
other = 1 - slot
if target(other) != -1 and rand() % 12 == 0:
    if target(slot) != target(other): raise RETARGET to target(other); obj[0x132C]=0; return     # steal the human's target
c = T[+0x58 + T[+0x99]]                       # the character to type next
if c is not 'A'..'Z' and c != ' ':            # digits, punctuation
    special = (rand() % 14 != 0)              # i.e. only a 1/14 chance to actually type it; otherwise SPECIAL
else:
    special = accErr
raise special ? SPECIAL : CHAR; obj[0x132C]=0
```
Note the direction for non-letters: `neg edx / sbb edx,edx / neg edx` yields `rem != 0` -> **SPECIAL 13 times out of 14**, CHAR 1 of 14. (Round 5 said "errs 1 in 14", which was backwards.)

### 4.6 Handler 3 (0x4A50C0)  [structure read, details marked]
State `S3 = [0x836394]` (burst). Cleared while waiting (counter < limit).
```
locked:
  if S3 == 1:                       # burst: ~10 chars/s
      x = (rand()%5==0) ? rand() : frame;  trial = (x % 6 == 0);  divider forced past 4 (al = 5)
  else:  normal trial (x % (35/P0) == 0)
  if ++D <= 4 or not trial: obj[0x132C]=0; return
  T = lockedPrompt(slot); if T == 0: return;  D = 0
  i = singleLetterPrompt(slot); if i != -1: RETARGET to i; obj[0x132C]=0; return                   # prefer 1-letter prompts
  if target(other) != -1 and rand() % 7 == 0 and target(slot) != target(other): RETARGET to target(other); return
  copy text; if T[+0x9E] < 0x1E (par < 30 frames, a short word) and rand() % 5 == 0: S3 = 1      # panic
  if T[+0x99] > 10 (typed > 10) and rand() % 5 == 0:
        if rand() % 13 == 0: return                                    # gives up this frame
        err = (rand() % 4 == 0)                                        # sloppy tail, 1/4
  else: err = accErr
  raise err ? SPECIAL : CHAR; obj[0x132C]=0
```
### 4.7 Handler 4 (0x4A53B0)  [structure read; contest part lowest confidence]
State `S4 = [0x836398]` (burst), cleared while waiting.
```
locked:
  if S4 == 1:                       # burst: ~15 chars/s
      x = (rand()%5==0) ? rand() : frame;  trial = ((x & 3) == 0);  divider forced past 4
  else: normal trial
  ... same gating ..., T = lockedPrompt(slot) (0 -> return), D = 0
  i = singleLetterPrompt(slot); if i != -1: RETARGET to i; return
  if target(other) != -1:
      H = lockedPrompt(other); (0 -> return)   # human's prompt; hn = H[+0x99] typed count, own typed count = T[+0x99]
      if target(slot) != target(other):
          if hn < 3: RETARGET to target(other); return            # steal while the human has typed < 3 chars
      elif hn > own and hn - own > 5:                              # SAME target only (re-read 2026-11-22)
          j = freePrompt(slot); if j != -1: RETARGET to j; return
  copy own text; if T[+0x99] > 10 and rand() % 5 == 0: S4 = 1
  err = accErr; raise err ? SPECIAL : CHAR
```
Re-read from the unfiltered disassembly in s92: H3 and H4 now match the exe (port: `src/game/typing_vscpu_brain.cpp`).

### 4.8 How LOCK picks a word (decoded s92, exe 0x4B2C80 / 0x4B32D0)
There is **no search in the brain**: the LOCK flag bit 4 is consumed by the prompt tasks themselves.
- Every prompt object runs `0x4B2C80` each frame. After its visibility gate (0x4B2DBD-0x4B2E18: actor flags 0x400000/0x8000/0x400 clear and alive, or 0x200 set; word length `+0x98` != 0; flag 0x10000 clear) it loops over the slots, **slot 1 then slot 0**, and for each slot whose player state is 5 and which has **no target** (`0x496A00(slot) == -1`) it calls `0x4B32D0(prompt, slot)`.
- `0x4B32D0` with LOCK set (bit 4): fails if the owner actor has flag `0x800000` (`+0x194`), otherwise takes `0x4B4500(record, slot, 1)` (the correct char), and if that is a printable key (`& 0xE0`): `0x4969F0(prompt+0x3C, slot)` = **the slot's target becomes this prompt**, the slot's elapsed-time word `prompt[+0xA0+2*slot]` resets to 0, the owner bit (2 for slot 0, 4 for slot 1) is cleared in `prompt+0x4C`, the text is copied into the slot's record, and **bit 8 (CHAR) is raised in the same frame**, then bit 4 is cleared so no later prompt can take it. Returns 1.
- So **the first prompt in task execution order that passes the gate takes the LOCK**, and the locking frame already types the word's first character (like a human's first key). Nothing prefers near/far, short/long or unheld words. The original does **not** skip a word the other slot already holds (both can type one word; first to finish scores).
- RETARGET (bit 2 + flag 0x100 + index at `[0x5E9818]`, via 0x4B29A0/0x4B29F0): 0x4B2D3F-0x4B2D9D clears the slot's current target (the same reset as ESC), then the prompt whose index (`+0x3C`) equals `[0x5E9818]` sets LOCK for the slot (0x4B2F32-0x4B2F53) and goes through the same `0x4B32D0` path: lock + first character at once.
Port: `vscpu::Driver::firstLockable` (first live, lockable word in the port's task-ordered prompt list); the port keeps one holder per word, so words the human holds are skipped (deviation). Retarget also types the first character.

## 5. Opponent roster and what is verified
Only opponent 0 (A CITIZEN) was ever playable on the test copy (the other four stay "CAN'T PLAY" until unlocked). The handlers 1-4 and their skill rows were never run live; their behaviour is from the disassembly.
Card texts/grades for opponents 1-4 are in the baked screen textures and have not been looked at.

## 6. Verified numbers for A CITIZEN (live, refbox)
- Typing: ~3.5 chars/s; per-char interval 0.05-1.0 s, mostly 0.2-0.3 s (200 cpm). Word times 1.5-7.4 s for 9-18 characters.
- Between words 5.7-9.4 s (mean ~7 s); first word 21-35 s after the chapter starts.
- 150 s poll of the slot-1 flag word (autotype off, warp 1): LOCK 16, CHAR 71 (of ~110 typed; the flag only lives a fraction of a frame so ~1/3 are missed), SPECIAL 7 = 9% against the expected 6.7% (1/15): consistent, small sample.
- Score events (round 2): CPU kills at 21.1, 23.1, 26.5, 37.4, 40.2, 44.7, 53.1, 58.5 s into the chapter, 15-25 points each (base 12 + bonus), mostly the slowest grades.

### 6.1 Original vs port comparison (s92, 2026-11-22, A CITIZEN, chapter 1, human idle)
Original on refbox (warp 1, `refbox-tools/watch6.py` polling prompt count + both scores every 20 ms), reference point = gameplay start (the `0xA377C8` word turns 2, prompts appear):
- Gameplay start -> first CPU kill 1.3 s, then 2.8 s, 4.5 s (+45, +30, +30 points: the first three are the two-letter words).
- Over ~190 s the CPU score changed 36 times in one run (30 in another): kill-to-kill gaps 0.3-20 s, mean ~4.8 s; bursts of ~1 s gaps (short words) and gaps of 8-20 s (nothing lockable). Damage events (-100 / -54) are among them.
- Per-kill points 10-27, occasional 45 (first words), i.e. base 10-25 + bonus - **a different scale from the port's Arcade points (~245-337 per word)**.
Port (`--vscpu 1 --arcade 1`, `HOTD2_VSCPU_TRACE=1`), reference = first frame the CPU may act: kills at 1.3 s, 2.5 s, 3.9 s, 12.4, 14.4, 16.4, 24.3, 29.0, 31.4, 48.4 s: first three within 0.6 s of the original's 1.3 / 2.8 / 4.5; mean gap ~5.2 s. **The timing matches; the lock rule of 4.8 reproduces the original's first kills.**
**(Resolved in s92, see 3.1.)** Gap found: VS CPU (game type 5) scores with the original's own rule (spec section 3: base 0x484DC0 + bonus table, 10-25 per word, -100 per damage) while the port's Arcade scoring gives ~250 per word, so the -100 damage penalty and the score compare are off by ~10x until type-5 scoring is ported.

## 7. The SPECIAL key (key byte 0x10)
0x4B3540: flag 0x80 turns the key byte into 0x10. In a stage (`[0xA39BD8] != 5`): clears `0x836B98[slot]`; if the slot's player state has bit 0x200000 it runs the special action (0x40A330 + 0x4B40B0); otherwise it sets bit 2 (slot 0) / bit 4 (slot 1) in the locked prompt's `+0x4C`,
sets the byte `0xA1288E + 0x208*slot` to 1, plays sound 0x5517A9 (slot 0) / 0x5617A9 (slot 1) and, if the state has bit 0x400000, increments the word `0xA128B8 + 0x208*slot`.
Live: it **never changes the typing record** (progress does not drop), so for the CPU a SPECIAL costs one trial and nothing else. **Bit 0x200000 identified (s106, static, Ghidra):** the owner's `+0x194` comes from the per-event-type flag table at `0x5A1848` (ctor `0x41FF00`: `table[type] | 0x30000000`, only in game types 5/6/9, so VS CPU included). Exactly one type has the bit: **0x32 = `0x04204004`** (VS value `0x34204004`), which in stage 5 is the Magician boss (ctor `0x47F5F0`). No code ever ORs it in (`or`-immediate scan of the whole exe; all other `+0x194` immediates lack it) and its only readers are the key handler `0x4B3540` and handlers H0/H1 (`0x4A4C35`, `0x4A4E0D`). So a prompt owner can have it only on the Magician (chapter 5); in chapters 1-4 it is always clear, which is why H1's mashing branch was right there. The special action it selects (`0x40A330`: spawns `0x70`-byte debris tasks, count `[obj+0xA4]`; then `0x4B40B0`: clears prompts via `0x4B3F60`, owner `+0x34 |= 0x100`) is the Magician's accuracy-challenge reset, matching the port's `target.flags & 0x200000` discard in `typing_mode.cpp`. The port now passes the flag to the brain (`PromptView::ownerSpecial` <- `TypingPrompt::ownerFlags`).

**What the CPU's SPECIAL is (s106):** key byte 0x10 is the original's *mistake* byte (the brain's "error" press, `accErr ? SPECIAL : CHAR`). `0x4B3540` handles it by owner: flag clear = mark the prompt (`+0x4C` bit 2/4), error byte `0xA1288E[slot] = 1`, sound; flag set (Magician) = `0x40A330` debris + `0x4B40B0` = `0x4B3F60` (every prompt task with a word released from both slots' targets and its word cleared via `0x4B3F10`, both slots' typing records `0x879960/0x879AB0` cleared) + owner `+0x34 |= 0x100` + `[0x5E9534] = slot`. That is exactly what the port already does for a human mistype on the Magician (`typing_mode.cpp` discards the active words, `TypingBoss5Mistype` sets `flags34 |= 0x100` and the mistyping player). So the CPU's SPECIAL is emitted as a wrong character (`'#'`, `'~'` if `#` is expected) and takes the human mistype path.

**Unflagged SPECIAL (s106, settled):** the same byte is what a *human's* wrong key produces, so nothing extra needs modelling. Its effects: `0x836B98[slot] = 0` = the slot's PERFECT counter (only reader: HUD `0x4AD750`, which blinks 80 frames on a reset and plays `0x3616A9` on a change); the locked prompt gets `+0x4C` bit 2 (slot 0) / 4 (slot 1), which `0x4B3D90` reads on completion: a marked word does not increment the counter (and clears it again); error byte `0xA1288E[slot] = 1` (read only by `0x4AACE0` for the local player `[0xA378C0]`: prompt wobble `+0x1344 = 0x10`); mistake sound `0x5517A9` / `0x5617A9`; never the typing record, so the word's speed grade and points are untouched. The port's mistype does the same: `perfect_.mistype()` resets the streak, `hadMistake` stops the completion counting as perfect, points come from `selectedFrames` only. The only difference is port-side bookkeeping for the CPU controller (errors / accuracy stats), which VS CPU never shows.

## 8. Chapter result, stars, unlock, save
- **Lives words** `0xA12746 + 0x208*slot`: stage init sets 4 (0x4A4600); damage decrements them (0x48483E); the CPU task forces both to 3 each frame in the stage (unlimited lives); **cap `[0xA0F6C0] = 5`** (written once at 0x44E69C).
- **Result** (0x4921D9, game type 5): compare the two scores `0x879CEC` (human, word) and `0x879CEE` (CPU, word). Equal -> nothing. Human higher -> `0x484BB0(0)`, CPU higher -> `0x484BB0(1)`:
  the winner's lives word is incremented (if below the cap; at the cap the winner gets +300 points, category 0x96 instead). The result texts of 0x4921D9 belong to the 2P screen, not to VS CPU.
- **Chapter cleared** (0x4A57C5, once, when the opponent-select object resumes after the stage): `slot = [0x83639C]` (CPU slot), `opp = [0x8363A0]`, `chapter = [0xA3CB4C]` (1-based).
  If `lives[slot] < lives[other]` (so only if the human won: strictly more lives, i.e. the winner's extra life) then `byte[0xA3C95F + opp] |= 1 << (chapter - 1)` and, if the bit was new, call the save routine 0x403140.
  Draw and loss record nothing.
- **Stars** (0x4A6290): for chapter bits 0..4 of the selected opponent's byte, draw one star sprite (id `0xF24 + bit`, x = 0x92 + 0x19*bit, y fixed) with the chapter number inside; chapter 6 has no star slot (it cannot be played).
- **Unlock** (0x4A58BA): `unlocked = 1 + #{ i in 0..3 : popcount(byte[0xA3C95F + i] & 0x3F) >= 3 }` stored in `obj[0x1370]`. So opponent k+1 opens after 3 different chapters are cleared against opponent k; opponent 5 (index 4) opens when opponents 1-4 all have >= 3. `unlocked > 4` selects the "all open" arrow/text variant (0xF0A instead of 0xF09). Nothing opens beyond opponent 5.
- **Persistence**: live check: `0xA3C95F[0] = 0x01` after winning chapter 1, unchanged after a full game restart (it is in the save). `0xA3C95F[5] = 0x09` belongs to some other mode (not read by this screen). `0xA3C94C[14]` (read at 0x4A0DD7, 0x4A0F16...) is not part of the VS CPU screens.
- **[unverified live]** setting a second chapter bit (needs a win in chapter 2; the Chapter Select countdown starts the chapter before a key press from the opponent select lands).

## 9. Suggested port order
1. Save data + unlock logic: 5 bytes (one chapter bitmask per opponent, 6 low bits), the stars, `unlocked` count, the rule "set bit only if the human finished with strictly more lives".
2. Flow screens: drum entry + ATTENTION paper (reuse the s89 Password Entry paper card), opponent select (film strip, arrows, card, stars, "CAN'T PLAY" stamps), Chapter Select with chapter 6 locked, return to the opponent select after the end cutscene.
3. Stage rules for type 5: second player slot as CPU (model swap), keyboard of the CPU slot ignored, -100 points per damage, lives forced to 3, two PERFECT counters, score compare at the end with the +1 life for the winner.
4. The CPU brain as the single per-frame task of section 4: first opponent 0 (shared parts + H0), check against the section 6 numbers, then opponents 1-4 from the exe.
5. Compare the result against the original on refbox (section 10) with warp: chapter at warp 16 takes ~20 s.

## 10. How to look at the original (tooling)
- Machine: **refbox** (`ssh refbox`, name resolves via `refbox-lan`; if DNS is flaky use the IPv6 address and HostKeyAlias). Another session (s91) may be using it at the same time under `~/s91-refbox`, display `:917`: never `pkill`/`wineserver -k` outside your own `WINEPREFIX`.
- Game dir with the warp/autotype build: `refbox:~/tod-work/install-warp` (copy of `install` + the exe built by `todi18n/wine/WARP.md` from the pristine CD exe). `todi18n.ini`: `warp=N` (game updates per frame in stages), `autotype=1` (the game types for the human; set the dword at `0xA43004` to 0 to turn it off while running, `refbox-tools/poke0.py`).
- `refbox-tools/vscpu.sh`: restarts the original and walks title -> Password Entry -> VS CPU -> Chapter Select (`TOD_INSTALL=$HOME/tod-work/install-warp DISPLAY=:0`). Keys through `~/tod-work/key.sh`; Shift letters need explicit `keydown Shift_L` / `keydown c` / `keyup` with 0.2 s pauses.
- Memory polling needs no debugger: `/proc/PID/mem` (`ptrace_scope` is 0). Scripts in `refbox-tools/`: `watch3.py` (per-word timing of slot 1), `watch5.py` (rising edges of the slot-1 flag word), `rd.py` (progress bytes), `cap.sh` (screenshots every 1.5 s).
- gdb 17 attaches to the Wine process (`gdb -batch -p PID -x script`). **Resuming from a hardware breakpoint crashes the game** (Wine mishandles the single step): use `hbreak *ADDR`, dump in `commands`, then `detach` + `quit` (`refbox-tools/g2.gdb`, `g3.gdb`), one sample per attach. Always `handle SIGSEGV/SIGUSR1/SIGUSR2/SIGALRM nostop noprint pass` (Wine uses them; a passed SIGSEGV on detach killed the game once).
- At warp 16 a chapter ends in ~20 s, which is too fast to attach a debugger; use `warp=1` for probes.

## 11. Still open (none of them blocks the port)
- Meaning of `mode = [0xA0EF88]` and `kind = [0xA0FBF4]` during VS CPU chapters and of `gameRunning() = 0x4AE410`.
- ~~How LOCK picks a word~~ (decoded, section 4.8).
- Whether bit 0x200000 of the player state means "special-key prompt/state".
- Handlers 3/4 contest details (section 4.7), and everything about opponents 1-4 observed live (none played).
- A second chapter bit set live; the exact Chapter Select behaviour after a cleared chapter (does chapter n+1 unlock inside VS CPU or only by the 6 low bits).
- Opponents 1-4 card texts, names, ages and grade letters (in the baked textures).
- The card grades vs the skill table: the letters are art, the numbers drive behaviour; keep both as separate data.

## 12. Statements in `VSCPU.md` that are superseded
- Round 2/3: "the CPU never mistypes" - wrong; it presses the Special key instead (1/acc per character, and for H2 on non-letters).
- Round 3b: the star with "1" is **not** a win counter: it is chapter 1's star.
- Round 5, H2: the non-letter rule is "CHAR only 1 in 14", not "error 1 in 14".
- Round 6: "round wins" at 0xA12746 are **lives**; 0x4921D9 does not show a win/lose screen (that text is the 2P result).
- Round 1: the VS CPU "AI feed not located" - it is the opponent-select task 0x4A5E40 with the handler table 0x5E8B7C.

## 13. Opponent 2 (AMY CRYSTAL, handler/skill row 1) - first live check (s96, 2026-11-22)
- Unlock live: poke `0xA3C95F[0] = 0x07` (3 chapter bits) while the process runs, back out to the drum (Escape) and re-enter VS CPU: the select recomputes `unlocked` on open, opponent 2 is playable, opponent 3 shows CAN'T PLAY. The poke is memory only (no save write).
- Card: AMY CRYSTAL, "Intermediate", "Believes in 'beautiful typing.' Speed and accuracy are OK, but she easily panics." Grades: Typing speed D, Special key C, Decision making C, Reflexes D, Accuracy B. Her model is the CPU's character in the chapter intro (red jacket).
- Original, chapter 1, human idle (`autotype` dword `0xA43004` poked to 0, warp 4; time = frames/60 from the first frame with `0xA377C8 == 2`): 60 kills in 359 s (0.17/s), kill points 10-50 (mostly 17-35), 7 damage events (-100 each), end bonus +547 (849 -> 1396), CPU lives 3 -> 4 (CPU won). First kills at 2.0 / 4.4 / 7.1 s, then a gap to 16.0 s.
- Port (`--vscpu 2 --arcade 1`): 67 kills in 305 s (0.22/s), first kills 1.2 / 3.2 / 4.5 s, then a gap to 12.8 s, final 1496, CPU won (lives 3/4), no damage events seen. Same shape (a burst of short words, a gap, then steady kills), the port ~30% faster and without the original's -100 damage events. One run each: not yet a measured difference (Poisson spread ~13%).

### 13.1 s97: the port DOES take CPU damage (correction of 13)
- `HOTD2_VSCPU_TRACE=1` now prints `vscpu damage p=.. cost=..`. Port run (Amy, chapter 1, human idle, deterministic: same 67 kills / 1496 as s96): the CPU takes **2** hits (f9988 score 850 -> 750, f12963 1062 -> 962), both inside port scene 4 (attackers `originType 48/49`); the human slot is hit at the same moments (cost 0 as it has no points). The s96 "no damage events" was a missed observation, not a missing hook.
- Original (`~/s92v-refbox/amy2.out`, CPU score drops of exactly 100): at t = 116.1, 121.9, 152.8, 200.0, 219.1, 277.8, 328.4 s (7 events). The port's scene 2 spans t ~112-124 s and scene 3 ~123-160 s, scene 4 160 s on: the original's 116/122 s hits fall in port scene 2, 153 s at the end of scene 3, the rest in scene 4. So the port lacks hits in scenes 2/3 and has fewer in scene 4. Candidates: the faster CPU kills attackers before they strike (rate gap 13), or the attack timing/targeting differs. Next: log per-scene hits with the CPU's selection disabled (idle/idle) in the port, and poll the original's lives word `0xA12746+0x208*1` for hit timing.

### 13.2 s97: where the original/port gap sits - the chapter 1 boss (scene 14)
- New poller `refbox-tools/pscore3.py` (`pscore2.py` + event scene id `0xA0FBF4`); original run 3 (Amy, chapter 1, human idle, warp 4) is `refbox-tools/amy3-scene-poll.out`. Scene sequence in the original: 0, 1, 10, 3, 4, 6, 5, 14 (the port's: 1, 0, 1, 9, 2, 3, 4, 6, 5, 14; the original's id 10 = port 9; scene 2 was not seen by the poller, so it is short or absent).
- Scene durations (seconds), original vs port: scene 1 72 vs 70, 10/9 15.5 vs 7.7, 3 40 vs 36, 4 74 vs 77, 6+5 6 vs 6, **14 (boss) 195 vs ~60**. Everything before the boss agrees within noise; **the whole 30% gap is the boss scene**.
- Boss kills: original 8 kills in ~143 s (gaps 10-36 s, +20..37 each), then the chapter ends 53 s after the last kill; port 9 kills in ~57 s (gaps 5-9 s, +22..37). Same kill value, so word difficulty is not the difference; the original waits much longer between boss prompts (boss attack/recovery windows?) or the CPU locks them late.
- CPU damage in the original run 3: scene 4 at t = 134, 200 (the port: both its hits are also scene 4); scene 14 at 274, 286, 336, 345 (four boss attacks). The port has 0 hits in scene 14 simply because its boss fight is 3x shorter. Hit attribution: the boss attack path in the original (`0x48A751/776/7C2`, same pattern as all `0x4847E0` callers) hits both players when two are in game; the port's non-drill boss code (`world_st1b_boss.cpp` hitPlayers) does the same, only the Speed2 drill attack (line ~1141) uses `typingPlayer`.
- Debug aid: `HOTD2_VSCPU_IDLE=1` makes the port's CPU never select or type (useless for scene comparison: the scene script waits for kills, the idle port stays in scene 0 and is hit every ~450 frames).
- Next: compare the boss prompt cadence. Port: when does the boss spawn the next prompt after a kill (0x48A... typing attack delay `TypingAttackTimer`, `typingAttackDelay`) vs the original's `0xA39600` prompt list (n) timeline; run 3 has the n column. The brain's lock rule for boss prompts (CPU LOCK needs a lockable prompt) may also differ.

### 13.3 s97: boss cadence - the original ticks at a fixed ~700 frames
- Original run 3, scene 14: every CPU score event (kill or -100 hit) follows the previous one by 676, 712, 724, 712, 640, 568, 640, ... frames (11-12 s, nearly constant), kills and hits mixed (3 kills, 2 hits, 3 kills, 2 hits, 1 kill). So the boss presents/attacks on its own clock; whether the CPU answers in time decides kill vs -100. 5 hits / 8 kills means the CPU misses a window about 1 time in 3.
- Port scene 14: first prompt only 1455 frames after the scene starts (f14705 -> f16160), then CPU selects at gaps of 637, 418, 462, 374, 495, 638, 297, 341 frames, one prompt on screen at a time, no misses. The port boss is the TOTD-style mount (`world_st1b_boss.cpp`, grace delay table 0x005E5320 via `TypingAttackTimer`, rank/difficulty-driven 120-570 frames); the delay table and its reference addresses (0x005E5320, 0x004AFFF0) do NOT exist in `Todus.exe` (no code references 0x5E53D8 or the table), so this cadence comes from the TOTD reference, not from TOD.
- Conclusion: the remaining VS CPU rate gap is a **boss-cadence parity item of the TOD port itself** (how TOD's chapter 1 boss paces prompts and attacks), not a CPU-brain defect. Check it against the port's single-player chapter 1 boss first (Arcade/Boss mode parity): if that already matches the original, the VS CPU path has its own override.
- Open question for the brain: in the original the CPU misses ~1/3 of boss windows; with the brain's lock timing (spec 4) and the port's prompt arrival this cannot be judged until the boss cadence is right.

### 13.4 s97: single-player Boss mode, Judgment, human idle - original vs port
refbox was unreachable that night, so the original ran on the laptop (private prefix `~/s97-orig`: copy of `~/tod-work/prefix`, game dir with symlinks + copied `install-warp` exe/ini, `warp=1 autotype=0`, nested Xephyr :667; menu Return, Return, Down x4, Return, Return). Poller `refbox-tools/poll_boss_local.py`, log `refbox-tools/boss1-idle-original.out`.
- Original: lives 3 -> 2 -> 1 -> 0 at frames 4335, 5263, 6169 (gaps 928, 906; first hit 750 frames after the paused=2 start 3585).
- Port (`--tod-front --boss 1`, `HOTD2_HITLOG=1`): hits at f1003, 2071, 3112 (gaps 1068, 1041; first hit at f1003).
- So even in plain Boss mode the idle attack period is ~13-15% longer in the port (1055 vs 917 frames). Single run each, but the gaps are tight (+-1.5%), so this is a real offset, not noise. Candidates: rank/difficulty feeding `TypingAttackTimer(2)` (Boss mode sets `rank` from `0x005679F4[bossDiff] + players*4`, `world_modes_boss.cpp:434`), the attack animation length, or the 0x005E5320 table being TOTD's (absent from `Todus.exe`). Not yet traced to a cause.
- This does not by itself explain the VS CPU boss (original 195 s vs port ~60 s: the CPU answers in the port every time), but it shows the boss clock is not at parity even without the CPU. Fix the Boss mode period first (it is checkable with a human-idle run on both sides, ~1 min each), then re-measure the VS CPU boss.

### 13.5 s97: what the 15% is NOT (Boss mode Judgment idle)
- Rank: the original's rank word `0xA39BD6` is 1 at the start, 0 after the first hit (one run saw it go back to 1 before the 2nd hit); the port logs rank 1 at start, 0 after the hit (`HOTD2_ATKLOG=1` prints `atkdelay f.. rank .. difficulty .. ref .. -> delay` on every `TypingAttackTimer(2)`). Same. The rank getter is `0x437C90` in `Todus.exe` (game type 4 = port gameType 3 returns the raw word; chapters 1/2 cap it at 12/14).
- Walk speed: `Todus.exe 0x48A53E..0x48A581` computes `(5 - rank()) * 0.005 + 0.1` (doubles at 0x4DD370 / 0x4E4088) as an extra per-frame displacement on x and z; the port's mount case 1 (`world_st1b_boss.cpp`, `typingReferenceActive`) has the same formula, and `typingReferenceActive` is 1 in Boss mode. The TOTD attack-delay table `0x58DAB8` (rows by difficulty) exists in `Todus.exe` but **no code references it**; the idle hit comes from the boss reaching its attack distance, not from `typingAttackDelay` (only the Speed 2 drill attack waits for it).
- Original run 2 gaps 869 / 928 (run 1: 928 / 906), port 1068 / 1041. Not yet explained: candidates left are the displacement vector `[esp+0x24]/[esp+0x2c]` (what is multiplied: a unit vector or a per-tick step), the animation root motion / playback speed of the mount motions, and the attack-distance table `0x005703E4`. Next step would be sampling the boss position (+0x40, +0x48 of the task) over time in both games from the same start frame, or single-stepping the original with a debugger.

### 13.6 s97: the Boss mode period gap is the retreat phase (boss position traces)
- gdb works on refbox only half way (`gdb -p` on the wine process: the breakpoint at `0x48A53E` fired once, then wine's signals broke it even with `handle SIGSEGV nostop`). Memory polling is enough: in Boss mode Judgment the boss task sits at **`0x351B0B0`** (deterministic on refbox), position floats at `+0x40` (x) and `+0x48` (z). `refbox-tools/pollpos.py` logs frame, x, z, lives, rank per game frame; run: `refbox-tools/boss1-idle-original-pos.out` (human idle, warp 1). The port logs the same with `HOTD2_ATKLOG=1` (`mount f.. x= z= d= motion= tick= sub=` every 10 frames, `world_st1b_boss.cpp`).
- Walk-in speed agrees: original ~0.050 units/frame over the whole approach, port ~0.051-0.057. Hit position agrees (original x ~ -998..-992, port x ~ -987 at d = 30).
- **Retreat after the hit differs**: original x -997.4 (hit, f3600) -> -1025 at f3720 -> rest at -1028.5: **~130 frames at ~0.23 units/frame**. Port: hit f1003-1020 at x -987, retreat (sub 3, motion 0x390 looping 1.5 times) f1080-1370 to x -1026, then sub 4 (motion 0x38E, ~110 frames, standing) until f1490: **~290 + 110 frames at ~0.12 units/frame**. The port's retreat is therefore ~2x slower, which is ~160-210 of the ~210-frame cycle difference (original gaps 838-928, port 1041-1068).
- Cause not fixed yet. The port plays HOTD2 motion ids (0x390 = 912 etc. from `Hod2.exe` table 0x5703C4) whereas `Todus.exe`'s own table (0x5179B8, stride 12) holds TOD ids (942, 943, 955, ...); the speed-by-rank float arrays differ too (HOTD2 0.6..0.0 at table+0x54, TOD 3.6..3.0) but no code in `Todus.exe` references that float array (checked: only the s16 columns at 0x5179B0..0x517A08 and the 0x5179D0.. attack record are used). Likely: TOD's retreat motion (root motion) is simply faster/shorter than the HOTD2 one, or its sub-3 exit threshold (HOTD2 `0x570488` = 70.0 distance) differs in TOD; see Todus code `0x48AAF0..0x48AB8D` (state machine on `[esi+0x1354]`) and the handler near `0x48A7D5` (retreat start).
- VS CPU consequence: shorter retreat in the original = more boss attacks per minute, which the CPU has to answer; the port's slow retreat gives the CPU free time. Fix it in the Boss/Arcade boss code, then re-run Amy chapter 1 (expect the boss scene to approach 195 s).

### 13.7 s97: FIX - the retreat displacement (`world_st1b_boss.cpp` case 3)
- `Todus.exe 0x48A810..0x48A878` (the boss's sub 3, retreat after the attack) adds every frame `0.1 * (0,0,-1)` rotated by `rot + 0x8000` to x and z, on top of the animation's own root motion (double constant `0x4E4088` = 0.1; the approach in sub 1 does the same with `(5 - rank) * 0.005 + 0.1`, `0x48A53E..0x48A581`). The port had the approach term but not the retreat term. Added under `typingReferenceActive`.
- Boss mode Judgment, human idle, hit gaps: original 838-928 frames (3 runs), port before 1041-1068, **port after 927 / 844**. Retreat x(f): hit f1020 -987 -> f1260 -1026 (was f1370).
- VS CPU Amy chapter 1 (`--vscpu 2 --arcade 1`): unchanged (67 kills, 2 hits in scene 4, boss scene still ~60 s): in the chapter the boss never gets to attack in the port because each CPU kill staggers it (sub 6, pushed back to d 73-83), whereas the original boss attacked the CPU 4 times in 147 s with kills every 10-36 s. So the remaining boss-scene gap is the interplay of CPU kill timing and the stagger, not the attack clock. Next: trace the original's boss `sub` and position during the chapter boss (the task address is not 0x351B0B0 there: find it by scanning for the position floats around (-1042.7, -475)), and compare with the port's `mount` log (`play5.log` style: `HOTD2_ATKLOG=1 --vscpu 2 --arcade 1`).

### 13.8 s97 (late): the original CHAPTER boss found and traced - the CPU kills only at the END of the walk-in
- **Finding the task**: the boss task is not at 0x351B0B0 outside Boss mode (heap addresses move: 0x48EB0B0 on the laptop, 0x314D520 / 0x314FA90 in the VS CPU chapter on refbox), but its first dword is always the update function `0x0048A0A0`. Scanning all rw memory for that dword (`refbox-tools/bosstask.py SECS PREFIX-TAG`, finds it ~5 s after scene 14 starts) gives a stable task; fields as in 13.6 (+0x40 x, +0x48 z, +0x1316 sub, +0x1324 ph, +0x1354 saved sub). Logs: `refbox-tools/amy-chapter-boss-run1.out`, `-run2.out` (Amy, chapter 1, human idle, warp 4, frame = `0xA0FDC8`).
- **Original boss cycle** (frames): kill -> sub 6 stagger ~200 -> sub 3 retreat 50-75 -> sub 4 ~120 -> sub 5 -> sub 1 walk-in ~210-220 frames (x -1027 -> -1007, 0.1/frame) -> [kill] or sub 2 attack (hit ~170 frames after sub 2 starts, score -100). One kill-to-kill cycle ~ 580-700 frames.
- **Every CPU kill lands 211-220 frames after sub 1 starts, i.e. at the end of the walk-in (x -1005..-1009)**, and every hit is a sub 2 -> 3 attack after the CPU missed that window. Run 2: kills at +220, +211, +218 frames, hits after sub 2 at x -987/-999.
- **Port** (`play5.log`): kills ~30-100 frames after sub 5 -> 1, at x -1004..-1027 (d 47-83), i.e. the boss prompt is typeable during the whole walk-in, the boss never reaches sub 2, so it never attacks. Cycle ~350-450 frames.
- So the open item is the **availability/lock gating of the chapter boss prompt after the stagger cycle**: in the original it is effectively not answerable until the walk-in is nearly done (either the box appears late or the CPU locks late; `n` in the prompt list does not tell, it counts other prompts). Next: screenshot the original at sub 1 start+60/+150 (use warp=1) to see whether the box exists during the walk; if it does, the gate is the CPU lock (brain `canLock`), if not it is the boss word spawn (`TypingAttackTimer` delay / flag in Describe, port `world_typing.cpp` ~line 150-190 and `typing_boss_rules.h`).

### 13.9 s97 (late): the box exists from the walk-in start; port fix = box only while the mount is in sub 1/2
- Original screenshots (warp 1, `refbox-tools`-style watcher): at sub 1 start +40..+200 frames the boss box is on screen ("Creatures of love", three lines), so the prompt is NOT delayed by the original; the late kills are the CPU's typing time. Screenshots of subs 3/4 inside the fight were not obtained (the run hit the boss-death cutscene); the recovery-phase box visibility is still unverified in the original.
- Port cause of kills 30-100 frames into the walk-in: the rider (Actor22) returns to its sub 1 when the mount's `flags34 & 0x40000000` clears, i.e. during the mount's sub 3/4, so the box (and the CPU's typing) came back ~130 frames before the walk-in. `TypingBoss1` now also requires the mount in sub 1 or 2 (`world_st1b_boss.cpp`).
- Result (`play6.log`, Amy chapter 1): kill/walk-in cycle 520-600 frames (was 350-450; original 605-660), 3 boss hits on the CPU (was 2; original 4-5), scene 14 up to the result 8200 frames (was ~7000; original 10781). Residual: original first walk-in only after ~1863 frames in scene 14 (port 1455), and the original's final phase (sub 0 after the last stagger, ~1600 frames) - next to check.

## 14. Opponent 3 (DAVID, 3rd card, brain index 2 = handler 2) - first live check (s98, 2026-11-23)
- Numbering: the command line `--vscpu N` is 1-based, so N=3 is brain index 2, the third card, **DAVID "Typing Master"** (Typing speed A, Special key D, Decision making C, Reflexes B, Accuracy D; "Types fast with a trembling finger. If only special keys didn't crop up..."). In the select: Right twice from the first card.
- **The original's prompt key buffer (`+0x58`) is UPPER-CASE.** Frozen with SIGSTOP on "Celeb-spotting": display copy `Celeb-spotting` at 0x83D52C, key buffer `CELEB-SPOTTING` in the prompt object (heap, 0x3133BF8). Handler 2's test "c is `A`..`Z` or space" therefore only trips on digits and punctuation. The port passed the mixed-case display text, so every lower-case letter counted as a non-letter and the CPU pressed SPECIAL 13 times out of 14: the port was ~2.4x slower than the original (CPU score before the boss 527 vs 1247; chapter scenes 50% longer). Fix: `Driver::lockedPrompt` upper-cases `next` (test `typing_vscpu_driver_test`, fails without the fix). Handlers 0, 1, 3, 4 never read the character.
- Chapter 1, human idle (autotype dword poked to 0), warp 4. Original: 58 CPU kills + 4 damage events, final CPU 1968, scene frames 1:4072 9:500 2:620 3:2035 4:3761 6:204 5:150 14:9508, whole chapter ~348 s. Port after the fix: 64 kills + 4 damage events, final 1875 (CPU won 3/4 lives), scene frames 1:3866 9:550 2:590 3:1903 4:3491 6:205 5:154: all within ~7%, same scene order. One run each.
- refbox recipe that worked: `~/s92v-refbox` (`start.sh`), keys `Return Up Up Return` at the title, Return, Shift+b b c d t b c, Return Return, `poke.py A3C95F 07 07 07 07 00`, Escape, Return (14 s), Right Right, Return (twice if the first is eaten); `python3 poke.py A43004 00 00 00 00`; `pscore3.py SECONDS` for the scene/score log. To read prompt text: `kill -STOP` your own Todus.exe pid, screenshot, scan `/proc/PID/mem` rw regions case-insensitively for the word, `kill -CONT`.

## 15. Opponents 4 and 5 (HARRY HARRIS = handler 3, THOMAS ROGAN = handler 4) - first live checks (s98)
- Cards: 4th = HARRY HARRIS "Typing Prodigy" (B/B/A/A/B, "Always cool and competent. Short words are his speciality."); 5th = THOMAS ROGAN "Typing Prodigy" (A/A/A/B/A, "A genius and the preeminent AMS agent. Fanatical about long words."). One more Right wraps to A CITIZEN.
- Chapter 1, human idle, warp 4, one run each. Original / port after the s98 fix:
  - HARRY: 63 kills + 2 damage events, final CPU 2633, 11562 frames to the boss scene / 63 kills + 0 damage, final 2329, 10907 frames.
  - THOMAS: 61 kills + 1 damage, final 2788, 11160 frames / 66 kills + 0 damage, final 2598, 11773 frames.
  - Per-scene lengths agree within ~10% (original HARRY 1:3915 9:440 2:610 3:1898 4:3568 6:200; THOMAS 1:3980 9:448 2:574 3:1978 4:3820 6:205 5:155).
- Not exercised by an idle human: the steal / contest paths (H2 1/12 steal, H3 1/7 steal, H4 hn<3 steal and the `hn - own > 5` yield). They need a human who types; compare in a run with `autotype=1` on both sides if wanted.
- Damage events: original 4 / 2 / 1 for DAVID / HARRY / THOMAS, the port 4 / 0 / 0 in these single runs: too few to call a difference.

## 16. Contest paths with a typing human (s100, 2026-11-23)
- **Both slots hold one word - measured.** `0x4B32D0` (the LOCK/RETARGET path of every prompt task) tests `[0xA39BD8] == 5` before refusing a word the other slot already targets (unless the slot's flag word has bit 0x40); VS CPU chapters run with `[0xA39BD8] == 6`, so the check is skipped and the owner-flag test (0x800000) is the only gate. Per-slot targets are the plain array `0x83603C` (slot 0) / `0x836040` (slot 1), set by `0x4969F0`; setting one never touches the other. Live (refbox, THOMAS ROGAN chapter 1, `autotype=1`, warp 4, `~/s92v-refbox/poll_s100.py`): 6 times the CPU targeted the word the human already held (`human=7 cpu=-1` -> `human=7 cpu=7`), the human was NOT dropped, and a few frames later both targets cleared (the word completed). Whole run: 50 human locks, 6 shared CPU locks, 1 CPU lock on its own, 15171 game frames (`0xA0FDC8`), the typing human cleared the chapter (star on the card) in ~66 s real time.
- Port before s100: a CPU steal called `human.cancelSelection()` (the human lost the word and its progress), the CPU's LOCK skipped words the human held, and the controllers refused to select a word the partner held (`foreignSelectedSerial_`). Now VS CPU lets both controllers select one word (`setForeignSelection` stays 0 when `cfg.vsCpuOpponent >= 0`, no cancel in `world_typing_vscpu.cpp`, `Driver::firstLockable` no longer skips held words); the completion path already retires the word on the partner's controller (`retireTarget`). Trace: `vscpu select ... shared=1`.
- **The CPU lock-frequency gap: found and fixed (s100).** `gameRunning()` (`0x4AE410`) is NOT a game-state test: it is true only while one of the 14 prompt tasks at `0xA39600..0xA39638` (tag `0xDC` at `+0x32`, `0x4AEB50`) has a non-empty word (`[[task+0x24]+0x98] != 0`). Without it the brain resets its WAIT counter every frame (`obj[0x132C] = 0`, spec 4), and the LOCK flag lives one frame only (the flag word is cleared at the start of every brain tick). So the CPU needs `200/P3` (THOMAS: 50) *consecutive* frames with a word on screen; a human who clears each word in ~15 frames keeps resetting it. The port had run its WAIT counter whenever the players were alive. Now `Driver::step` gets `StepContext::wordExists` (`TypingModeController::hasWord`: any incomplete entry with text, enabled or not) and passes `running && wordExists` to the brain. Test: `typing_vscpu_driver_test` (words open 15 of every 115 frames never get locked by THOMAS).
- Measured (THOMAS, chapter 1, typing human; original `~/s92v-refbox/poll_s100b.py` / `poll_s100c.py`): word-present stretches: median 62-65 frames, 18 of 34-35 are >= 50 frames; CPU locks 6-7 per chapter, at ~50 frames into a stretch or 55-63 frames apart inside one long stretch (13 frames of shared target + 50 of WAIT). Further reset causes seen in the long stretches: `[0xA377C8] == 1` (186 of 395, 160 of 766, 209 of 209, 359 of 541 samples) and the CPU slot's flag `0x20` (364 of 1368 samples in the 371-frame stretch). About 2349 "eligible" frames (word present, not paused, no flag 0x20) gave 7 locks = 3.0 per 1000.
- Port after the fix (ctl autotype 25 cps, ~15-frame words): 10-13 locks per chapter, 6.8 per 1000 eligible frames (trace `vscpu eligible`, `vscpu stretch`); at 60 cps (words open ~5 frames) 0 locks; before the fix 49 (7x). Port chapters 1473 eligible frames vs the original's 2349, and the original's remaining lock-free long stretches (pause = 0, e.g. 130, 111, 299, 71 frames) are not explained yet: candidates are the CPU player not being in state 5 (damage animation), and the owner/visibility gate of `0x4B2C80` rejecting the words present. 7 vs 10-13 locks is within what a one-run count can show; do not chase it further without a reason.
- Idle-human chapter 1, THOMAS (deterministic): 52 kills / boss scene at frame 14152 with the old code or `wordExists` forced true, 54-56 kills / 14162-14792 with the gate: the gate costs 0-5 %. The 66 kills / 11773 frames of section 15 could not be reproduced with the s98 code itself (same 52 / 14152 as above), so section 15's port numbers came from another setup; compare future runs only against these.
- The H4 "same target, `hn - own > 5`" yield branch is reachable now (both slots can hold one word); typed counts are per-slot records in the original, the port compares the two controllers' progress.

## 17. Why the original's CPU locks less often than the port's (s103, 2026-11-23, finding only)
- Port vs original, chapter 1, typing human (autotype both sides, port at 25 cps), CPU locks per chapter: HARRY (H3) original 12 / 7 (two polls), port 26 / 29 / 15; DAVID (H2) port 22 / 21; AMY (H1) port 16 / 15 (no original baseline yet); THOMAS (H4, s100) original 6-7, port 10-13. One shared factor of ~2, not a handler bug.
- `refbox-tools/poll_s103.py` counts LOCK raises (flag word `0x836BD0` bit 4) and dumps every prompt task's owner state (`+0x194`, `+0x34`, `+0x11C`) at raises and at successful locks. HARRY waits 40 frames between raises (`200 / P3`). Most raises FIND NO WORD: 4 of 16, 6 of 15 raises took one. Failing words sit on owners with `+0x34 = ...2080` (bit 0 clear), `+0x11C` = -35 (int16, dying/dead zombie that still has text), also `...0181`. Successful locks: `+0x34` = `...81`, `...8d`, `...8f`, `+0x11C` 65..125 (alive).
- Gate (`0x4B2DBD-0x4B2E18`, static reading): pass if owner flag 0x200 set, or (flags 0x400000, 0x8000, 0x400 clear and `+0x11C != 0` and `+0x34 & 0x8100 == 0` and `+0x34 & 1`); everything else fails (the `0x4B3E90` call is only reached with 0x8000/0x400000 set).
- Tried in the port (`PromptGateOpen`, reverted): applying that gate to the CPU's lock candidates changed nothing (HARRY 15 / 29, DAVID 21, AMY 15 vs 26 / 22 / 16 without). The port drops a word as soon as its zombie dies, so it never offers the ghost words the original loses its raises on, and its living zombies carry `flags34` bit 0 set anyway. Run-to-run spread is large (15 vs 29 for the same setup): one run per side proves nothing.
- Open: to reproduce the effect the port would have to keep a dead zombie's word as a lock candidate that fails for a few frames (how long the original keeps them is unmeasured: `+0x11C` = -35 words last at least 40 frames). Only worth doing if a typing-human run shows a visible difference.
- **Ghost words measured (s103, `refbox-tools/poll_ghost.py`, 1 ms memory polling; gdb is NOT usable on refbox: hardware breakpoints at 0x4B2C80 misfire under the WoW64 Wine and crashed the game, c0000005).** Original, one chapter: 27 words end as ghosts vs 21 normal ends. A ghost = prompt object with length > 0 whose owner's int16 `+0x11C` is -35 (zombie dead, typically right after the word was completed; owner `+0x34` low byte 0x80, bit 0 clear); every one lives 89-92 frames (about 1.5 s) and then its length drops to 0. They count for `gameRunning()` (word-present stretches: original mean 82 frames vs port 41-48) but fail the LOCK gate, so a raise that only sees ghosts is lost.
- Tried: port keeps `wordExists` true for 90 frames after each completed word (ghost rule), completed words stay excluded from lock candidates. Result: locks went UP, HARRY 34 / 32 / 35 (vs 15-29 before, original 7-12). Reverted. So ghosts alone do not explain the gap; what else keeps the original CPU from raising or taking words (time spent locked on a word, `[0xA377C8] == 1`, flag 0x20 stretches, who finishes words first) is open. Do not retry the ghost rule alone; measure the original's raise count per frame-state first (raises vs eligible frames, locked time).

## 18. Contest runs H1-H3 against an autotyping human (s101, 2026-11-23)
Numbers and recipe are in `CONTEST-S101.md` (chapter 1, original on the laptop, 3-4 runs per opponent): original CPU locks AMY 2-5 (boss only), DAVID 7-9, HARRY 4-7; the port locks more often (the gap of section 17); steal/yield branches not isolated (needs a slow scripted human). The 'port CPU scores 0' finding was dismissed by the user (2026-11-24).

## 19. H4 yield branch and the typed counter `prompt +0x99` (s106, 2026-11-24)
- **What `[prompt+0x99]` is.** Not a count the prompt keeps. `0x401CE0(prompt+0x50, slotRecord)` (-> `0x401D10`) re-renders the prompt's text for ONE slot's cursor state (slot record `0x879960 + 0x150*slot`, cursor pointer at `+0x44`) and writes the result's typed count into `prompt+0x49` of the record = `prompt+0x99` (it zeroes it first, `0x401D50`). `lockedPrompt(slot)` and handler 4 (`0x4A55A4-0x4A55E2`) call it right before reading: `own = [T+0x99]` is read after the call with the CPU's record, `hn = [H+0x99]` after the second call with the OTHER slot's record (`0x879AB0 - 0x150*slot`). When T == H both reads hit the same byte but see two different values: the slot's own count each time.
- **Live check (refbox, THOMAS chapter 1, autotype human, warp 4, `refbox-tools/poll_s106.py`):** with both targets equal the byte flips every frame between the human's and the CPU's count (WHALE RIDE: 6, 1, 6, 1 ...; TARANTULA: 2, 1, 2, 3, 2 ...), one object, no per-prompt count. So the yield (`hn > own && hn - own > 5` on the SAME target) is live in the original, not dead code. Not observed to fire in 89 shared-lock samples (a 25 cps human clears the word before the CPU is 6 behind), so it is rare.
- **Port gaps found and fixed (s106).** (1) The port built its prompt views from the CPU controller only: `progress` was the CPU's count even for the word the human holds, and a word both slots hold was reported as the CPU's alone, so `target(human)` was -1 and `lockedPrompt(human)` had no count. Effects: the yield could never fire; H4's `hn < 3` steal read the CPU controller's progress for the human's word (normally 0) and so stole whenever the human held a word, instead of only while the human had typed fewer than 3 characters; the same-target tests of H2/H3 were skipped. (2) Fix: `PromptView::heldByHuman` + `humanProgress` (human controller's progress for the same serial), `Driver::target(0)` and `lockedPrompt(0)` use them (`typing_vscpu_driver.cpp`, glue in `world_typing_vscpu.cpp`). Test: `typing_vscpu_driver_test` (the yield, no steal at hn >= 3, steal at hn < 3; fails on the old driver).

### 19.1 Lock counts after the fix, everything on refbox (s107, 2026-11-24)
- **The port runs on refbox on the GPU without X**: `SDL_VIDEO_DRIVER=offscreen` + `--renderer gles2` gives an NVIDIA RTX 3060 EGL context (no sudo, no desktop). It needs the finished binary, `repo/` resources (scenes, lang, tools, game, ini) and the game data copied to `~/s107-port` (`refbox-tools/run_port_gpu.sh OPP RUN`). Frame rate is 60 either way (Xvfb llvmpipe also holds 60 but uses ~4 cores per run, the GPU path ~25 % of one). An earlier "refbox renders at 40 fps" claim was a misreading, withdrawn.
- **THOMAS chapter 1, autotype human 25 cps, CPU LOCK counts** (port trace `vscpu LOCK`, original `poll_s100b.py` CPULOCK, same definition: target goes from none to a word): original 6 7 3 4 6 7 (mean 5.5); port on the refbox GPU, six parallel runs, 8 7 6 8 7 6 (mean 7.0). The old 'port ~2x the original' gap (18-22 vs 6-9, s103/s105) is gone in this setup.
- **But the port number depends on where it runs**: the same binary gave 38 locks (1 CPU kill) on refbox under Xvfb/llvmpipe (one run) and 19-20 on the laptop (Xephyr), against 6-8 on the GPU. Cause not isolated (the harness's wall-clock autotype against irregular frame pacing under software rendering is the suspect). So the s103/s105 laptop numbers may have measured the harness, not the brain.
- All six GPU port runs had CPU score 0 (no kills) while the original's CPU kills words; scores of the original runs were not recorded, so this is open (the earlier user check says the real game plays fine).
