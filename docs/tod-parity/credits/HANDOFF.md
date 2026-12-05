# Handoff: port the typed credits roll (from session s109/s112, 2026-11-24)

Start here: `CREDITS-SPEC.md` (decode, tables, counters, the random password card). Screenshots in this directory.

## State
* Branch `tod-parity-s112` (worktree `~/projects/hotd2-re-s112`, from linux-port c73f91d), pushed to `dasrapboard`. Only docs so far.
* Port code (step 1 done, session s113): `src/game/credits_roll.cpp` = timeline, 21 typed lines, headings, capsule counters + sounds, random card, exit to the result.
  Started from `EndingFrame` sub-state 7 when `portTyping && typingReferenceActive`; input comes through `QueueTypingReportText`. The tables are COPIED into the
  source (the port's `w.exe` is Hod2.exe, not Todus.exe). Backdrop is black; line slide is approximated (decel ramp from the right, then sinking), not decoded.
  Test: temporary hook that sets sub-state 7 after 30 stage frames + autotype of each line (removed again); run `tod` direct (`--typing`, no `--tod-front`) in Xephyr.
  Verified: all 21 typed -> card (rand%3), one line missed -> no card, straight to the result book.
* Port code, still missing: `src/game/world_modes_boss.cpp:386` makes the Boss-select STAFF ROLL AC/DC entries a no-op; the
  Arcade end currently goes to the result without credits/card. Old notes: `docs/tod-parity/boss/STAFF-ROLL.md`.
  `docs/tod-parity/password/PASSWORDS.md` section 5 says the card is "always DOAKSIM": WRONG, it is rand()%3 and needs all 21 lines typed.

## Look at the original (laptop, no full Arcade needed)
`~/projects/todi18n/wine/warp_jump.py credits --autotype` (pushed todi18n 8f8f59d): launches the original in Xephyr :297, enters Arcade,
pokes the stage sub-state to 7 -> the roll starts. Without `--autotype` nothing is typed (names scroll, capsules stay closed).
Screenshots: `import -display :297 -window root x.png`; counters via /proc/PID/mem (see CREDITS-SPEC.md). Full Arcade warp runs
currently die at the chapter-3 quiz boss (game over), so do not rely on them. Never `pkill -f` (kills your shell); own game pid by cwd.
Disassembly: Ghidra has no functions in 0x41ED60..0x41FDA0 -> `ssh refbox "bash -c 'objdump -d -M intel --start-address=.. --stop-address=.. ~/ghidra-todus/Todus.exe'"`
(refbox login shell is zsh; wrap in bash -c). The Ghidra MCP is only one-session-at-a-time (see memory reference_ghidra_mcp_refbox).

## Status (s113): steps 1 and 2 done (typed roll + the 3D hall with the dancing men); the data was ALREADY in the bank (no importer change needed).
Glass, dance blending and the Boss-select STAFF ROLL AC/DC entries (set B / set A, no typing, no card, back to the select; game mode 6 sub-state 0xD) done. Line motion exact (see the spec). Left: boss-select STAFF ROLL entries (step 3).

## Plan
1. Timeline + typing over a placeholder backdrop: set B tables, 21 line tasks (yellow + white copy, slide from rand%3 side), heading
   sprites, typed-line counter, trigger lines -> capsule release flags, sounds 0x116A9 (line) / 0x2F16A9 (capsule), phase skip rule
   (card only if typed >= 21), random card (7 letter sprites from tables at 0x597FBC/D8/F4, x = 0xD0 + 0x20*i), end -> result flow.
2. 3D hall (8 capsules, a man in each, camera) + release animation (motion list 0x597F5C); the port's endevtbl lacks this scene, so
   it needs importer work or a dedicated model/scene loader. Find which scene/models the original loads (event mode 11 "endevtbl",
   scene by player; check models around ids 257-281 in the motion list).
3. Hooks: Arcade end program (sub 7/8) and Boss-select entries 10/11 (type 4 = no typing, no card, returns to the boss select).
   Test through the real menu (feedback: test TOD through the real menu), compare with the original via warp_jump.py.

## Open questions
* Name strings: plain ASCII in Todus.exe .data from VA 0x5EA01C (also an obfuscated copy next to them); section/list ids table 0x4DDA20.
* Does a mistyped letter matter (the roll ignores errors?), and does 2-player change anything? Not checked.
* What the user remembers: zombies dance out of the glass one after another as lines are typed; credits typed "game style" at the bottom.
