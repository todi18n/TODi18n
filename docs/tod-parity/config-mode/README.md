# Configuration Mode (word-list editor)

Status 2026-11-12: **built, tested and merged.** Players edit the typing word lists of every language in the game and share them as files.
`PLAN.md` is the original design (kept for the reasoning and the owner's decisions); `SPIKES.md` is the log of what was built, measured
and checked, one section per work unit (s26 to s50). This page is the map.

## What the player sees
- Menu drum entry **Configuration mode** (label assembled at run time from the player's own drum textures, `lang/label-f.png` for the f).
  Direct start for tests: `play ... --tod-front --config`.
- **Language film strip** (one flag per language, `lang/flags/`, credits in `lang/flags/CREDITS.md`), then **Edit / Import / Export**.
- **Editor** in the Tutorial's laptop scene: nine categories (word pools, special lists, story banks, genre dictionaries, quizzes, ...),
  groups, entries, entry view, text field, confirm step, symbol picker (ja zh yue wuu vi: arrow keys over the atlas, `s33`), split/pairing of
  letters and symbols. The laptop shows **the keyboard of the edited language** (s46); input is read by key position.
- **Every language lists all 497 banks.** A bank the language pack does not ship starts as the built-in English text (yellow, tag `EN`) and is
  editable like any other; once edited it is used by the Drill, Arcade, Boss and the quizzes (s45). Each category shows `n/m  %`, the left panel
  the overall percentage ("N % translated"). *Translated* = shipped by the pack, or edited so that at least one entry differs from English.
- Key help (left panel): action, then keycaps. Enter, Left, Right and Backspace are icons (`lang/icons-src/`), Enter and Esc are two caps wide.
  Non-Latin keyboards use a native letter for **Delete / Reset** instead of `D` / `R` (`editor_delete` / `editor_reset` lines of `lang/LANG.lang`, s47;
  the words behind the letters need a native-speaker check). Navigation: arrows, Home, End, Page Up, Page Down (lists and the picker; text
  fields have no caret). **Typing a number in a list jumps to that row** (rows are numbered from 1 as listed; "Go to N" is shown; a number past
  the last row starts over with the last digit, 0 is refused). It makes long banks quick to reach, e.g. for scripted sessions.
- **Import / Export** open the host's file dialog (SDL; Windows common dialogs verified on Windows 10). Files are `todi18n-CODE.json`,
  format `todi18n-translations` (sparse, by key: `docs/DICTIONARY-KEYS.md`; replaced the whole-bank `todi18n-dictionary` format on 2026-12-11).
  Export -> import -> export is byte-identical for every language.
- User edits are stored per language in `<save>.typing.lang-CODE.json`, loaded on top of the shipped files, never overwritten by updates; Reset returns a bank
  to the shipped / English text.

## Rules worth knowing
- Typed texts must not repeat inside a growing bank (pools, KEYS, SHORT); same letters with other symbols are allowed in zh/yue/wuu/ja (record identity, s35).
- The 80-character entry limit, the measure rule (todi18n `WEIGHTS`) and the 4 MB file cap apply to editor and importer alike.
- Edited words in akshara / joined scripts and Hangul are shaped at run time (HarfBuzz + open fonts in `lang/fonts`, `lang/README.md`).
- The Esc / D / R keycaps are text; no icon exists for them. Esc steps back one level everywhere.

## Where the code is
`src/game/config_editor.*` (state machine, `View()` for the screen), `config_ui_draw.cpp` (drawing, keycaps), `config_ui_text.*` (text fitting / plans),
`config_ui_layout.*` (glyph choice), `typing_dictionary.*` + `typing_catalogue.*` (banks, override file, import / export, progress),
`json_mini.*`, `key_layout.*` (`EditorKeyboardLayout`, `EditorKeyCodepoint`, `EditorHotKeyPress`), `glyph_mip.*` (mip levels and the gutter-packed
glyph upload), `world_config_menu.cpp` (strips, dialogs), `world_tutorial.cpp` (the kind-6 controller that hosts the editor), `src/port/tools/play.cpp` (key forwarding).

## Tests (the tree has no `enable_testing()`: run the binaries directly, most take the `lang` directory)
| Binary | Covers |
|---|---|
| `typing_dictionary_test lang` | override files, import/export round trips for every language, file API, fallback banks, progress |
| `config_editor_test lang` | editor state machine for de hi ko zh ar ru, delete/reset, fallback editing, counters |
| `config_symbols_test lang` | symbol maps, picker, Home/End/Page in the picker |
| `typing_duplicates_test lang` | repeated texts, same-reading records |
| `typing_shaper_test lang` | run-time shaping equals the importer's glyphs |
| `config_ui_test`, `config_ui_layout_test lang`, `config_ui_fit_test lang` | scroll list; glyph choice (no stray glyphs, mip error); every text fits its box in 34 languages |
| `glyph_pack_test lang` | gutter-packed atlas upload: zero gutters, ink conserved, UVs exact (white specks on the Pi, s49) |
| `editor_keyboard_test lang`, `editor_hotkey_test lang` | language -> keyboard layout table, positional codes, native Delete/Reset keys |
| `typing_edited_arcade_test lang`, `typing_boss_words_test lang` | every bank edited -> Arcade and Boss read only edited words |

Game-level drivers (start the port on a nested Xephyr via `tools/pi/local/session`, see `docs/tod-parity/PARALLEL-SESSIONS.md`):
`tools/check_edited_drill.py`, `check_edited_arcade.py` (`--chapters`, `--warp`, `--twins`), `check_edited_boss.py` (`--boss`), `check_config_fit.py`,
`check_editor_keyboard.py`, `check_editor_hotkeys.py`; helper `dictionary_markers` (`tests/dictionary_markers_tool.cpp`: markers, `allmarkers`, `twins`, `bossmarkers`).
Pi: `tools/pi/check_config_pi.py` (cross-build recipe in SPIKES "Raspberry Pi"). Windows 10 / MSVC x86: `tools/win/build_all.bat`, `run_tests.ps1`, `launch.ps1`
(the game needs `--typing-reference tut.bank`, else Edit silently opens the original Challenge menu). `tools/halo_metric.py` counts specks around text in a screenshot.

Debug switches (inert unless set): `TOD_WARP=N|file`, `TOD_AUTOTYPE=1`, `TOD_WORDLOG=file` (every assigned word and its bank), `TOD_BANKLOG=1`,
`TOD_BOSS_BANKS=ZE01L101,...` (force Boss banks), `TOD_DIALOG_AUTO=<dir>` (answers the file dialog), `TOD_CONFIG=1` (editor directly), `TOD_CTL` (control socket, `tools/pi/ctl.py`).

## Open
Next-key highlight in the editor; AltGr levels are neither drawn nor typed by position; no icons for Esc / D / R; the strip percentage is only shown for the chosen
language; Pi 1 (ARMv6) only links, never run; real keyboards, a real IME and Arcade / Boss on Windows and the Pi were not driven; zh Emperor survey answer box overflows with
very long markers; native-speaker checks of the Delete/Reset words and of the hand-written pools (see the per-language notes in `TOD-LANGUAGES.md`).
