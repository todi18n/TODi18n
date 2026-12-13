# Configuration Mode: plan (session s26, 2026-11-11) - design record; the feature is built, see README.md

Goal (user): a new top-level menu entry "Configuration Mode" in which players edit the typing word lists of every
language selectable in Options -> Language, and share them as files (import / export). Editing happens in the game;
files exist for sharing.

Status (2026-11-12): **built.** This page is the original design and the owner's decisions; `README.md` (same folder) says what exists now and
`SPIKES.md` logs what was built and measured. Where they differ, the later text wins (e.g. every language lists all 497 banks since s45, the keyboard follows
the language since s46). Items marked **[verify]** / **[decide]** below were resolved while building.

## 1. Screen flow

```
Menu drum:  Arcade, Original, Tutorial, Drill, Boss, Rankings, Options, Password Entry, Network  (+ Configuration Mode)
 -> A. Language select      film strip, one entry per selectable language (English first), title = English name
     -> B. Language menu    film strip: Edit wordlists / Import wordlists / Export wordlists
         -> Edit wordlists  -> C. Editor (laptop layout)
         -> Import          -> system file-open dialog, then a result message
         -> Export          -> system folder dialog, writes todi18n-<code>.json
```
Esc steps back one level everywhere (editor: see 3).

### A / B: film strips
Reuse the lesson-select film strip (`TodLessonSelectInit/Frame`, `world_typing_drill_visuals.cpp`, `todScreen == 5`),
which is the same layout as Drill and Boss select. Needed generalisation: it is built for 5 fixed lessons with sprite
icons/labels from the original. Configuration needs a variable number of entries (English + ~31) with **text titles**
drawn by `Text()` instead of pre-rendered label sprites, and no unlock logic. Plan: extract the strip into a small
data-driven component (entries = title + optional icon, wrap or stop at ends as the lesson select does), keep the
lesson select as its first user so Tutorial parity cannot regress. Icons: a flag per entry (see "Film-strip icons" below), title text under it.
Titles: English name of the language ("German", "Japanese", ...). `LANG.lang` has `menu German` (English name) and
`name Deutsch` (native); use `menu`. English is built in and needs an entry added by code.

