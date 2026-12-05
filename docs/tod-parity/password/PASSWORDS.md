# Password Entry in the original (Todus.exe, English PC build) - 2026-11-21

Hand-off for the session that implements Password Entry in the port. Everything below was read from the original's
code (static: `objdump` of `TODUS.EXE`, VA = file offset + 0x400000) **and** checked in the running original
(Wine, `~/tod-work/install-warp`, memory read/written through `/proc/PID/mem`).

## 1. The twelve passwords

Case-sensitive, **seven capital letters**, compared with a plain string compare against the table at
**0x5E8940** (NULL-terminated array of `char*`, strings at 0x5E8974..0x5E89CC). Nothing is hashed or derived from the
player: the list is fixed. All 12 were typed into the real game and the memory change below was read back (`pw/t2.py`).

`flags` = the dword at **0xA3C948** (profile data, saved with the profile; see section 4 for the bits).

| # | password | game effect | code effect (case of the switch at 0x4A1E58) |
|---|---|---|---|
| 0 | `BBCDTBC` | unlocks **VS CPU mode** (menu entry appears); shows the paper "You can now play 『VS CPU MODE』" first | state 2 (paper, 240 frames), then `flags \|= 0x40` |
| 1 | `DOAKSIM` | same as #0 (**this is the one the Arcade ending shows**, see section 6) | same as #0 |
| 2 | `STKZJGH` | same as #0 | same as #0 |
| 3 | `POQRTJC` | reward flag 0x04 (no reader found, see 4) | `flags \|= 0x04`, accept sound, back to menu |
| 4 | `DEBTINU` | reward flag 0x02 (no reader found) | `flags \|= 0x02` |
| 5 | `TORAMAN` | reward flag 0x01 (no reader found) | `flags \|= 0x01` |
| 6 | `QCOYXXY` | 14 bytes at 0xA3A56E set to 5 (best grade) - the Drill/Training grades (verify which screen shows them) | `memset(0xA3A56E, 5, 14)` |
| 7 | `VJSICDO` | five progress bytes set to 0xFF ("all done"); **not** the Tutorial lesson counts (those are 0xA3C95A..5D and stay 0) - what screen reads 0xA3C95F..63 is open | `*(u32*)0xA3C95F = -1; *(u8*)0xA3C963 = 0xFF` |
| 8 | `DKRORCR` | reward flags 0x01+0x02+0x04 | `flags \|= 0x07` |
| 9 | `SCOKXBN` | all 12 **Boss mode grades** = 5 (S); with 10+ set the Boss select shows STAFF ROLL AC/DC | `memset(0xA3A57C, 5, 12)` (the saved copy of the live grades at 0xA0FC30) |
| 10 | `KIKMAHP` | "everything": #6 + #9 + #7 + 0xA3C94C x14 = 0x1F + 0xA3C95A..5E = 10 + flags 0x7F (all reward bits **and** the VS CPU bit) | see section 3 |
| 11 | `TMTSINO` | reward flag 0x20 = **chapter 6 selectable in Original mode's chapter select** | `flags \|= 0x20` |

Anything else: error sound 0x5417A9, stays on the screen, nothing changes.
Evidence: `docs/tod-parity/password/*.png`, run log in section 7.

## 2. The screen and the input

- Main menu (mode 4, task 0x498100) drum order **without** VS CPU: Arcade, Original, Tutorial, Drill, Boss, Rankings,
  Options, **Password Entry**, Network. Entry types come from the list at **0x5E87E8** (9 bytes: 0 1 2 3 4 6 7 8 9) or, if
  `flags & 0x40`, from **0x5E87F4** (10 bytes 0..9: type **5 = VS CPU** appears between Boss and Rankings; picked in 0x498210..).
  Return jumps on the type through the table at 0x4985DC: 0-5 game types (cursor index -> 0xA3CAE0, so VS CPU = type 5),
  6 -> mode 0x11 (Rankings), 7 -> mode 0xC (Options), **8 -> mode 0x10 = Password Entry**, 9 -> mode 0x12 (Network).
  After a password the menu cursor stays on the entry (0xA0F4A6 = 7 in the 9-list, 8 in the 10-list); #0-2 set it to 5
  (the new VS CPU entry).
