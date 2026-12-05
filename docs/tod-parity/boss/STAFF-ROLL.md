# Boss mode staff roll (STAFF ROLL_AC / _DC): PORTED (s113, src/game/credits_roll.cpp, see docs/tod-parity/credits/); the notes below are the early findings (2026-11-09, s19)

The Boss select shows entries 10 / 11 once all ten grade bytes are set (done, `world_modes_boss.cpp`). Return on them is
a no-op with the "no" sound because the credits are not ported. What the original does (Todus.exe, English PC build):

- 0x409707: Return on entry 10 / 11 sets game mode 0xA39E28 = 7. Mode 7 (0x41EA80) loads event mode 11 (endevtbl, scene by player)
  and the next frame mode 8 (0x41EBA0) runs it. For game type 4 (Boss mode) the end of mode 8 goes back to the boss select
  (event mode 0, scene 0x10, game mode 1).
- The staff roll itself: setup 0x41ED60 (reads game type 0xA3CAE0 and 0xA0F4E8; 10 = AC list), timeline task 0x41F050
  (phase index 0x5F71F0; per-phase frame counts at 0x4DDAD8 = 330, 240, 240, 240, 600 ...; 21 sections 0x5F721C; entries per
  section 0x4DDBD8; list ids 0x4DDB64), per-line text tasks 0x41F7D0 / 0x41F8F0 (0x13F8 bytes each, slide kinds 1 / 2, side from
  rand % 3), 24-entry motion list 0x597F5C for the 3D actors in the capsules, fades and "THE END" after the last section.
- Look (original captures in `~/tod-work` runs of 2026-11-09): top 240 px a fixed 3D capsule hall (eight capsules, a man in each),
  bottom black; heading in a stylised font sprite ("PRODUCERS", "PLANNERS" ...), names yellow shadow + white, sliding in from
  alternating sides. Name strings are plain ASCII in Todus.exe .data (VA 0x5EA01C ...), also in an obfuscated form beside them.
- The port's endevtbl (scenes 0-7) only contains the Goldman story, the lab walk and the lobby; the roll is not event data (the
  runtime lacks ops 0x69 / 0x6A / 0x72 / 0x74), so it needs its own task.
- Plan: (1) data tables + text timeline over a fixed backdrop, (2) capsule actors + camera, (3) fades / THE END and the arcade ending.
- Inspect the original's roll: poke ten 5s into Todus.exe at 0xA0FC30 via /proc/PID/mem on the main menu, open Boss mode, Left x2
  (AC) or Left (DC), Return.