### Film-strip icons: flags (owner decisions, 2026-11-11)
One flag per entry, taken from Wikimedia Commons (the SVGs behind Wikipedia's flag articles), **rasterised once to a fixed
PNG for now** (e.g. 128x64; the film strip draws sprites, not vectors). SVG support in the game itself is a separate
work unit: `docs/tod-parity/svg-support/PLAN.md`. A credits file lists source URL and licence per flag; licences are
checked at download time (most national flags are public domain, a few carry notices).

| Entry | Flag | Entry | Flag |
|---|---|---|---|
| English (US) | United States | English (UK) | United Kingdom |
| German | Germany | French | France |
| Italian | Italy | Spanish | Spain |
| Spanish (Mexico) | Mexico | Portuguese | Portugal |
| Portuguese (Brazil) | Brazil | Romanian | Romania |
| Turkish | Turkey | Russian | Russia |
| Georgian | Georgia | Japanese | Japan |
| Korean | South Korea | Chinese | China |
| Cantonese | Hong Kong | Shanghainese | China |
| Vietnamese | Vietnam | Hindi | India |
| Bengali | Bangladesh | Marathi | Maharashtra (state flag, file given by the owner: `https://en.wikipedia.org/wiki/List_of_Indian_state_flags#/media/File:Flag_of_Maharashtra.svg`) |
| Tamil | Seal of Tamil Nadu (owner's file: `https://en.wikipedia.org/wiki/Government_of_Tamil_Nadu#/media/File:Seal_of_Tamil_Nadu.svg`; a seal, not a flag, round: centred on the entry's neutral background) | Telugu | Government Banner of Andhra Pradesh (owner's file: `https://en.wikipedia.org/wiki/List_of_Indian_state_flags#/media/File:Government_Banner_of_Andhra_Pradesh.svg`) |
| Punjabi (Western) | Flag of Punjab, Pakistan | Urdu | Pakistan |
| Persian | Iran | Arabic | Saudi Arabia |
| Masri | Egypt | Shami | Syria (2024 flag) |
| Hausa | Niger | Yoruba | Nigeria |
| Javanese | Indonesia | | |

Notes: some Indian state flags are unofficial or have no standard SVG on Commons (**[verify]** Andhra Pradesh (Maharashtra's, Tamil Nadu's and Andhra Pradesh's files are given); fall back to the Indian flag if no usable file exists, and say so in the credits file). The Syrian flag is the 2024 one (owner's choice).
(Tamil: the owner first chose the Tamil Eelam flag, then replaced it with the seal of Tamil Nadu on 2026-11-11, so the LTTE-flag release question no longer applies.)

### English editions: US and UK as separate languages (prerequisite)
Checked: **we do not have both as selectable data today.** The port's compiled-in English (`typing_word_data.inc`) is the
**UK** edition; the US edition (the original on refbox, todi18n `dict/en`) is not in the port (`docs/TOD-DIFFERENCES.md`:
~12 % of the `Z000` pool texts differ, about half of the story / quiz banks differ, and bank numbering is shifted by one
in places; 59 port banks have no US file, 1254 records exist only in the US data). **Sources are already on this machine (no need for refbox):** `~/tod-work/install/word` (430 `Z*.bin` + `font.bin`) is the
US edition (`Z000L010` contains `Cozy`, `Tacos`), and the unmodified rip `~/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/word`
(488 `Z*.bin` + `font.bin`, same count as the port's banks) is the UK edition (`Cosy`). The todi18n repo's `dict/en` has
only a layout test, so it is not a source. Plan: add **English (US)** and
**English (UK)** as two languages in Options -> Language and in Configuration Mode, with the same mechanism as the other
languages: a `lang/en-US.bank` made by the importer from the US dictionary, and the UK data either staying built in
(exposed as `en-GB`) **decided 2026-11-11: UK English gets its own language file `lang/en-GB.bank`**, exported from the port's compiled-in data (or imported from the rip, see sources), so the two editions are symmetric. Open points: which one is the default (the earlier goal says US is the intended base); banks that exist only in one edition fall back to the other (as other
languages fall back to English); fixed-size groups (story 4, genre 10) must be matched by *name* with a count check, since
order and count can differ per edition. This is a prerequisite step of the work breakdown (step 0b).

### Drum entry
All nine entries are original 3D text models (model 0x13A2 + key). There is none for this text. Decision taken
with the owner: generate a 3D text model "Configuration Mode" from the port's letter models (as the Latin word glyphs
are built), placed as drum entry 10 (`kEntries` 9 -> 10, angle step 65536/10). **[verify]** the drum geometry
(radius, wrap order, "Network is shown above Arcade by the wrap") still looks right with ten entries; the label is
longer than "Password Entry", so check it fits (scale down the model if not). The `--drill` style CLI shortcut
(`portTodMenuEntry`) gets `--config` for testing.

## 2. Data model

### What a "word group" is
The port's words are **488 named banks + 3 builtins** (`typing_word_data.inc`, `TypingWordBank{name, group, level}`,
records `{measure, flags, text, glyphs}`). Names are `Z<group>L<level>`:

| Banks | Count | Meaning (from the code and `TOD-DIFFERENCES.md`) |
|---|---|---|
| `Z000L010..L200` | 20 | main word pools by difficulty step (Arcade, Drill, ...) - **"grouped by length" in the owner's words** |
| `ZE01..ZE07` | ~365 | story / quiz / chapter sentence banks, order-sensitive (quiz: question -> answer pairs) |
| `ZB01`, `ZE00`, `ZE06` | ~14 | boss names, intro lines |
| builtins `KEYS`, `SHORT`, `ABBREVIATIONS` | 3 | key-training lists |

The owner's model ("things to type are grouped by length") fits `Z000` and the builtins. The story and genre banks
are different (fixed entry count, see below), so the owner decided (2026-11-11) they get **their own entries** in the
"Dictionary Configuration" list instead of being mixed in with the pools. Top level of the editor's right panel:

| Entry in "Dictionary Configuration" | Contains (bank group) | Groups | Entries per group | Add new entry? |
|---|---|---|---|---|
| Word pools | `Z000L010..L200` (0) shown as "Pool 1" ... "Pool 20" with the typical word length | 20 | 13..964 | yes (cap 2000) |
| Special lists | builtins `KEYS`, `SHORT`, `ABBREVIATIONS` (+ `HOME_KEYS`, `NUMBER_KEYS`, `SYMBOL_KEYS`, `ZERO_KEY` if they are banks **[verify]**) | 3-7 | small | yes |
| Story banks | `ZE04L101..L287` (6) "Story 1..187" | 187 | exactly 4 | no |
| Genre dictionaries | `ZE05L101..L188` (7) "Genre 1..88" | 88 | exactly 10 | no |
| Quizzes | `ZE01L101..L198` (3) "Quiz 1..98": entry 1 is the question, the rest are the answers | 98 | exactly 19 | no |
| Surveys | `ZE06L101..L175` (8) "Survey 1..75": question + three answer lines whose `flags` 0/1/2 say what each does | 75 | exactly 4 | no |
| Boss names | `ZB01L101..L301` (1) "Boss names 1..4" (ZEAL, QUAR, "1st BOSS" ...) | 4 | exactly 3 | no |
| Letter lists | `ZE00L101..L110` (2), `ZE02L101` (4) (A, B, C ...), `ZE03L101` (5) (misspelled-word list, 120 entries) | 12 | 3 / 75 / 120 | no |
| Symbol sequences | `ZE07L101..L202` (9, 10) (`%%`, `!!`, `???` ...) | 4 | 209 / 239 | no |

**All 488 banks are editable (owner, 2026-11-11).** Everything except the pools and special lists is *replace-in-place*:
count, order and each record's `flags` are kept, only the text (and the derived `measure`) changes. `flags` carry meaning
that the editor must show and preserve (e.g. survey answers 0 / 1 / 2, quiz right / wrong answer) **[verify per group by
reading the consuming code: `world_st3_boss.cpp` quizzes, `world_st6_boss.cpp` surveys, group 2/4/5/9/10 users]**, and a
bank's entries are shown with their role ("Question", "Answer 2", ...) instead of only their text. Quizzes and surveys can
rely on a *right* answer or a keyword position, so an edit that changes the text but not the role is safe; changing roles
is out of scope. 9 categories = 9 rows in the right panel's first list.
The numbering of banks differs by edition (US vs UK, section "English editions"): categories and group titles are
generated from the bank list of the language's own file, never from the English numbers.

Group display names need a table `bank name -> English title` (data file first, then code); story and genre banks have
no natural titles, so they are numbered ("Story 1" ... "Story 187", "Genre 1" ... "Genre 88") and the list shows the first entry as a hint (owner, 2026-11-11).

### Editing rules
- **Edit and add** (owner, 2026-11-11: adding is in scope). The entry list of a group ends with an extra item
  "Add new entry"; it opens the same Editing -> Confirm flow with an empty "old" value. Entries the user added can also be
  deleted (a "Delete" button in EntryView); shipped entries cannot be deleted in the first cut (see limits below).
- **Entry limits (checked in the code, 2026-11-11).** There is **no engine-wide hard limit** for the word pools:
  `TypingWordRecord`s are read as a span, drill/arcade pick `rand % size` from a vector, count is `uint32_t`, `measure` is
  `uint16_t`. Shipped English sizes: `Z000L010` 395, L020 745, L030 869, L040 951, **L050 964 (largest)**, falling to 13 for
  L180..L200. But there are **fixed-size groups**, where adding would break the game:

  | Group (bank prefix) | Banks | Entries each | Why fixed |
  |---|---|---|---|
  | 6 `ZE04` (story) | 187 | exactly 4 | `Boss4Task::story` is `std::array<TypingWordRecord,4>`; `StartTypingStory` bails if fewer than 4 |
  | 7 `ZE05` (genre dictionary) | 88 | exactly 10 | Original-mode book page shows 10 entries |
  | 3 `ZE01` | 98 | exactly 19 | **[verify]** chapter script indexes into it |
  | 8 `ZE06`, 1 `ZB01`, 2 `ZE00`, 4, 5, 9, 10 | 3-239 | fixed | quiz / boss lists, order-sensitive (question -> answer pairs) |

  So "Add new entry" is offered only for the 20 word pools and the built-in lists, and is greyed out with the message
  "This group has a fixed number of entries" elsewhere. For the pools the plan sets a **soft cap of 2000 entries per
  bank** (about double the largest shipped one; keeps the override file and the editor list manageable) and a 1 MB file
  cap on import; both are plain constants and can be raised.
- **Where a new entry goes (important).** Each `Z000` bank is **sorted ascending by `measure`** (verified: 0 of 20 banks
  unsorted; `measure` grows with length/typing effort: 4 = "I", 7 = 2 letters, 11 = 3 letters, 19 = 5 letters, 50-59 =
  phrases of 10-16 characters). The word picker uses **index ranges** into that order: `end = min(end,29)` for short words
  (flag 0x40), entries 28..45 (0x80), from 44 (0x100), 1..9 and from 9 (arcade flags). So a new entry **must be inserted at
  its sorted position**, never appended; appending a long word would make it a "short" word in range 0x40 only if it were
  early in the list, i.e. order is what carries meaning. Consequence the user should know: inserting shifts later entries by
  one, so the entry at index 29 leaves the "first 29" range. That is inherent and harmless.
  The new entry's `measure` is computed, not typed: **[verify]** reverse the rule (per-character time/travel weight; `ja`
  and `zh` banks use the same numbers for the typed line) from the existing records; fallback = the median measure of
  existing entries with the same typed length, plus the same value for every language so ordering stays stable.