- **Mode 0x10 = function 0x4A16E0** (mode dispatcher 0x452136: mode-1 indexes the table at 0x4521B4). Sub-state `0xA39E28`:
  0 = init (screen index **0x1E1** = `scr_tod_password.bin`, text edit buffer 0x879C20, voice 0x10000027), 1 = per frame.
  The door backdrop is strips 0x950.. + title 0x955 + "Password ?" 0x958 + "PRESS ENTER KEY" 0x973 (already in the port).
- Per frame, for **both** players' keyboard slots (loop esi = 0..1): key byte `0x53F10(slot)`:
  `0x28` = **Return -> validate** (`0x4A1E90`), `0x29` = **Escape -> leave** (sound 0x100A0 + 0x500A9, back to the menu),
  `0x51` = Down -> sub-state 0x836374 = 1, `0x52` = Up -> 0x836374 = 0 (both only a focus toggle, no visible change; Return
  validates in either), everything else goes to the shared text-edit control `0x2310(buffer 0x879C20, slot, 1)`
  (max **7** characters, `[buf+2]` = length, `[buf+3]` = max, text at 0x879C24). Letters are stored **as typed**: the table
  is upper case, so lower case is simply an unknown password (the field then draws lower-case glyphs).
- The checked key sequence is Shift+letters x7, Return (`k.sh S-d S-e ...`, 0.25 s key hold; the game ignores shorter presses).
- Result of a hit: cases 3..11 -> sound 0x21A9 and straight back to the menu (call 0x72240). Cases 0..2 ->
  sub-state 0x836374 = 2: the paper sprite 0xE27 (text "You can now play 『VS CPU MODE』") + 0x956, frame counter
  0xA12724 reset, voice 0x10000025 at frame 5; ends after 240 frames or, after 60 frames, on any key (0xA39DA8 & 0xE000E);
  then `flags |= 0x40`, cursor 5, back to the menu. The typed text stays drawn on top of the paper (see
  `vscpu-unlocked-BBCDTBC.png`) - that is original behaviour, not an overlay bug.

## 3. Case code (switch table 0x4A1E58, handler addresses)

```
code 0,1,2  0x4A1888  frame=0; sub=2 (paper), flags|=0x40 only when the paper ends (0x4A1DD5)
code 3      0x4A189D  flags |= 0x04        then 0x4A19D7 accept path
code 4      0x4A18AB  flags |= 0x02
code 5      0x4A18B8  flags |= 0x01        (sound 0x21A9)
code 6      0x4A18D5  memset(0xA3A56E,5,14)          (u32 x3 + u16 = 0x05050505)
code 7      0x4A18F8  *(u32*)0xA3C95F=-1, *(u8*)0xA3C963=0xFF
code 8      0x4A190A  flags |= 0x07
code 9      0x4A1918  memset(0xA3A57C,5,12)
code 10     0x4A1934  memset(0xA3A56E,5,26)   (codes 6+9)
                      0xA3C94C[0..11]=0x1F (u32 x3), 0xA3C958 u16 = 0x1F1F        (14 bytes of 0x1F)
                      0xA3C95A u32 = 0x0A0A0A0A, 0xA3C95E u8 = 0x0A                (5 bytes of 0x0A)
                      0xA3C95F u32 = -1, 0xA3C963 u8 = 0xFF                          (code 7)
                      flags = 0x7F
code 11     0x4A19A7  flags |= 0x20
>= 12 / -1  0x4A19CA  error sound 0x5417A9
```
After 3..11: `push 0x21A9; call 0x95810` (sound), `ebp = 1` -> `0x3140`, `0x7F8F0`, `0x72240` (leave the mode).

