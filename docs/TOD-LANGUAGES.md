# TOD languages in the port (session s10, 2026-11-08)

Goal (user, 2026-11-05, TOD-PARITY-PLAN.md 6b): the cpp TOD build lets the player pick the language in
Options -> Language, with the languages of the patched original (`~/projects/todi18n`, 31 of them). The Options row
exists (`world_tod_menu.cpp`, `todScreen == 3`, row 8, value text is the literal `"English"`) but does nothing.

## How todi18n does German (the reference)

A language is `lang/de.toml` + `dict/de/`. Three artefacts:

1. **Word banks.** `tools/builddict.py build dict/de OUT --lang de` writes the same `Z000L010.bin`... file names as the
   game, 415 files for German. Records are `(value, text, glyphs)`; the text uses ASCII only. The five extra letters
   *take over the code of an ASCII character the language does not need*: `ä Ä ö Ö ü Ü ß` are stored as `# $ @ / % & *`
   (the "cell" in the toml). `[aliases]` (ẞ -> ß) and `[ascii]` (ä -> ae, for keyboards that cannot type it) are
   input-side rules.
2. **Font.** `todfont.py` redraws those 7 cells of the word-font texture (`tod_boxetc`) as ä ... ß.
3. **Input.** The exe patch reads keys as Unicode (`ToUnicodeEx`), maps the typed letter to the cell code, accepts the
   case partner (`case = "Ä"`) and the ASCII spelling.

Everything else (scoring, word selection, modes) is unchanged. So the language layer is "different bank contents + a
code <-> glyph/key table", nothing more, for every Latin-script language.

## What the port has

| Piece | Port | Consequence |
|---|---|---|
| Words | compiled in: `typing_word_data.inc` (`kWords`, `kBanks`: 488 banks + 3 builtins), read through `TypingWords(bank)` / `FindTypingWordBank` in `typing_words.cpp` | one choke point; a language = another record table behind it |
| Glyphs | **3D models**: `kGlyphModels[c - 32]` (world_typing_hud.cpp:15), one raw model id per ASCII char, widths from `Letter()` | no texture cell to redraw; `ä` needs a model |
| Keys | `TypingCharacterFor()` (play.cpp:132) -> `char`; `layoutChar` is `char` and is zeroed for anything >= 127 (platform_sdl.cpp:527) | Unicode must be passed through |
| Settings | `typingOptions` in the profile/settings files | add a `language` key |

Bank overlap: German covers 414 of the port's 488 names. Missing (fall back to English, which a German keyboard can
type): `ZB01L*` boss names, `ZE00L101-110`, `ZE02L101`, `ZE04L248-287`, `ZE05L177-188` and the builtin `KEYS`, `SHORT`,
`ABBREVIATIONS` banks; one extra German bank (`ZE01L199`) has no port counterpart. The port's data is the UK edition
(TOD-DIFFERENCES.md), todi18n's the US one, so German banks must be matched by *name*, not index; count and order of
records inside a bank can differ and must be checked per bank (modes that depend on record order: quiz question ->
answer pairs).

## Plan for German

1. `tools/import_typing_language.py LANG DICTBUILDDIR OUT` : read the built `Z*.bin` (XOR 0x41, triple table), emit a
   runtime file `lang/LANG.bank` (name -> records, text in cell codes) plus a small `LANG.lang` (menu name, letter
   table: codepoint, cell code, base letter, marks, case partner, ASCII spelling). Runtime file, not `.inc`, so 31 languages do
   not bloat the executable.
2. `typing_words.cpp`: active language -> `TypingWords()` returns the language's bank when it has one for that name,
   else the English one. Switch applies on the next word fetch; no state to migrate.
3. Glyphs: `Text()` asks a `GlyphFor(code)` that consults the language table first. Diacritic letters = the base
   letter's model + the model of `.` (7075) twice, scaled, drawn above (width/left from the base). `ß` has no base
   model; first cut = narrow `B`-like composition from `f`+`s`... or a generated mesh (see Hindi, same mechanism).