- **Accepted length of an entry** ("only as many keys as acceptable for the group"): word pools - the bank's
  original min..max typed length (computed from the bank's existing records); sentences - at most the poster width
  that the word box can show **[verify: how the word box handles overflow; `measure` is a time budget field
  (`TypingStrengthTimeFrames(measure)`) - is it derived from text width? it must be recomputed on edit]**.
- **Allowed keys** while editing: only characters the language can type (see 4); anything else is ignored with a
  short "key not available" sound, not inserted.
- **Duplicates**: the Chinese pinyin problem (open item 2 in `project_tod_session_s10_languages`) means the same typed
  text with different glyphs must be possible. Do not dedupe by text.
  **Decided (s35):** a repeat is letters + symbols equal in a growing bank (refused, named in the message); same letters with other symbols is allowed and carried
  by record identity - see SPIKES.md "Duplicate typed texts".

### Storage (user edits)
Shipped `lang/LANG.bank` stays untouched; edits live in **one override file per language** next to the profile
(`<save>.typing.lang-LANG.json`, same JSON schema as the export, only the changed banks / entries). `TypingLanguageBank()`
returns the override entry when present, else the shipped one - that is already the single choke point used by
`TypingWords()`. English has no `LANG.bank`; its override works the same way over the compiled `kWords`.
A "Reset to default" action per bank / language is cheap with this design and worth adding.
**[decide]** per-user override (this plan) vs. writing into `lang/` (rejected: lost on update).

## 3. Editor screen (laptop layout)

Reuse the tutorial's laptop scene (`world_tutorial.cpp`, scene 1, `tutorial.bank` stage 8, `KeyboardFrame`,
`CapLabels`, `HandsFrame` camera and keyboard model), without the instructor, hands or lesson script. The two panels:

