# `lang/` — typing languages and the name-glyph atlas

> ## ⚠ The `.atlas` files are generated, binary, and not editable by hand
>
> Every `*.atlas` file in this directory (and `names.map`) is **built by scripts in `tools/` from the language profiles (`lang/*.toml`), the word lists (`dict/`) and TrueType fonts**.
> If you change a language, a font, or the characters a name may contain, you must **rebuild** them (recipes below) and commit the
> result. Nothing builds them during a normal game build, and the game never needs the scripts at run time. The one exception is `fonts/`:
> words the player types in Configuration Mode are shaped at run time with the fonts there (`LANG.lang` `shape_*` lines, HarfBuzz; see `fonts/README.md`).
>
> | File | What it is | Built by |
> | --- | --- | --- |
> | `LANG.bank`, `LANG.lang` | word banks and letters of one in-game language | `tools/import_typing_language.py` |
> | `LANG.atlas` | glyphs of that language's letters / words (only languages that cannot use the game's letter models: Indic, Korean, Arabic family, Russian, Georgian, Chinese ...) | `tools/import_typing_language.py` (same run) |
> | **`names.atlas` + `names.map`** | glyphs for **record names** (Drill, final report, Boss mode): every non-ASCII character of every language, ~13,000 of them | **`tools/build_name_atlas.py`** |

The build is deterministic: with the same fonts it reproduces `names.atlas` and `names.map` byte for byte (checked with `cmp` on 2026-12-13,
run from this repository alone). If yours differ, your fonts differ from the ones used before.

> **Shipped languages are not rebuilt over `lang/`.** The importer writes the *base* of a language. The shipped files have since been changed: baked
> translations (`tools/bake_translations.cpp`), editor hot keys and `shape_*` lines in `LANG.lang`, and a later pass over the Korean and Indic atlases.
> Importing de, fr, ja, zh, vi, ru, ka, hi or ar reproduces their atlases, but `ko`, `ta`, `te`, `jv` and `bn` differ and the `.bank` / `.lang` of
> several languages lose later changes. Use the importer for a **new** language, or write to a scratch directory and compare.