4. Input: `layoutChar` -> `char32_t` (SDL3 keycodes already are Unicode code points), `TypingCharacterFor` maps
   code point -> cell code through the language table (case partner accepted, `[ascii]` spelling as fallback).
5. Options row 8: cycle `English, Deutsch, ...` from the installed `lang/*.lang`, save in settings.
6. Test: `--tutorial N` / drill with `language=de`, German layout, screenshot of the word box and a typed `Über`.

## Hindi (and the other non-Latin scripts): complexity

todi18n needs three more mechanisms for it (`lang/hi.toml`, `tools/todakshara.py`):

- **Two lines per word.** The shaped text (one glyph per akshara = consonant cluster + vowel sign) is drawn *above*
  the code-point-by-code-point letter line. The game's Japanese kanji font records (`font.bin`, 24x24) supply the
  shaped glyphs; clusters come from `lang/hi-clusters.txt` (290 entries).
- **52 letter cells** holding one Devanagari letter each (all A-Z, 0-9 and symbols), typed on the InScript layout.
- A TrueType render of every glyph into the font textures at install time.

In the port that does not transfer: the letters are 3D extruded models, there is no kanji font bank, and there are only
~95 model slots. What is needed instead, in order of cost:

1. **A 2D/textured glyph path for the word poster** (new, shared by *all* non-Latin scripts): glyph atlas from a
   bundled OFL font (Noto Sans Devanagari; system fonts via `UiFont` are not guaranteed), a quad "model" in the
   poster's depth/tint/shatter pipeline (`Model()` -> `w.Draw`). This is the big item - the poster shatter, typed
   tint and per-letter placement all assume models.
2. **Shaping**: either ship the pre-shaped akshara list per word (as todi18n does, no HarfBuzz at runtime), or add
   HarfBuzz. The first needs the builder tool to emit the cluster segmentation into the bank file.
3. Two-line poster layout (reference line above, typed line), word box sizing from akshara widths.
4. Per-language letter tables of 50+ entries and InScript/IME input (Unicode keycodes from SDL work for layout-typed
   scripts; Arabic/CJK need a different story: RTL draw order, pinyin).

Estimate: German ~ a day (data importer + glyph composition + Unicode input + options); first non-Latin script
~ a week, almost all of it the textured glyph path and two-line poster; each further script after that is data
(bank + font + cluster list) plus layout quirks (RTL for Arabic/Persian/Urdu, pinyin/romaji line for CJK).
**Recommendation:** build the German path so the glyph lookup already goes through `GlyphFor(code)` returning
"model" or "atlas quad"; Hindi then only adds the second kind.

## Status: German works (s10, 2026-11-08)