```
LEFT (lesson title area)                         RIGHT (green speech-box text, as in lessons)
Title: <English language name>                   Title: "Dictionary Configuration"
Keys:                                            list of word groups (up/down/enter)
  Up arrow: previous        -- level 1 --
  Down arrow: next          after Enter: title = group name, list = entries (up/down/enter)
  Enter: open               after Enter on an entry: the entry in normal green text
  Esc: back                 Enter = edit; Esc = back to the entry list
```

State machine (all inside one `ConfigEditor` object so it is unit-testable without rendering):

```
GroupList --Enter--> EntryList (last item: "Add new entry") --Enter--> EntryView --Enter--> Editing --Enter--> Confirm --Enter on Save--> EntryView (value replaced)
   ^----Esc----------- ^----Esc------------ ^----Esc----------- (Esc = discard) \--Enter on Cancel--> EntryView (unchanged)
```
- **EntryView**: left panel adds "Enter: edit". Right shows the entry in the lesson's normal green text.
- **Editing**: left panel "Enter: accept". Typed keys build the new text and are shown **below** the current entry;
  Backspace deletes; length and key limits from 2. Esc cancels the edit.
- **Confirm**: right shows `Old: ...` and `New: ...` with the new value **bold**, then two buttons "Save" and "Cancel"
  (up/down selects, Enter confirms). Save writes the override file immediately (atomic write: temp file + rename) and
  returns to EntryView; Cancel drops the new value and returns to EntryView. Esc from here = Cancel.
