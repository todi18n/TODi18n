# Mode Select / Chapter Select (session s84)

What the original (Todus.exe, Wine) shows after Arcade -> Mode Select -> Story -> Chapter Select (screens in `select/orig-*.png`):

- Backdrop: the static library hall, full 640x480 (no letterbox), drawn as model 0x1289 from camera preset 0 (the code the port had before the
  captured-scene backdrop; the captured frame of the running scene had a different camera, black bars and a ceiling lamp).
- Title sprite (0xDBD / 0xB9A), "Press the enter key" (0xBD6), the cards; **no STATUS plate** (sprite 0xE1E, drawn by the port, is not part of
  the original's screen) and nothing else.
- A **countdown** at the top right, gold 3D digits (models 0x1CAC + tens, 0x1CB6 + ones, drawn by 0x4ADF30 / 0x4948E0 at (5400, 4920) / scale, the
  profile screen's counter): 720 frames, shown once 10 s or fewer remain, tens digit only from 10 on. At 0 the highlighted card is taken
  (Mode Select: Story -> Chapter Select; Chapter Select: the cursor's chapter, or the first playable one).

Port changes (all in `src/game/`):
- `world_typing_choice.cpp`: STATUS sprite removed, `DrawTypingSelectBackdrop` (also used by the Mode Select), counter, light 1 / .85.
- `world_typing_score_ui.cpp`: the profile screen's `Counter` became `DrawTypingCounter(value, alwaysTens, brightness)`; at full light the gold
  gradient washes out to white, the select screens use brightness .15 which reproduces the original's colours (the name-entry screen still uses 1:
  probably white where the original is gold, not checked).
- `world_nightshift.cpp` `TodModeSelectFrame`: counter + timeout; card depths moved in front of the 3D hall.
- `world_player.cpp` `Mode6Frame`: no more replay of the captured frame (`todFrozenDraws` is still captured, unused by the screens).
- Test switch `HOTD2_SHOW_MODE_SELECT=1`: `--arcade` keeps the Mode Select (default unchanged: `--arcade` skips it, `--arcade N` starts chapter N).

Open: the unselected Training card is alpha .75 in the port, the original darkens it (looks less see-through); Training Mode itself is not ported
(its timeout just waits); the letterbox flag in `draws.clear()` path was not checked on the Pi.
