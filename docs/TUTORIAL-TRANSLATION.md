# Translating the tutorial's menu texts

The tutorial's menu texts (lesson set menus, title bars, option rows, result screens) are English *pictures* in the game data. A language can replace them with live text:

1. Run `python3 tools/menu_catalog.py lang/menu-strings.json --language XX` (XX = the language code of `lang/XX.lang`). It adds a `"TODO"` row for every text sprite; existing translations are never touched.
2. Edit the `translation` of the rows in `lang/menu-strings.json` (`english` is the text on the picture, `description` says where it appears, `width` is the box in px the text must fit, it shrinks automatically down to 10 px).
   A row left at `"TODO"` keeps the English picture.
3. Run `python3 tools/menu_catalog.py lang/menu-strings.json --language XX --pack lang` to write `lang/XX.menu`; the game reads it when that language is active (no rebuild).
4. `config_ui_fit_test lang` checks that every text stays readable in its box.

Rows marked "check" in their description were hard to read where pictures overlap; confirm them in the game. Lecture slide bodies are not translatable yet (the lesson select's speech boxes are) (see `docs/TUTORIAL-MENU-I18N-PLAN.md`).
Use `tools/tutorial_sprites.sh` to make contact sheets of the sprite ids.

## Lecture slides

The lecture pages (rows with kind `slide` / `slidec`, descriptions "Lesson N lecture ...") are paragraphs: write them as one text, the game wraps it to the box
(shrinking the font when it is too long; keep it about as long as the English). `\n` (as in the English text) forces a line break, `[F]` draws a keycap with that letter,
so keep `[F] [J]`-style words as they are (the letters of the sprites' key rows stay Latin). `slidec` centres the lines of the block, `slide` left-aligns them.

## Key help labels (left panel)

Rows with ids 1001..1005 (SELECT:, OK:, SKIP:, Delete a Letter:, Start the Lesson:) are not sprites: they are the labels left of the keycaps. Only about 60 px are free there.
The game shrinks a label to 12 px, then wraps it into two rows (at spaces, after a `-` and at a soft hyphen U+00AD, which shows a hyphen only where the line breaks,
e.g. `Über<U+00AD>springen:`). Keep labels short or give long words a soft hyphen; the fit test checks two rows of 60 px at 10 px.