- **Key help (settled 2026-11-11, reference: `../tutorial/lesson-select-key-help-reference.png`, the original's lesson select
  in the s25 port).** Each line is `Action name` left-aligned, then a colon, then the key as a **drawn keycap** (green
  outlined cap sprite as in the original: up / down arrow caps, a wide "Enter" cap), not as text. All colons sit at the same
  x position on every line (in the reference: `SELECT:` with the colon touching the label, `OK :` padded so its colon lines up),
  and the keycaps start right of the colon column, left-aligned to each other. Lines per state, e.g. group / entry list:
  `SELECT: [up][down]`, `OK : [Enter]`, `BACK : [Esc]`; entry view adds `EDIT : [Enter]`; editing `ACCEPT: [Enter]`; confirm
  `SELECT: [up][down]`, `OK : [Enter]`. Needs keycap sprites for up / down / Enter (exist: 0xD0B cap outline, arrows 0xCC2 /
  0xCC4 are blinking pointers, so **[verify]** which sprites the original uses) and one new cap for **Esc** drawn with the same
  nine-slice (`0xCF5..0xCFC`) and the stroke font. The help is a `std::vector<{action, keys}>` supplied by each state.
- The tutorial scene is a full game-mode (event mode 8, `ModesMenuConfirm`, `ResetTyping`). A cheaper alternative is a
  2D front-end screen (todScreen like Options) that **draws the laptop as sprites/overlay**. **Decision 2026-11-11: the editor must show the keyboard, so a plain 2D menu is out.**
  the spike (step 0a) therefore decides *how*, not *whether*: (1) run the existing tutorial scene with a minimal script or no
  script; (2) if that is not possible, build a dedicated config scene from the same parts (laptop model, keyboard model,
  camera, `KeyboardFrame`, `CapLabels`, panel sprites) without the event runner.

Native-script display in the right panel: `Text()` can draw Latin only. For glyph languages the editor draws the entry
through the same glyph path as the word poster (`GlyphText()` / `TodTutorialPoster`). **[verify]** this path can render
arbitrary text outside a poster.

## 4. Languages with their own symbols

Three kinds of language, one editor flow differing in the **edit step**:

| Kind | Examples | Typed line | Shown line | Edit step |
|---|---|---|---|---|
| Latin (incl. extra letters via cells) | en de fr es pt ro tr ha yo | the text | same | one field |
| Own-script, typed directly | ar fa ur pa hi mr te ta bn ru ka ko jv | the native letters | same (shaped by akshara / joining) | one field, keys = layout letters |
| Reference line + Latin typing | ja zh yue wuu vi (`reference_only 1`) | romaji / pinyin / Jyutping / Telex | kanji / kana / hanzi / Vietnamese letters above it | **two fields: symbols, then transliteration** (vi: the Telex is derived, see TOD-LANGUAGES.md) |

