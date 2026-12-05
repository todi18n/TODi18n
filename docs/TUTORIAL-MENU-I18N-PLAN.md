# Handover (2026-12-01, read this first)

**State:** phase 1 is done and committed on branch `tutorial-menu-i18n` (worktree `.claude/worktrees/tutorial-menu-i18n`, branched from `linux-port`; **not pushed, not merged**).
Everything below the handover is the original plan; "Implementation notes" at the end says what changed. German (`de`) is the only language with rows (87).

**What exists:** `src/game/tutorial_text.{h,cpp}` (loads `lang/LANG.menu`), `DrawTutorialText` + the `Spr()` hook in `world_tutorial.cpp`, the lesson select in `world_typing_drill_visuals.cpp`,
`ui::StripSelectorName` / `StripCaption` in `config_ui_draw.cpp`, `tools/menu_catalog.py` (English inventory + German seed, `--pack lang` writes `lang/de.menu`), `tools/tutorial_sprites.sh` (contact sheets),
`docs/TUTORIAL-TRANSLATION.md` (translator steps), fit test in `tests/config_ui_fit_test.cpp`.
**Workflow for edits:** change the inventory in `tools/menu_catalog.py`, delete `lang/menu-strings.json`, re-run `python3 tools/menu_catalog.py lang/menu-strings.json --language de --pack lang`
(the tool keeps existing translations, so only delete the JSON when the seed text or kinds changed), then `config_ui_fit_test lang`.

**Phase 2 update (2026-12-01, later): the lecture slide bodies are DONE for German** (39 rows: finger names, headings, `slide`/`slidec` paragraphs with `[F]` keycaps, drawn by `ui::Paragraph`, hooked in `LessonObjectFrame`;
the range 0xC1C..0xC71 is mostly menu entries, key-row pictures and Japanese-only sprites, see the `menu_catalog.py` footer comment for what stays). Checked in game: lesson 1 (lecture, finger names, Shift page) and lesson 4. Not looked at in game: lesson 2/3/5 slides (C8E..C97), 0xC32/C33/C5C (never drawn in a trace), the unlock spec sheet 0xCAF.
Of the list below, item 1 is finished; the rest stands.

**Next steps:**
1. (done) Phase 2: the lecture slide bodies, multi-line sprites 0xC1C..0xC71 drawn by the lesson scripts' `lesson_objects` (op 0x72 records, task 0x49EA10), not through `Spr`; need wrapping inside the script's text rectangle
   (`ui::Wrap`) and the English text of every page read off contact sheets (they overlap, use `HOTD2_TUT_SPRITES_Y0=200 tools/tutorial_sprites.sh FIRST 1 PAGES OUT` for one sprite per sheet).
2. The left-panel key help is DONE (labels 0x1001..0x1005, `ui::KeyHelp` shrinks / wraps / hyphenates into 60 px; 0xDD9 is rebuilt with it); the "1st..5th" row 0xC82 is done (kind `boxrow`, German "1. 2. 3. 4. 5.").
3. Verify the rows marked "check" in the catalogue in game, and lessons 4 and 5 and the result / retry screens (only lessons 1 to 3 and the lesson select were looked at). The German texts are my drafts, have a native speaker review them.
4. Other languages: `python3 tools/menu_catalog.py lang/menu-strings.json --language XX` adds TODO rows; non-Latin scripts need `ui.atlas` coverage checked (the fit test uses the real metrics).
5. Push / merge: per `memory/worktrees-branch-from-linux-port.md` all work belongs on `linux-port` (remote `dasrapboard`); this branch has to be merged or fast-forwarded there. If it ships, the usual release steps of AGENTS.md apply.