Done and tested on `:88` (Arcade chapter 1 with German words, Options row, real German keyboard via xdotool):
- `tools/import_typing_language.py ~/projects/todi18n de ~/s10-work/lang` writes `lang/de.bank` + `lang/de.lang` (410 banks kept;
  ZE01L199 and ZE07* dropped: the port's counts differ and those banks pair/index records). Files go in `lang/` next to `game/`.
- `src/game/typing_language.{h,cpp}`: runtime loader, `TypingWords(bank)` uses the language bank when it has one (else English),
  `TypingLanguageFold` (Ä folds to ä, used by the typing controller and the Drill), `TypingLanguageCell(codepoint)`.
- Input: `Event::layoutCodepoint`; with a language active `TypingCharacterFor` types on the OS layout and returns the cell
  character (ä -> `#`); the ASCII character used as a cell cannot be typed as itself. xdotool with `setxkbmap de`:
  ä ö ü ß and shifted capitals all typed with 0 errors.
- Glyphs: `GlyphShape()` in `world_typing_hud.cpp` -> base model; umlaut dots = two scaled `.` models (constants
  `kCapitalMarkHeight` etc.). `Säge` looks right.
- Options -> Language cycles English + installed languages (menu name from the .lang), saved as `language=` in `<save>.typing.ini`, applied at start.

Added later the same day: ASCII spelling (ae/oe/ue/ss typed on a keyboard without the key; `Entry::asciiStep` in the typing
controller; tested with a US layout, 0 errors), the Drill uses the German words and posters (checked in Typing speed 1), `lang/de.*`
is committed in the repo root (regenerate with `python3 -I tools/import_typing_language.py ~/projects/todi18n de lang`;
the game reads `lang/` from its working directory, next to `game/`). Sharp s stays the narrowed `B` model (an `f` over an `s` read as "fs").

Known gaps: quiz/choice screens and result text not checked visually; 73 port banks have no German version (boss names, ZE04 248-287,
ZE05 177-188, builtin KEYS/SHORT/ABBREVIATIONS: English, typable on any layout); ZE07 drill banks and ZE01L199 are not imported
(record counts differ); no packaging of `lang/` for the `tod` release yet; other languages not imported yet (the importer is
language-generic for Latin-script profiles with `marks`, but only the diaeresis mark is drawn).

## French (s10, later the same day)

`python3 -I tools/import_typing_language.py ~/projects/todi18n fr lang` -> `lang/fr.*` (todi18n's French is still the 20-bank test pool; everything else
stays English). French exercises what German did not:
- **Marks drawn from ASCII models** (`world_typing_hud.cpp`): acute = the `/` model scaled, grave = the `-` model turned (a mirrored or
  negatively scaled model draws nothing; `Model()` got a `roll` argument), circumflex = both, cedilla = `,`, dotless i = the `l` model
  shortened, `parts:oe` = o and e narrowed side by side, `narrow` = ß. The backslash model is a yen sign, do not use it. Marks are small:
  tune `kAccentScale`, `kLowerMarkHeight` etc. at the top of the file if they read badly.
- **Input now goes through SDL text input** while a language is active (`play.cpp`, Text events; key presses only feed the numpad): AltGr
  and dead keys work. Without an input method (Xephyr) SDL delivers `^` and `a` as two texts, so `typing_language.cpp` composes them
  (`TypingComposeDeadKey`, table `typing_dead_keys.inc`). Tested on the `fr` layout: é è ç à ù direct, ê â î ô û ë ï ü by dead key, œ as `oe`: 0 errors.
- Cells are digits and punctuation in French, so the language takes those ASCII characters' own cells (TypingLanguageReserved). They stay typable:
  `TypingLanguageCell` returns the character with bit 7 set (French `1` = byte 0xB1) while an overlay language is active. The HUD draws such a cell
  from the game's own ASCII model (no language letter), and `DictionaryCellsToText` / `DictionaryMeasure` mask the bit back, so the stored text is plain `1`.
  The control socket's `state` JSON escapes these bytes as `\u00XX`. Verified in the editor (60+ French entries with digits and symbols); typing them in a
  running game (keyboard to cell, e.g. the frog drill) is not verified.
Not done: capitals typed with Shift+dead key were not tried (É À Ç are one cell each; the lower-case key is accepted).

## All Latin-script languages (s10)

The importer is language-generic, so every Latin profile of todi18n is one command: `for l in de fr it es es-MX pt pt-BR ro tr ha yo; do python3 -I tools/import_typing_language.py ~/projects/todi18n $l lang; done`.
Marks now drawn (`world_typing_hud.cpp`): diaeresis, acute, grave, circumflex, tilde (two short strokes), breve (a bracket on its side), dot above/below,
cedilla, comma below, dotless i, hooks (Hausa, an apostrophe over the letter), turned (inverted ? and !), `parts:` (oe), `narrow` (sharp s).
Checked on a gallery language (all marks on one poster): readable but small. `tests/typing_language_test.cpp` loads every `lang/*` and checks the tables.
Not checked in game with real dictionaries: it es es-MX pt pt-BR ro tr ha yo (they load and use the same code paths; their todi18n pools are 20-bank
test pools, Hausa/Yoruba only 6-7 banks). Turkish I/i: the dotted capital folds to plain `i`.

## Hindi (s10): the first non-Latin script, works in Arcade

`python3 -I tools/import_typing_language.py ~/projects/todi18n hi lang` -> `lang/hi.bank`, `hi.lang`, `hi.atlas` (2 MB raw alpha).
The complexity estimate above held: the glyph path was the work; the rest is data.
- **Importer** (`Atlas` in the tool): renders every letter cell and every akshara (todakshara's regex over the Devanagari text recovered from
  the cell codes, HarfBuzz via Pillow raqm, FreeSans) at 56 px into one shelf-packed alpha atlas (`HGL1` file: size, glyph rects, pixels);
  signs on their own are drawn unshaped and centred (no dotted circle). The bank gets an `@ glyph:start ...` line after every record
  (`TypingWordRecord::glyphs` stays the text; the loader keeps a text -> aksharas map). `KEYS`, `SHORT`, `ABBREVIATIONS` are made from the
  language's own pool, because the English built-ins use the ASCII letters Hindi has taken as cells (and would be untypable).
- **Runtime** (`typing_language`): `TypingLanguageAtlas()`, `TypingLanguageCellGlyph()`, `TypingLanguageAksharas()`.
  `world_typing_hud.cpp` `GlyphText()` replaces the letter models while an atlas is loaded: the yellow reference line is the shaped aksharas,
  each centred over the cells it covers, the white typed line one glyph per cell; both are pushed to `WorldHud::glyphs` at the poster's
  projected screen position (`320 + focal*x/-z`) and play.cpp turns them into sprite quads of the atlas (like `UiFont`). Tuning:
  `kGlyphEm`, `kGlyphBaseline` in `world_typing_hud.cpp`. Poster width = one cell per code point.
- **Input**: InScript (`setxkbmap in deva`) types code points through key presses: plain X11 only delivers Latin-1 text, so `play.cpp`
  now also reads a key whose layout character is outside ASCII (`Event::layoutCodepoint`) and drops the matching text event
  (`g_suppressText`); an input method that delivers the text works as before. ASCII letters that are cells in the language are refused.
- Tested: arcade chapter 1 on `:88` with the real pool (short words, a 40-code-point sentence filling the poster) and 10 words typed with
  the InScript layout, 0 errors. Not done: Drill/quiz screens and the result texts in Hindi, rank/other 2D text, `vkbd`-free input on Windows,
  compressing `hi.atlas`, the other akshara scripts (bn mr te ta jv ko are the same importer path with their `script`), RTL scripts (Arabic,
  Persian, Urdu: needs right-to-left placement and joined shapes), CJK (reading line).

## Akshara scripts: Bengali, Marathi, Telugu, Tamil, Javanese, Korean (s10)

Same importer path as Hindi, one run each (`for l in hi bn mr te ta jv ko; do python3 -I tools/import_typing_language.py ~/projects/todi18n $l lang; done`).
The atlas file is now `HGL2` (zero-run compression, 220-350 KB each instead of 2-8 MB). Korean: the syllable blocks come from todakshara's `show`,
and the profile's `[keys]` table (Latin key -> jamo of the 2-set layout) is exported as `key` lines: `TypingLanguageKeyCell()`, so a US keyboard types
Korean without an IME. `KEYS` for the built-in banks is the first 26 letters of the profile.
Tested on `:88` with real layouts (`setxkbmap in ben|deva|tel|tam`, `id javanese`, Korean through the US keys): each language 9 words typed, 0 errors,
and screenshots of every language show the shaped words over the letters. Noto fonts for Telugu/Tamil/Javanese and NanumGothic come from todakshara's list.
Same open items as Hindi (Drill/quiz screens, result texts, the English built-ins SYMBOL_KEYS/NUMBER_KEYS/HOME_KEYS).

## Right to left, joined scripts: Arabic, Egyptian, Levantine, Persian, Urdu, Punjabi (Shahmukhi) (s10)

`importer ... ar arz apc fa ur pa lang`. todi18n needed two cells per letter plus a connector stroke; with an atlas none of that is needed:
- Importer (`prof["rtl"]`): the word's letters are recovered from the cell codes (the lower-case cell = joined to the next letter), each is given the
  joining form its neighbours demand (initial/medial/final/isolated by simple dual/right-joining rules, hamza joins nothing) and rendered with
  `ZWJ` around it, stretched to a cell-wide box (joining forms touch the cell edges, a one-sided join is pushed to its side): `Atlas.add_joined`.
  The bank gets `& g g g ...` after every record: the glyph of each character. The atlas holds a few hundred letter forms (70-120 KB), no whole words.
- Runtime: `.lang` has `rtl 1`; `GlyphText()` mirrors the cell order (first letter at the right edge of the poster) and draws both the yellow reference
  line and the white typed line from the forms list, each letter filling its cell. `TypingLanguageForms()`.
- The lam-alef ligature is not drawn (the pools avoid it), as in todi18n. Tested visually for ar and ur (أسد بطة / شهر بہن گئی); typing uses the same
  text path as Hindi (the test checks upper/lower cell folding), the real `ara`/`pk` layouts were not driven because xdotool cannot press legacy Arabic keysyms.

## Chinese, Cantonese, Wu, Japanese, Vietnamese, Russian, Georgian (s10) - all 31 languages of todi18n are in

- **Hanzi / kana / Vietnamese** (`zh yue wuu ja vi`): the typed word is Latin (pinyin, Jyutping, romaji, Telex), the characters shown above are in a hidden
  block after the word's text in todi18n's bins. The importer reads that block (start, end, Shift-JIS code of the glyph; table inverse via
  `todhanzi.sjis_table`, `todviet.sjis_table`, cp932) and writes `@ glyph:start:end ...`; the atlas (DroidSansFallback / DejaVu) has one glyph per
  character used (ja 2 MB, zh 1.3 MB, yue 0.9 MB, wuu 0.2 MB, vi 60 KB; 64 px boxes for hanzi). `.lang` gets `reference_only 1`: only the yellow
  reference line is glyphs (`GlyphText` for words that have them), the white typed line and the Latin letter widths stay the normal models.
  Hanzi keep their shape (at most 2.5 cells wide, centred over their syllable). Homophones: the game finds a word's glyphs by its text, so two
  records with the same pinyin and different hanzi keep the first (zh dropped 1 file's worth, the count is printed by the tool).
- **Russian, Georgian** (`scale = "font"`): plain glyph mode, every letter cell is one DejaVu Sans glyph; the punctuation that stays ASCII gets its own
  glyph in every glyph language (`add_ascii`).
- Tested visually: zh (桃子/taozi), ja (社債/shasai, 印紙, 駄目), vi (mặt over mawtj), ru (мир луг юла), ka. Typing not driven for ru/ka/zh/ja/vi with real
  layouts (Latin keys for the four reading languages = the normal path); `typing_language_test` loads all 31 files.
- Packaging: `lang/` is ~16 MB now; the loader reads only the language the player selected.

## Vietnamese entries in Configuration Mode (2026-12-11)

vi is a reference-line language like ja / zh, with one difference: in Telex the tone key ends the syllable and belongs to no letter
(`mặt` is typed `mawtj`: m 0..1, ặ 1..3, t 3..4, the `j` in no span; spaces are in no span either). The pack has always been built
that way (`todviet.layout` in todi18n), but the editor had no `vi.map`, so vi entries could not get letters.
- **Data:** the importer appends every Vietnamese letter (`todviet.letters()`: ASCII letters, every vowel with every tone in both cases, đ Đ, digits, typed punctuation)
  to `vi.atlas` without moving the shipped glyph ids, writes `vi.map` (208 symbols) and `telex 1` in `vi.lang`. `vi.bank` is unchanged.
- **Rule:** `DictionaryTelex` (`typing_dictionary.cpp`) is the C++ copy of `todviet.layout`. Telex symbols must be exactly that layout,
  checked on import (`SymbolsToSpans`) and in the editor, so the text is fully determined by the letters (no same-reading entries).
  The game accepts one spelling only: an entry stored as `mawtj` is not typed `matwj`.
- **Editor:** step 1 the letters (IME, picker or keyboard; a combining tone or letter mark joins the letter before it, a space separates
  words), step 2 shows the derived Telex; another spelling is refused with "X is typed Y". No Split step.
- **File:** `{ "text": "traf suwax", "symbols": ["t:0:1", "r:1:2", "à:2:3", "s:5:6", "ữ:6:8", "a:8:9"] }`. Decomposed letters
  (`u` + U+031B + U+0303) are composed on import (NFC, see DICTIONARY-KEYS.md "Normal form").
- Tested: `config_symbols_test` (layout, composition, editor flow, export / import of shipped and new words). Not checked in the running game yet.

## Record names in any script (done 2026-11-09, session s18)

The three name entries (Drill record, final report, Boss mode time) take what the OS layout types, in any script, and store it as UTF-8;
a cell holds one code point (5 cells Drill / final, 3 Boss). Old record files stay readable (ASCII is valid UTF-8).
- **Glyphs:** `lang/names.atlas` + `lang/names.map` (made by `tools/build_name_atlas.py TODI18N lang`, ~7 MB, 2048x8192 alpha): every non-ASCII
  letter of the todi18n profiles (both cases), Latin-1 / Extended-A / Vietnamese, kana, JIS level 1 kanji, the gb / big5 / wu hanzi sets and 2350
  Hangul syllables. ASCII keeps the book fonts. Loaded on first use (`TypingNameAtlas()`, `typing_language.cpp`), independent of the active language.
  Drawn as `hud.glyphs` quads with `names = true` (`NameAtlasGlyph`, `world_typing_drill_name.cpp`; `play.cpp` binds a second texture).
- **Input (`play.cpp`):** while a name is open letters come from SDL text events; a key whose character is outside ASCII is read from
  `layoutCodepoint` (plain X11 only delivers Latin-1 as text), and its text event is skipped. Dead keys compose as in the typing path.
  Only Backspace / Enter / Escape are keys. Helpers: `typing_names.h` (`NameEdit`, `NameValid`, UTF-8 decode).
- **Storage:** Drill `TypingDrillResult::name` and final `TypingFinalEvaluation::name` are 21 bytes; `RankEntry::text[13]` carries the Boss
  name (`<save>.typing.bosstimes` is now score + 13 bytes). Displays: Drill name popup, Drill ranking table (`LayoutText`), final popup, Boss
  name field and `Name()` in the rank screens.
- **Verified by running:** Boss name field and Drill popup + Drill ranking table with a Russian layout and ñ (Мирñ saved and shown).
  Unit tests: `typing_drill_test` (round trip, invalid UTF-8), `typing_language_test` (atlas, `NameEdit`).
- **Not verified / limits:** the final-report popup and the Boss rows of the rank screens (same helpers, not reached); CJK / Indic keys through
  a real IME; an Indic or Arabic name is drawn per code point (signs unshaped, Arabic isolated forms, RTL names read left to right); hanzi
  beyond the game's sets and Georgian Mtavruli have no glyph and are refused; the score registration form (name / age / occupation, 12 chars)
  and the online username prompt are still ASCII. `ctl.py autotype` now also types the Drill's zombie words (`PortTypingDrillPrompt`).

## Latin letters = todi18n's font cells (s24, 2026-11-10)

The model-composed extra letters (narrowed B for sharp s, small marks) are gone. For every Latin profile the importer runs todi18n's own
`todfont.build` on the original `tex/tod_boxetc.bin` (env `TOD_BOXETC`, default the RIP copy in `~/tod-work`) and stores each extra letter's
13x16 cell as an alpha atlas `lang/LANG.cells` (1 px transparent border, no enlargement: the GPU filters it like the game does).
`LANG.lang` gets `glyphcell CELL ID` lines + `overlay ...`; `Text()` (world_typing_hud.cpp) draws such a letter as a 2D quad
(`GlyphDraw::overlay`, `TypingLanguageOverlayAtlas()`) instead of models. Constants `kCellHeight/kCellBase/kCellShift` were fitted by drawing
the overlay (magenta) over the base letter's model with `TOD_CELL_DEBUG=1`; models are centred on the letter's x.
Regenerate: `for l in de fr it es es-MX pt pt-BR ro tr ha yo; do python3 -I tools/import_typing_language.py ~/projects/todi18n $l lang; done`.
Also fixed: the Drill runs a second World whose `hud.glyphs` were never forwarded (`PresentTypingDrillGame`), so every glyph-atlas
language (Hindi ...) drew NO word text in Drill; it is forwarded now. Checked visually: de (ä ö ü ß), fr (é è À), ru in Drill.
Not done: the glyph-atlas languages (ru ka hi ar ...) still use the port's own high-resolution DejaVu / Noto renders, not todi18n's 13x16 cells.

## Configuration Mode and banks the packs do not ship (s45, 2026-11-12)

Packs ship only some of the 497 banks (de 410, hi/ar/ko 23, zh 24, the rest 6-20; the Z000 pools plus KEYS / SHORT / ABBREVIATIONS for non-Latin packs). A missing bank is read
from the built-in English text. Since s45 the editor lists those banks for every language, marked "not translated" (yellow, `EN`), and an edited copy in the user's override
file replaces the fallback in the Drill, Arcade, Boss and quizzes. Native-speaker checks are still missing for the pools of ro, es-MX, wuu, yue, ar dialects, mr, te, ta, jv,
ka and for the Delete / Reset letters of the editor (`lang/LANG.lang` `editor_delete` / `editor_reset`). See `tod-parity/config-mode/README.md`.

## Placeholder banks (s63, 2026-11-15)

A glyph-script pack (apc ar arz bn fa hi jv ka ko mr pa ru ta te ur) used to leave the story and quiz banks to the built-in English text, which the
game then drew through the language's cell table: "Fruit Fly Salad" showed as Cyrillic or Arabic noise in Arcade chapters 3/4/6 and the quiz bosses.
`tools/make_placeholder_banks.py LANG...` appends the missing banks of the families the game draws at random (ZE01 quiz, ZE03, ZE04, ZE05, ZE06: 449
banks; found with `TOD_BANKLOG=1`, Arcade 1-6 + Boss rush in warp mode) with the English record count / measures / flags and words of the pack's own
Z000 pools of about the English length (their `&` / `@` glyph lines come along). Header: `bank NAME COUNT placeholder`.
- The game plays them. The editor treats a placeholder bank like a bank the pack does not ship: listed "not translated", 0 %, English source shown and
  exported (`fallback`), `Reset` goes back to the placeholder. A real translation replaces the bank (delete the placeholder bank and its header).
- Rerunning the script drops old placeholder banks first; banks the pack really ships are never touched. Deterministic per language and bank.
- Not covered: the key-set banks (HOME_KEYS NUMBER_KEYS SYMBOL_KEYS ZERO_KEYS: English keys by design), ZB01/ZE00/ZE02/ZE07/STAFF (not read in Arcade or Boss),
  Latin-script languages (English draws fine) and the reference-only ones (zh ja yue wuu vi: the white line is English, no garbage).
- The quiz text is nonsense (random pool words), only the structure (question, 8 right answers, 10 wrong) is right.