Owner's decisions for the third kind:
- Editing never accepts glyphs that cannot be displayed or typed. A glyph is "supported" iff it is in the language's
  atlas (`LANG.atlas`) or in an allow list generated with the atlas (the bundled font's coverage). Input of anything
  else is refused at the key level (as in 2), not after the fact.
- **Symbols and transliteration are edited separately.** The confirm-free edit screen for these languages lists the
  **old symbols** and the **old transliteration** (two lines); editing runs in two consecutive steps: first the new
  symbols, then the new transliteration; Confirm shows old/new pairs for both. Symbol-to-letter spans (the `@` lines:
  `glyph:start:end`) must stay consistent: after both fields are entered the editor checks that the number of symbols
  and the transliteration can be aligned; if not it asks the user to assign spans (or uses a default 1:N split with a
  shown preview). **[decide: how much span editing the UI needs; proposal: automatic split by syllable for ja
  (kana = 1-2 romaji letters), 1 hanzi = 1 pinyin syllable for zh/yue/wuu, manual only if ambiguous]**.
- How the user *types symbols* without an IME is the hard part: the game receives SDL text events, which carry
  whatever the operating system's input method produces. So symbols can come from the player's own IME (works for ja /
  zh / ko on a system with one) and from the pasteable clipboard **[verify SDL clipboard text]**. Fallback if the user
  has no IME: pick from the atlas as a grid (arrow keys over the available glyphs). **[decide: grid picker as part of
  the first cut or later]**.

Per-script input for the two-fields case must also respect the **typed** key rules of the language (romaji only,
pinyin letters + tone digits if used, ...): taken from the same table the game uses to accept keys in play
(`TypingLanguageCell`, `TypingLanguageReserved`, `[keys]`).

## 5. File format (JSON, share only)

One file per language, named `todi18n-<code>.json` (code = the `lang/` code, e.g. `todi18n-ja.json`,
`todi18n-en.json`). UTF-8, no BOM, human-readable (indented). A full export contains every bank so a file can replace
a dictionary; a partial file (only edited banks) is also valid import input.

> **Superseded (2026-12-11):** the whole-bank `todi18n-dictionary` format described below, its schema and `tools/make_dictionary_schema.py` are gone. Files are
> now the sparse `todi18n-translations` by key (`docs/DICTIONARY-KEYS.md`). The text is kept for the reasoning behind the rules.

```json
{
  "format": "todi18n-dictionary",
  "version": 1,
  "language": "ja",
  "languageName": "Japanese",
  "game": "tod-port 2.1",
  "banks": {
    "Z000L010": [
      { "text": "es", "measure": 7, "flags": 0, "symbols": ["の", "ん", "き"], "spans": [[0,1],[1,2],[2,3]] },
      { "text": "ir", "measure": 8, "flags": 0, "symbols": ["い", "る"], "spans": [[0,1],[1,2]] }
    ],
    "Z000L020": [ { "text": "hello" } ],
    "ZE01L101": {
      "question": { "text": "Which is a State in the US?" },
      "correct": [ { "text": "Alabama" }, "... 8 in all" ],
      "wrong": [ { "text": "Organ" }, "... one or more" ]
    },
    "ZE06L101": {
      "question": { "text": "What does valentine's day mean to you?" },
      "answers": [ { "text": "A romantic evening with your true love", "weight": 0 }, "... 3 in all, weight 0..2" ]
    }
  }
}
```
- `text` is real Unicode, never cell codes (`#`, `$` ...). The exporter maps cells back through the language's `letter`
  table; the importer maps them forward. Latin-script languages need only `text`.
- `symbols` / `spans` exist only for reference-line languages; `spans` is optional and defaults to the automatic split.
- **Roles are explicit, never positional (s28).** Quiz banks are `{question, correct[8], wrong[]}`, survey banks
  `{question, answers[3]}` with a required `weight` 0..2 per answer; every other bank is a plain list. The old `flags` field
  is gone (it was unread everywhere else, see SPIKES.md "What `flags` mean"). Nothing was ever published, so there is only this one format, version 1. The contract is
  `lang/todi18n-dictionary.schema.json` (JSON Schema 2020-12, generated by `tools/make_dictionary_schema.py`, which also
  validates a file: `--check FILE`); the importer enforces the same rules with named errors, plus the first-letter rule of
  quizzes as a warning.
- `measure` is optional on import (recomputed), present on export so the file is faithful.
- `symbols` (reference-line languages ja zh yue wuu) is an optional list of `"symbol:start:end"` strings on any record; the schema checks its shape, the importer checks that the symbols follow each other and cover the whole text.
- **Import validation** (all-or-nothing, with a message listing the first N problems): `format` / `version` known;
  `language` equals the language being configured (or the user confirms importing into another); unknown bank names
  are skipped with a warning; entry count of order-sensitive banks must match; every character must be typable and
  drawable per 4; length limits per 2. Size cap (1 MB) and strict JSON parse to keep it safe for shared files.
- A JSON library is needed **[verify what the repo already vendors; else a tiny strict reader in `src/game`]**.

## 6. System dialogs

SDL3 is the platform layer (`TOD_SDL3=ON`) and provides `SDL_ShowOpenFileDialog` and `SDL_ShowOpenFolderDialog`
(present in the vendored SDL, `SDL_dynapi.sym`). They are asynchronous (callback on another thread / main loop) and may
be unavailable (no portal / no desktop; the Pi build runs on a bare console). Plan:
- A small `FileDialog` service in `src/port/platform/` with `OpenFile(filters, cb)` / `OpenFolder(cb)` that marshals
  the result back to the game thread via a queue polled once per frame; the editor shows "Waiting for dialog ..." with
  Esc to cancel.
- Where SDL reports no dialog support, fall back to a fixed folder (`<profile dir>/dictionaries/`) and tell the user
  the path; import picks from files there (simple list screen).
- Export file name is fixed (`todi18n-<code>.json`); on conflict ask Overwrite / Cancel.
- The game window is nested Xephyr in development: **[verify]** a portal dialog can be driven there; test on the
  host display with the user watching, since a dialog needs a real click (no XTEST on the user's display).

## 7. Work breakdown and tests

| # | Step | Output | Test |
|---|---|---|---|
| 0b | English (US) / English (UK) as two languages (importer run against the US dictionary, bank-name matching, Options entry) | `lang/en-US.*` (+ `en-GB`) | both load, 20 pools differ as measured, fallbacks listed |
| 0 | **Spikes**: (a) laptop scene without lesson script, or a dedicated scene from the same parts (the keyboard stays visible in both), (b) SDL file dialog in this build, (c) what `measure` is derived from, (d) JSON reader availability | notes in this folder | - |
| 1 | `TypingDictionary` module: load / save / validate JSON, cell <-> Unicode mapping, override lookup in `TypingLanguageBank` | `typing_dictionary.{h,cpp}` | unit test: round-trip export -> import for en, de, ja, zh, ar; rejects bad files |
| 2 | Group catalogue (`bank name -> title`, length limits, fixed vs. growable, `measure` rule) | data table + generator | test: all 491 banks covered; `measure` rule reproduces 100 % of shipped values or the deviations are listed |
| 3 | Film-strip component + language select + language menu (A, B) | menu screens | `play --config` screenshots on :268, Up/Down wrap |
| 4 | Drum entry 10 (generated 3D text) | model + `kEntries` change | screenshot of all 10 positions |
| 5 | Editor state machine `ConfigEditor` (no rendering) | pure logic | unit tests for every transition and length / key rule |
| 6 | Editor rendering (laptop layout, panels, bold new value, buttons) | screens | driven with `tools/pi/ctl.py`, screenshots per state |
| 7 | Reference-line languages: two-field edit, spans, atlas-only input | editor extension | ja / zh edit, refused glyph, spans preserved |
| 8 | Import / export + dialogs | actions + result messages | export -> edit -> import round trip on de and ja; headless fallback path |
| 9 | Effect in game: edited word appears in Drill / Arcade in that language | - | typed in game with `ctl.py` |
| 10 | Docs, `TOD-LANGUAGES.md` update, commit per step (no push without asking) | - | - |

Risks, in order: the laptop scene reuse (step 0a), typing glyphs without an IME (4), story/quiz bank semantics (2),
dialogs in nested/bare environments (6), the 3D text label looking wrong on the drum (1).

## 8. Decisions: settled and still open

### Settled (owner, 2026-11-11)
- JSON is the share format; editing happens in the game (section 5).
- Symbols and transliteration of ja / zh / yue / wuu are edited as two separate fields; unsupported glyphs are refused at the key (section 4).
- Adding entries is in scope for the 20 word pools and the special lists (soft cap 2000); only user-added entries can be deleted; story banks and genre dictionaries have a fixed entry count and are edit-only (section 2).
- Story banks and genre dictionaries are their own top-level entries, titled "Story 1..187" / "Genre 1..88" with the first entry as a hint.
- A category with a single group still shows that group as a selectable list entry.
- Film-strip icons are flags / seals from Wikimedia Commons, rasterised to PNG for now (table in section 1); SVG support is a separate work unit.
- English (US) and English (UK) become two languages, each with its own `lang/` file.
- Key help in the editor: action left, aligned colons, keycap graphics on the right, like the original (section 3).

- Every word bank is editable; the nine categories of section 2 cover all 488 banks. Only pools and special lists can grow; the others are replace-in-place with count, order and `flags` kept.
- Symbols for ja / zh / yue / wuu come from the system input method (IME) and the clipboard in the first cut; an arrow-key symbol picker over the atlas is a follow-up work unit.
- User edits live in a per-user file per language, loaded on top of the shipped files, and are never overwritten by updates; "reset to default" is possible.
- The editor uses the laptop scene with the keyboard visible; a plain 2D menu is out. The spike decides how to build it (reuse the tutorial scene, or a dedicated scene from the same parts), not whether.
- Symbols are paired with typed letters automatically (by syllable), the pairing is shown for confirmation, and the user pairs manually only where it is ambiguous.
- Missing / unusable Wikimedia flag files fall back to the Indian flag for that entry, and I report it.

### Still open (one item, no answer needed now)
1. ~~What do `flags` mean in each group?~~ **Answered (s28, 2026-11-11):** see "What `flags` mean" in SPIKES.md.

### Settled later the same day
- The category titles in section 2 are accepted for now; they may be renamed once the editor can be used on real data.
- One generic editor for all nine categories; no separate word-pool editor and no staged release.