## 4. What the `flags` bits do (0xA3C948)

| bit | readers found in Todus.exe | meaning |
|---|---|---|
| 0x01, 0x02, 0x04 | **none** (no `test`/`cmp` on 0xA3C948 for these bits anywhere in .text) | vestigial or read through a table I did not find; set by clearing chapters 1 / 3 / 5 and by passwords #5 / #4 / #3 / #8. Port: store and persist them, no effect. |
| 0x08 | player init 0x484113 | start-of-stage inventory: **two item 0x13 (molotov, "flaming bottle")** in the player's item slots (+0x1F8 and +0x1F4, or +0x1FC and +0x1F8 when 0x10 is set too). Item ids as in `world_typing_original.cpp` (18 = hand of god, 19 = molotov). |
| 0x10 | 0x484113, 0x4AE50B | with 0x08: molotovs move to slots 1/2; `0x4AE50B` writes **item 0x12 (hand of god)** into slot 0 when `*(0x879C00) < 5` (a per-run counter, look it up before porting). Granted by clearing chapter 6 only, no password sets 0x10 except #10. |
| 0x20 | 0x495789 | in game mode 6 with game type (0xA3CAE0) == 1 (Original): chapter-select array 0xA0FDA0[5] (template 0x5C7C14 = 0,0,0,0,0,**2**) is set to 0, i.e. chapter 6 "Original Sin" is selectable. |
| 0x40 | menu creation 0x49821E | VS CPU entry in the main menu (list 0x5E87F4 instead of 0x5E87E8). Only set by passwords #0-2 (never by chapter clears). |

Chapter-clear reward task (0x4A09C0, 4 sub-states in `[task+0x1358]`) ORs a **cumulative** value at 0x4A0B4D..0x4A0B69
chosen by `*(u8*)0x836361` (chapter number): ch1 0x01, ch2 +0x08 (0x09), ch3 +0x02 (0x0B), ch4 +0x20 (0x2B),
ch5 +0x04 (0x2F), ch6 +0x10 (0x3F); a key press (0xA39DA8 & 8 or & 0x80000) triggers it. In the full warp-32 Arcade runs
the flags stayed 0x40, so this task did **not** fire there - when it runs is still open (see section 8).