**Running it (this machine):** the worktree needs `-DHOTD2_ALLOW_64BIT=ON`; build dir `~/build/hotd2-i18n` (`make -j22 tod config_ui_fit_test`). Scratch dir `~/tod-work/i18n-scratch` has `game`, `scenes`, `lang` (-> the worktree's) links and a profile with `language=de`, `keyboard=2`.
Xephyr on `:268` (`Xephyr :268 -screen 1024x768 &`). Commands, from the scratch dir:
- lesson set: `DISPLAY=:268 HOTD2_TUT_AUTO=1 ~/build/hotd2-i18n/src/port/tod game --typing --tutorial N --typing-reference ~/tod-work/bank-ext/tut.bank` (the set menu appears after the first entry has run, minutes with AUTO)
- lesson select: `... tod game --width 640 --height 480 --typing --tod-front --lessons --typing-reference ...`
**Gotchas:** do not click the window for focus when a screen reacts to Enter / mouse (a click confirmed the lesson select entry); `pkill -x tod`, never `pkill -f` (kills your own shell); the default 1024x768 window crops the HUD text on the right
(also in English and in Configuration Mode, pre-existing), use `--width 640 --height 480` for layout checks; the sheet / screenshot scale differs per screen, judge widths with `ui::TextWidth`, not by eye.
Sprite facts: selected / plain pairs are id and id+1 (a few id-1, see `PAIR_OFFSET`); lesson numbering of the game types is {0,1,4,2,3} (lesson 3 = key registration, lesson 4 = "The road to fast typing", lesson 5 = free words).

# Plan: translating the tutorial's on-screen text (menu entries first)

Status 2026-12-01 (later): **phase 1 implemented on branch `tutorial-menu-i18n`** (see "Implementation notes" at the end); the plan below is the original text.
Originally: plan only, nothing implemented. Goal: with German (or any other language) selected in Options, the tutorial menus show
translated titles. Other people must be able to add a language by editing a data file, without touching code. Written so a new session can start at step 1.

## What was found

- The text on the laptop's green screen is **not** a font: the entries are pre-rendered English **sprites** of the typing bank (`tut.bank`), drawn by sprite id in
  `src/game/world_tutorial.cpp` (tables around line 418: `kSetLabel`, `kSetHeading`, `kList0..kList4`, `kListCount`, `kEntryVoice`; each entry has a
  *selected* sprite and the *plain* one = +1). Helper: `Spr(w, id, x, y, depth, flags, alpha, sx, sy)`. Headings are drawn at (376, 72) depth 10 and so on.
- Screenshots (made 2026-12-01, English, German keyboard layout detected): `docs/tod-parity/tutorial/menu-i18n-set-menu.png` (lesson set menu: "Lesson_1" label,
  heading "Basic Tutorial", entry "The Road to Touch-Typing", "Return", SELECT/OK help) and `menu-i18n-lecture-slide.png` (a lecture page: title bar, "Touch-typing is...",
  "Not looking at the keyboard", "Merits" list, SKIP help). The lesson *select* (film strip, "Lesson_N", speech-box captions) is in `lesson-select-montage.png`.
- Three layers of text: (1) **chrome**: "Lesson_N", SELECT/OK/SKIP help, title bars, "Return", YES/NO, "TRAINING IS OVER! RETRY?"; (2) **menu entries** (the lesson sets' lists);
  (3) **slide body**: the lecture pages, shown by the lesson scripts' `lesson_objects` text sprites (`lesevtbl`, scene n = lesson set n-1, see `docs/tod-parity/tutorial/README.md`).
  Plus the lesson select's speech-box captions ("This is a tutorial for you to master the key positions!", "You can't select this yet!").
- Existing machinery to reuse: `game::RenderLabel` (text from `lang/ui.atlas`, white with dark outline) + `AssetStore::SetGeneratedTexture` (the "Config mode" drum label,
  `src/port/scene/label_glyphs.h`, `docs/tod-parity/config-mode/SPIKES.md` "Drum label"), the editor's fit logic (`src/game/config_ui_text.h`: `TextWidth`, `Wrap`, `Truncate`,
  test `tests/config_ui_fit_test.cpp`), the active language (`TypingLanguageCode()`, `src/game/typing_language.h`) and the keycaps, which already follow the keyboard layout.
- The voice catalogue already holds German titles (all in `lang/voice-lines.json`; entry numbers are 1-based positions of the `de` rows):

| English (spoken in the voice lines) | German (entries) |
| --- | --- |
| The Road to Touch-Typing | Der Pfad zum Zehnfingersystem (97) |
| Left Hand Finger Training | Training für die Finger der linken Hand (98) |
| Right Hand Finger Training | Training für die Finger der rechten Hand (99) |
| Shift Special Keys | Sonderzeichen mit der Umschalttaste (100) |
| Mastering the Most Important Keys (+ Basic / Advanced Version, Final Test) | Die wichtigsten Tasten meistern - einfache / fortgeschrittene Version, Abschlussprüfung (106-108, 117) |
| Mastering the Normal Keys (+ ...) | Normale Tasten meistern (109-111, 118) |
| Mastering the Special Keys (+ ...) | Sonderzeichen meistern (112-114, 119) |
| General key test / Lesson 2 "Mastering the Key Position" | Allgemeine Tastenprüfung / Tastenpositionen meistern (115, 120) |

  The spoken titles are not always the sprite wording (e.g. "Basic Version" vs the sprite's own text): **the exact English text of every sprite still has to be read off the images.**

## Not known yet (do first)

- The exact text, size and colour variants of every text sprite: lessons 2 to 5 (`kList1..kList4`), lesson 5's six options, YES/NO pairs (0xC55/56, 0xC72/73), "Return", headings, the
  film strip's "Lesson_N" labels (0xC26, 0xC83, 0xCB0, 0xC82 "1st..5th"), the SELECT/OK/SKIP help (0xDA1 ...), "TRAINING IS OVER!", "RESULT" (0xCA6).
- Whether the lecture slide body is also sprites (likely: `lesson_objects` of `lesevtbl`) or drawn text; how many pages exist (the first lecture alone has several).

## Steps

1. **Inventory tool** (`tools/tutorial_sprites.py` or a debug flag of `tod`): list every sprite id the tutorial draws with text, with size, its selected/plain pair and a PNG crop of
   each, as a contact sheet next to a JSON skeleton. Read the English text off the crops by eye and fill it in. Output is the closed list translators work from.
2. **Catalogue** `lang/menu-strings.json`, same convention as `voice-lines.json`: one row per `(sprite id, language)` with `id`, `english`, `language`, `translation` (`"TODO"` = keep the sprite),
   `description` (where it appears), `max_width` (the sprite's width, a fit hint). Fill the German rows from the table above plus the new ones. A tool
   (`tools/menu_catalog.py`, like `voice_catalog.py`) adds missing rows for a new `--language` and never overwrites translations.
3. **Shipping format**: `lang/LANG.menu` (small text file, `ID<TAB>text`) next to `LANG.lang`, generated from the catalogue by a pack step, so nothing has to parse JSON at run time
   and a language can be added without a rebuild. Missing id or missing file = the original sprite (English), exactly like a missing voice file.
4. **Runtime**: `MenuLabel(id, selected)` in `src/game/` returns either the original sprite or a generated label texture for the active typing language; cache by (id, language, selected).
   Render with `RenderLabel` from `ui.atlas` (check coverage for the non-Latin languages first), match the original look as far as practical (bright green on black for the laptop screen;
   selected = the highlighted bar), shrink to fit the sprite's width as `PlanListRow` does. Route every `Spr(...)` of a text sprite in `world_tutorial.cpp` through it (tables first, then the
   scattered ones). Language change takes effect when the screen is entered (voice lines work the same way).
5. **Tests**: extend `config_ui_fit_test` (or a sibling) so every translated string fits its sprite box with the real atlas metrics; a unit test for the fallback (unknown id, TODO row, missing file).
6. **Docs for translators**: a section in `docs/VOICE-TRANSLATION.md` (or a new `docs/TUTORIAL-TRANSLATION.md`), mention in `lang/README.md` and in `docs/TOD-LANGUAGES.md`.
7. **Phase 2, slide body and speech captions**: same mechanism, bigger catalogue; the lecture pages need multi-line wrapping inside the script's text rectangle. Many pages repeat words that
   the voice lines already translate, but the written and spoken texts differ, so they get their own rows.
8. Keep checking the voice and menu agree on names (e.g. "Zehnfingersystem" vs the entry text), and re-run the in-game check in German.

## Decisions for the owner

- Phase 1 scope: entries + chrome only, or also speech-box captions? (Recommended: entries + chrome, captions and slides in phase 2.)
- Look: generated clean labels from `ui.atlas`, or imitate the original sprite style per kind (extra work per kind)? (Recommended: clean labels, tinted to the original colours.)
- Catalogue location: one `lang/menu-strings.json` (recommended, like the voices) or per-language `lang/LANG/menu.json`.
- Whether the pack step and the generated `lang/LANG.menu` files are committed (recommended: yes, they contain only translated text).

## How to take screenshots of the tutorial (works on a machine with the build and the game data)

`~/build/hotd2-linux/src/port/tod` is the `tod` target. Use a scratch directory with symlinks `game`, `scenes`, `lang` (to the repo's) and copies of the `hotd2re_*` / `*.typing.*` profile files,
then, on a private X server so the desktop is not disturbed (`Xephyr :268 -screen 1024x768 &`):

```sh
DISPLAY=:268 HOTD2_TUT_TRACE=1 ~/build/hotd2-linux/src/port/tod SCRATCH/game --typing --tutorial 1 --typing-reference ~/tod-work/bank-ext/tut.bank
```

- The first visit plays a 760-frame lecture before the menu appears; the window needs a click (`xdotool mousemove 500 400 click 1`) for keyboard focus; then
  `xdotool keydown Return; sleep 0.3; xdotool keyup Return` starts the highlighted entry. Capture with `import -window root shot.png`; crop the laptop with `convert shot.png -crop 620x470+202+175 +repage out.png`.
- `HOTD2_TUT_AUTO=1` types the prompts by itself so a whole lesson runs; `--tutorial N` selects the lesson set 1..5.
- Gotcha: do not `pkill -f` a pattern that also appears in your own command line; it kills the calling shell.
- `HOTD2_TUT_TRACE=1` prints the instructor frames and voice timing.

## Implementation notes (2026-12-01, branch `tutorial-menu-i18n`)

- **Change of approach for step 4:** the Configuration Mode screens (`src/game/config_ui_draw.cpp`, `config_ui_text.h`) draw their text live as glyph quads of `ui.atlas`
  (`ui::Text`, `TextCentered`, `Title`, `TitleBar`, `KeyHelp`, `Fill`, `Outline`) inside the very same tutorial laptop scene, and already replace sprite chrome that way (title bar, SELECT/OK/SKIP
  help with keycaps, list rows). So no generated label textures: `Spr()` in `world_tutorial.cpp` looks the sprite id up (`TutorialTextFor`, `src/game/tutorial_text.*`) and, when the active
  language has a text for it, draws a bar (selected: filled, black text; plain: outline, green text) / the title bar / plain text instead, shrunk to the sprite's box. Every `Spr` call site is
  covered without edits; a missing id or file keeps the sprite.
- **Inventory:** `tools/tutorial_sprites.sh FIRST COUNT PAGES OUT` (debug mode `HOTD2_TUT_SPRITES` + `HOTD2_TUT_GALLERY`) makes contact sheets of sprite ids; read 0xC1C..0xDE0 on 2026-12-01.
  The sheet's scale is 2x the 640x480 space (a 512x384 part of it is visible), so half-size montages of the sheet show px of the 640x480 space.
- **Catalogue / format:** `lang/menu-strings.json` (generated by `tools/menu_catalog.py`, which also holds the English inventory) -> `lang/LANG.menu` (`--pack lang`). 83 German rows.
  Rows marked "check" in their description were hard to read on the sheets.
- **Test:** `config_ui_fit_test` parses every `lang/*.menu` and checks the text stays >= 10 px in its box.
- **Lesson select (done):** title 0xD9B, the "Lesson_N" labels and the speech-box captions 0xCEE..0xCF4 are drawn by `TodLessonSelectFrame` with `ui::Title`, `ui::StripSelectorName` and `ui::StripCaption` (helpers shared with Configuration Mode's film strip). `play --tod-front --lessons` opens it directly; add `--width 640 --height 480` to see it uncropped.
- **Not done yet:** slide bodies (phase 2: multi-line sprites 0xC1C..0xC71), the left-panel help 0xDD9, and verifying the "check" rows in game.