> **Spoken tutorial lines** (the instructor's voice) are translated separately: `voice-lines.json` here and `docs/VOICE-TRANSLATION.md`.

## What you need

| Requirement | Why |
| --- | --- |
| This repository, used as the `TODI18N_DIR` argument of the scripts (`.` from the repository root) | the language profiles `lang/*.toml` and cluster tables `lang/*-clusters.txt`, the word lists `dict/LANG/`, and the modules the scripts import (`tools/todhanzi.py`, `tools/todakshara.py` and the `tod*.py` they use; copied from the todi18n-win project) |
| The original game's `tex/tod_boxetc.bin` (only for `import_typing_language.py`), e.g. `export TOD_BOXETC=game/tex/tod_boxetc.bin` | the button sheet that the Latin importer reads |
| **Python 3.11+** (uses `tomllib`) | both scripts |
| **Pillow built with libraqm** (`python3 -c "import PIL.features as f; print(f.check('raqm'))"` must print `True`) | shaping of Indic and Arabic text. pip's `Pillow` wheels include it; on Debian also check `libraqm0` |
| The fonts below, at exactly these paths | glyph shapes |

Fonts (the paths are fixed in `tools/build_name_atlas.py`, `tools/import_typing_language.py` and todi18n's `todakshara.py` / the `font =` line of the profiles):

| Font | Path | Used for |
| --- | --- | --- |
| DejaVu Sans | `/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf` | Latin, Cyrillic, Georgian, Arabic family, Vietnamese |
| Droid Sans Fallback | `/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf` | hanzi, kanji, kana |
| FreeSerif / FreeSans | `/usr/share/fonts/truetype/freefont/` | Urdu / Punjabi, Devanagari, Bengali, Marathi |
| NanumGothic | `~/.local/share/fonts/NanumGothic.ttf` | Hangul |
| Noto Sans Telugu, Tamil, Javanese (Regular) | `~/.local/share/fonts/NotoSans{Telugu,Tamil,Javanese}-Regular.ttf` | those scripts |

A missing font does not stop the build: `build_name_atlas.py` falls back to the next font and prints
`no glyph for N characters` plus the Unicode block of the missing ones. **Read that line** — a jump in N means a font was not found.

## Rebuild the name atlas (`names.atlas`, `names.map`)

```sh
python3 -I tools/build_name_atlas.py . lang
```

Takes ~10 s. Expected output today: `13007 glyphs, 2048x8192, 7157607 bytes; no glyph for 35 characters` (the 35 are Georgian Mtavruli
capitals and a few unassigned code points, which names refuse).

What goes in (edit `build_name_atlas.py` to change it):
- every non-ASCII letter of every `lang/*.toml` (both cases, aliases), rendered with that profile's font;
- Latin-1, Latin Extended-A, Latin Extended Additional (Vietnamese);
- hiragana / katakana, JIS level 1 kanji, the `gb`, `big5` and `wu` hanzi sets of todi18n, 2,350 KS X 1001 Hangul syllables.

ASCII is **not** in the atlas; the name boxes draw it with the game's own fonts. A name cell holds one code point drawn on its own, so
Indic signs are unshaped and Arabic letters appear in their isolated form.

The atlas must stay **at most 8192 x 8192** (the loader refuses larger). It is 2048 x 8192 now, i.e. full: to add characters, shrink
`SIZE` / `HEIGHT` at the top of the script (currently 30 / 36 px) or split the atlas.

## Run-time shaping data (`shape_*`, `rtl_letter`, `form` lines of `LANG.lang`, `fonts/`)

A word the player typed in Configuration Mode is not in the shipped banks, so the importer's pre-shaped glyphs (`@` / `&` lines) do not
cover it. Akshara languages (hi mr bn te ta jv ko) carry `shape_font`, `shape_lang`, `shape_style` and `shape_class` lines: the game cuts the word
into aksharas by those classes and renders each new cluster with HarfBuzz into glyphs appended to the atlas. Joined scripts (ar arz apc fa ur pa)
carry every shape of every letter (`rtl_letter`, `form`), so a new word just picks the glyphs. The importer writes these lines itself; to add them to an
already imported akshara language without re-importing: `python3 -I tools/add_typing_shape_info.py . lang hi mr bn te ta jv ko`.
Check: `typing_shaper_test` (shapes shipped words again and compares them with the importer's glyphs).

## Rebuild a language (`LANG.bank`, `LANG.lang`, `LANG.atlas`)

```sh
export TOD_BOXETC=game/tex/tod_boxetc.bin
python3 -I tools/import_typing_language.py . LANG /tmp/LANG-out      # a scratch directory, then compare with lang/ and copy what you want
python3 -I tools/import_typing_language.py . LANG lang              # only for a NEW language (add lang/LANG.toml and dict/LANG/ first)
```

The importer runs `tools/builddict.py` to build the word lists and keeps only the banks whose size matches the port's tables
(`src/game/typing_word_data.inc`). Its header comment documents the `.bank` / `.lang` text formats.
After importing languages, rebuild `names.atlas` too if the letters of a profile changed.

## Editor data in `LANG.lang` and the other files of `lang/` (Configuration Mode)

| Item | What it is |
| --- | --- |
| `editor_delete HEX WORD`, `editor_reset HEX WORD` | the key (code point in hex) that Delete / Reset use in the editor on that language's keyboard, and the word it comes from (informational, for native-speaker fixes). Without the lines the keys are `d` / `r`. Present in ru ka ar arz apc fa ur pa hi mr bn te ta jv ko. Test: `editor_hotkey_test lang` |
| `LANG.keycaps` | key-label bitmaps for scripts the stroke font cannot draw (`tools/make_keycaps.py`) |
| `ui.atlas`, `ui.map` | the editor's text (Liberation Sans Narrow, `tools/build_ui_atlas.py`) |
| `flags/*.png`, `flags/CREDITS.md` | film-strip flags (`tools/fetch_flags.py`), menu icons, and the key icons `key-enter/left/right/backspace.png` |
| `icons-src/*.svg` | sources of the key icons (Bootstrap Icons, MIT); rasterise with `sh tools/make_key_icons.sh` (needs inkscape) |
| `label-f.png` | the f of the drum label (`tools/make_label_f.py`; the Caslon font itself is never shipped) |
| `flags/credits-port.png`, `flags/credits-config-mode.png` | the credits headings "PORT" and "CONFIG MODE": 512 x 32 pictures in the look of the original headings (`tools/make_credits_headings.py`, Caslon Antique Bold; the font itself is never shipped) |
| `keys.json`, `LANG.keys` | the stable key of every string of the game, and of the shipped pool words of a pack (`tools/make_key_registry.py`; see `docs/DICTIONARY-KEYS.md`) |

All atlases are uploaded with a transparent 1-texel gutter around every cell (`GlyphPackLevel`, `src/game/glyph_mip.*`); the files themselves stay tightly packed.
Overview of the feature: `docs/tod-parity/config-mode/README.md`.

## Check the result

```sh
cmake --build BUILD --target typing_language_test && BUILD/typing_language_test lang   # loads every language, the name atlas, name editing
cmake --build BUILD --target typing_drill_test && BUILD/typing_drill_test               # name round trip through the Drill records
```

Then look at it: start the game, finish a Drill or Boss run to reach a name entry, and type with a non-Latin keyboard layout.
How the game uses these files (loading, input, drawing, storage) is in `docs/TOD-LANGUAGES.md`, section "Record names in any script".

## Packaging

The game reads `lang/` from its working directory (next to `game/`). `names.atlas` is loaded only when a name is shown or typed
(it expands to ~64 MB of RGBA texture then). Without `names.*` the name entries still work for ASCII.