Related profile arrays the passwords touch (all in the saved profile):
`0xA3A56E[14]` (#6, Drill/Training grades - 5 = best), `0xA3A57C[12]` (#9, saved Boss grades; live copy 0xA0FC30),
`0xA3C94C[14]` (#10, 0x1F each - the item-card / library collection bits, bit n = item n+? seen: 0xA0EE0 tests `1<<n`),
`0xA3C95A[4]` (#10 sets 10; **Tutorial lesson counts, 5 = all lessons open**, see `tutorial/README.md` - the port keeps them in `<save>.typing.lessons`),
`0xA3C95E` (#10, 10) and `0xA3C95F..63` (#7/#10, 0xFF x5; consumers 0x49DBC.., 0x4A5807 - progress bytes of the lesson
screens, not yet named).

## 5. Where the player normally gets a password: the Arcade ending

After the last chapter and the credits ("PLANNERS", "SPECIAL THANKS TO ..." in mode 6) the Arcade shows a full-screen
card in **mode 6, sub-state 11** (the Arcade end program) before the profile entry (sub 14) and the result book (mode 8):

> CONGRATULATIONS!! / YOU GOT SPECIAL PASSWORD!! / **DOAKSIM** / Enter this password in Password Entry and you will
> be able to play a special mode.

Screenshots: `credits-password-DOAKSIM.png` (warp 32 run) and `credits-password-DOAKSIM-fadein.png` (warp 16 run, card fading in). It is up
for only about 0.7 s at warp 32 (the warp scales stage time), which is why a 3 s screenshot loop never saw it; capture it on the
sub-state change (`mon4.py`) or drop warp to 1 before sub 9.
**Observed twice (warp 32 and warp 16 runs): DOAKSIM (table index 1).** A scan of the whole frozen process (`mon4.py`: SIGSTOP at
the sub-state change) finds the word only inside the table (0x5E89C4, once) and finds **no pointer to any of the 12 strings
except the table's own 12 entries** - so the card does not draw its text from the table at run time. The most likely explanation
is that "DOAKSIM" is part of the card's artwork (a screen texture, probably one of `scr_tod_ext01..05`), i.e. the Arcade ending
always shows DOAKSIM. For the port: show the card as a texture/text with this fixed word; no selection logic is needed unless a
different run shows another word.

## 6. Flow after the card (what the user described)

Arcade ending: credits -> password card (sub 11) -> profile entry (sub 14, 60 s countdown, Return/name) -> result book
(mode 8) -> name entry -> ranking book -> logos (mode 15) -> intro (11) -> title (3) -> **menu (4)** (the title is skipped by
Return). In the menu the cursor is back on Arcade; Password Entry is Up x2 from Arcade (the drum wraps over Network).

## 7. How this was checked (recipe, scripts in `tools/pi/local/password/`)

- Game: `~/projects/todi18n/wine/warp_launch.sh 1 0` (normal speed; Xephyr :297, `install-warp`, own pid by cwd - another
  session may have its own Todus.exe running), then `mem.py` (pid by `/proc/PID/cwd`), `k.sh KEY...` (xdotool on :297,
  0.25 s hold; `S-x` = with Shift), `t2.py N...` (zero state, type password N, Return, diff 0xA3C948 / 0xA3C94C / 0xA3C95A /
  0xA3A56E). Ran 3,5,6,7,8,9,10,11 in one session and 0,1,2 after (they reopen the menu with 10 entries - the cursor
  must be moved Down from 5 to 8). Results = table in section 1, e.g. `KIKMAHP -> c948 7f, c94c 1f x14, 0xA3C95A 0a x5, 0xA3C95F ff x5,
  a56e 05 x26`.
- Pitfalls: Network (mode 0x12) **crashed/exited** the game when entered by accident; the cursor index differs between the 9- and
  10-entry menu; Return needs Shift-typed capitals; do not press Return again in the menu after a password - it re-enters the
  entry under the cursor.
- Full Arcade at warp 32/16 (`warp_launch.sh 32 1` + `local_arcade_capture.py --start` + `warpname.py` + `mon4.py DIR`): 3 of 9 runs reached the card;
  the others ended in a game over (mode 7, chapter 5/6 - typing is timing sensitive; keep the machine quiet, polling at 4 Hz is fine). The profile persisted across restarts: 0xA3C948 was
  0x40 after the first VS CPU test even in a fresh process.

## 8. Open items

1. Whether any run shows #0 / #2 instead of DOAKSIM (2 of 2 runs showed DOAKSIM; Boss-mode STAFF ROLL entries (menu `AC/DC`) run the same end program with game type 4 and were not checked for a card).
2. Where the card gets its pixels (likely a `scr_tod_ext*` texture, not verified); how it is reached from the end program (mode 6 sub 11).
3. What flag bits 0x01/0x02/0x04 and the 14 + 5 byte arrays are used for in the original (no reader found by absolute address).
4. When the chapter-clear reward task 0x4A09C0 fires (needs the key press in its state 3, never seen in warp runs).
5. Item 0x12 / 0x13 start inventory (bit 0x08/0x10) is read from code only - not yet seen in a stage.
6. VS CPU mode itself (`scr_tod_vscpu.bin`, `scr_tod_vscpu2.bin`; menu type 5) is not part of this document.

## 9. Suggested port implementation

- Reuse the existing Password Entry door screen (`world_tod_front.cpp`); add a 7-letter upper-case edit field (the
  original keeps lower case and rejects it), Return = validate, Escape = back, Up/Down = no-op.
- Table of 12 strings + `switch` as in section 3; persist `flags` (dword) next to the existing `<save>.typing.*` files
  (`.typing.unlocks`), plus the grade bytes the port already stores (`.typing.bossgrades`, `.typing.lessons`).
- `flags & 0x40` -> insert the VS CPU entry in the drum after Boss (type 5), and set the cursor to it after #0-2; the paper card
  with the typed text still drawn is the original look.
- Effects that need existing port features: #9 = ten 0x05 bytes in `.typing.bossgrades` (STAFF ROLL entries already exist);
  #7 / #10 lessons = `.typing.lessons` bytes 5 5 5 5; #6 / #10 Drill grades = the Drill grade store.

## 10. Port implementation (session s89, branch tod-parity-s89)

`src/game/world_tod_password.cpp`: the 12-string table, 7-character case-sensitive field (Shift = capitals, Backspace, Return = validate,
Esc = back, error sound 0x5417A9), paper card for #0-2 (240 frames / any key after 60, voice 0x10000025, typed text drawn over it),
effects of #3-#11. Host input: `World::PasswordType` (play.cpp, letters/digits by key + Shift). `play --tod-front --password` jumps to the screen.
Persistence: `<save>.typing.unlocks` = flags u32 LE, then 0xA3C94C[14] and 0xA3C95F[5]; #9/#10 write `.typing.bossgrades` (ten 5s), #7/#10 lessons = 10,
#6/#10 Drill = every exercise grade A (`TypingDrillController::grantBestGrades`). Also fixed: the door strips were drawn 15 px too low (now y = -15, matches the original's screenshot).
**Not done:** the VS CPU drum entry (VS CPU mode is not ported; flag 0x40 is stored), molotov / hand-of-god start items (flags 0x08 / 0x10), the 0xA3C94C / 0xA3C95F consumers.

**Chapter 6 lock (added later in s89):** the port's Chapter Select already locked chapter 6 (`TypingChapterChoice` template 0,0,0,0,0,2; it opens after clearing chapter 5). Flag 0x20 now opens it at once, but only when the run was started from the menu's *Original* entry (`front.todOriginalEntry`), as in the original (game type 1); Arcade is unaffected. Checked: without the flag chapter 6 shows CAN'T PLAY, after `TMTSINO` it is open.

**Start items (s91):** flags 0x08 / 0x10 reach the port's `TypingOriginalState::reset` through `TypingModeController::setPasswordUnlocks` (OR-ed with the coin-derived unlocks in `ResetTyping`). Tested with `KIKMAHP`: a fresh Original run starts with the hand of god in slot 0 and two molotovs in slots 1/2.

**Boss grades on the select screen (s91):** `ModesState::Load` / `Store` only touched `<save>.typing.bossgrades` while `cfg.portTyping` was set, but the TOD front end clears that flag in its menus, so the grades never loaded when Boss mode was reached from there (nor `--boss`). Now also read/written with `TodFront()`. Checked after `SCOKXBN`: all ten entries show the red grade-5 stars and the STAFF ROLL AC/DC entries open (`b.open` = 11).

**Drill grades (s91, settled by disassembly + the running original):** password #6 (`QCOYXXY`) fills `0xA3A56E[14]` with 5; the live copy the Drill code uses is `0xA39A80[14]` (copied by 0x4AAC34 / 0x44E620). Encoding: the writer 0x4AAC10 stores `4 - grade` (A=4 ... E=0, only ever raised, never 5); the reader 0x4A6A3D maps a stored 5 to 4 (= grade A). Unlock rule 0x4A6A80: exercise `i` (0..11) is open when `i % 3 == 0` or the byte of `i-1` is `>= 2` (grade C or better); Final Exam (12) needs bytes 2, 5, 8, 11 all `>= 2`. So the port's `grantBestGrades()` (grade A + cleared, pass = grade <= C) is equivalent. The original's Record pages still say NEVER TRIED after #6 (records and rankings are separate data). Port Drill select does not need any further change.

**The profile arrays and the chapter-clear reward (s91, static decode of Todus.exe):**
- `0xA3C94C[14]` = **coin bytes**: byte = chapter-1, bit 0..4 = coin n (getter 0x4A0DD0, test 0x4A0EE0, set/clear 0x4A0F00 which also records the new coin in the transient mask 0x836360, total 0x4A0F60 sums bytes 0..5 only). Bytes 6..13 have no reader. So KIKMAHP's 0x1F fill = all 30 coins; the port keeps the same data as `TypingOriginalProgress::chapterCoins[6]` and `grantAllOriginalCoins()` now fills it (before this the password stored a dead copy).
- Chapter-clear reward, set-up 0x4A08B0: `old = total coins` (0x4A0F60), `new = coins earned this chapter` (0x4A0DE0, also stored at 0x83635C); if `(old+new)/5 > old/5`, `0x836361 = (old+new)/5` (the **tier**, not the chapter number). Otherwise the task ends at once (0x4A0DB0). The task (0x4A09C0 / 0x4A0A10, states 0..3 in `[task+0x1358]`) shows the coin screen; when Enter is pressed (0xA39DA8 & 8, or & 0x80000 in game types 1/2) at 0x4A0B39 it ORs the cumulative flags for tier `0x836361` into 0xA3C948 (jump table 0x4A0BB4: tier1 0x01, 2 +0x08, 3 +0x02, 4 +0x20, 5 +0x04, 6 +0x10). Warp-32 runs never showed it because their chapter clears do not cross a 5-coin boundary or never press Enter on the coin screen. The port derives the same flags from the coin total (`TypingOriginalProgress::unlocks()`), so no timing change is needed; flags from passwords are OR-ed in.
- Flag bits 0x01 / 0x02 / 0x04 really have **no** reader in Todus.exe (checked every absolute reference to 0xA3C948..0xA3C96C); the port's lives / continues gating by bits 1 / 2 / 32 is a port rule, not a recovered one.
- `0xA3C95F[5]` (set to 0xFF by #7 / #10): `byte[*0x8363A0]`, bit `chapter-1` (chapter = 0xA3CB4C). Set at 0x4A5807 when a per-player value in the 0xA12746 block falls below a threshold at the end of a chapter; read at 0x4A62A7 (draws one stamp sprite 0xF24+chapter per set bit, six per row, x 0x92 + 0x19 n, y 236) and tallied at 0x4A58BA. A per-difficulty chapter-stamp row on a result screen; the port has no consumer yet and the exact screen was not identified.

**0xA3C95F[5], second look (s91):** the code that reads and writes it (0x4A5710 init, 0x4A57F4 set, 0x4A58BA tally, 0x4A62A7 draw) belongs to the Tutorial/Training select task (`[task+0x1354]` = lesson 0..4 with wrap, `[task+0x1370]` = unlocked count, 0x8363A0 = current lesson). The tally at 0x4A58BA counts set bits of bytes 0..3 and raises the unlocked count by one for each byte with >= 3 bits. Poking `3f 3f 3f 3f 3f` at 0xA3C95F in the running original showed **no** stamps on the lesson-select tiles or the lesson-1 entry list; the stamp row (sprites 0xF24 + n, 25 px apart, y 236) is drawn only while the task's timer `[task+0x1374]` is in a range that the idle select never reaches, so it belongs to a state after finishing an entry (not reached; lesson 1 is a lecture and lessons 2-5 need real typing). The port keeps the unlocked counts directly (`.typing.lessons`), so for passwords #7 / #10 nothing is missing in observable behaviour; the stamp row remains unverified.

**0xA3C95F stamp row, third attempt (s91):** with `05 05 05 05` at 0xA3C95A and `3f` x5 at 0xA3C95F poked into the running original, the Tutorial select tiles (lessons 1 and 2) and the lesson-1 entry list (4 entries open) still show no stamp sprites. The draw (0x4A62A7) only runs when the float `[task+0x1374]` equals the constant at 0x4DC4AC (0.0), a state of that task I did not isolate; the task pointer at 0xA0F920 is only valid while one of its handlers runs. Open: a finished lesson entry (result / retry page) is the remaining candidate. Not worth porting blind; the port's unlock counts already match the observable behaviour.

**0xA3C95F stamp row, fourth attempt (s91) - closed as "not observable":** with the original driven end to end: (a) Tutorial Lesson 1 entry "Left Hand Finger Training" finished by the OCR typing driver (`tutorial_run_original.py` with the display changed; 43 s, 20 keys) - the game does not touch 0xA3C95F (stays 00) and the list shows no stamps; (b) Arcade -> Mode Select -> Training Mode: starts the 210 s run at once (no level select), ends in the Agent RESULT REPORT book (all chapters "No Clear") and GAME OVER, back to the title, no stamps and the bytes poked beforehand (`07 07 01 00 00`) were not consumed or displayed; (c) Story Mode starts chapter 1 directly. So none of Tutorial select/list/entries, Training or Story shows or sets the row; the code at 0x4A5710..0x4A62xx may be a leftover of an unused level-select screen. The port needs nothing for it. Closed.

**0x4A5710..0x4A62xx settled with gdb on refbox (s91):** a private copy of the original ran on refbox (Xvfb, own prefix) with gdb attached and execution breakpoints (`hbreak`) on the task init 0x4A5710, its state handler 0x4A5920, the stamp set 0x4A57F4 and the stamp draw 0x4A62A7. A control breakpoint on the known lesson-menu controller 0x49CF30 fired at once (so the setup works; note a hit kills the wow64 process on resume, which is fine for "first hit names the screen"). None of the four fired while visiting the Tutorial select, the lesson-1 entry list and an entry, Drill select, Boss select, Rankings, Options, Password Entry, Network, the Original-mode Chapter Select, the Arcade Mode Select / Training / Story starts and a game's Continue screen. So this task is **never created in normal play** - dead code (or only reachable in a state such as a two-player join); the stamp row, the 0xA3C95F bits and the unlock tally need no port equivalent. Recipe: `ssh refbox`, wine at ~/tod-work/wine/bin, private prefix copy, `Xvfb :NNN`, `gdb -p PID -x bp.gdb` (hbreak + `commands`/printf/continue), keys via `xdotool keydown/keyup` with a 0.25 s hold.

## Reset (port addition, s93)
Not in the original (confirmed by the user 2026-11-23: the original has no reset function). **F10 on the Password Entry screen** opens a confirmation on the white paper (0xE27) with the text "RESET PASSWORD UNLOCKS", the name dialog's YES / NO sprites (0xBCD / 0xBC9) and its red cursor (0xBCC); **No is preselected**, Up/Down choose, Enter answers, Escape = No. Yes sets back what the passwords write: `.typing.unlocks` (flags and both byte arrays 0), `.typing.bossgrades` (ten 0), `.typing.lessons` (four 0), the Drill file's best grades and clears (`TypingDrillController::resetGrades`; attempts, records, rankings and history stay) and the chapter coins in `.typing.profile` (`TypingModeController::resetOriginalCoins`; scores, rankings and score history stay). `.typing.bosstimes` is untouched. Checked: after `KIKMAHP` + reset the profile file differs only in its coin line (`31 x6` -> `0 x6`) and the Drill file only in the grade column. In-memory copies (reward flags, Boss grades of the modes state, lesson counts, both typing controllers' password unlocks) are reset too, so the menu loses the VS CPU entry at once. **VS CPU progress (the five progress bytes) is kept, and flag 0x40 with it when any progress exists** (checked 2026-11-23: `7f 00 00 00 1f*14 03 00 00 00 00` -> `40 00 00 00 00*14 03 00 00 00 00`). Then back to the menu with the accept sound. Code: `ResetAll` / `ResetDialog` in `world_tod_password.cpp`, host key in `play.cpp` (`World::PasswordResetKey`).
