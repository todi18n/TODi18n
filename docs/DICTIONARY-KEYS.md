# Dictionary keys: design (registry tool done, the rest not implemented yet)

Status: **design; the key registry tool is done, the rest is not implemented**. The app is not shipped, so no compatibility with the current user-file format (`todi18n_save.bin.typing.lang-CODE.json`) is needed.

## Why

Today an entry of a language has no identity. The editor decides "untranslated" by comparing an entry's text with the English words of the bank
(`UntranslatedOf`, `src/game/typing_dictionary.cpp`), and the export writes `"english": true` for every entry that matches. Consequences:

- A translation that is correctly the same as the English (German `F1`, `OK`, `UN`) can never be "translated": it is saved, but listed as untranslated.
- The export has to write English source text for untouched entries and mark it, so that import does not read it as script letters (the reason for the flag, commit `1e5aa2f` in hotd2-re).
- Text and position are bad identities: `On` is twice in the German `SHORT` bank, and an index changes when an entry is inserted.

The model is borrowed from translation-management tools (Phrase and the like): a **key** is the stable identity of a string and carries no text; a **translation**
points at a key and a locale and carries the text. No translation record = untranslated. Plurals, placeholders, timestamps and data types are not needed.

## Two kinds of bank (this decides the rules)

Checked in `DictionaryBankGrows`, `DictionaryApply` and `docs/TOD-LANGUAGES.md`:

| Kind | Which | Entry count | Order | Pairing |
| --- | --- | --- | --- | --- |
| **Fixed** | most of the 488 banks | must equal the English count | **matters** (quiz question to answer, `ZE01L199` / `ZE07*` pair records by index) | entry *i* of a language is entry *i* of English |
| **Pool** | `Z000*` and the built-ins `KEYS`, `SHORT`, `ABBREVIATIONS` | 1..2000, the user can add; shipped words can be edited but not deleted | sorted by `measure` for `Z000*`, otherwise irrelevant | none: a language's pool may be entirely different words |

So "absent = untranslated" cannot simply mean "absent from the bank" for fixed banks: a bank with a hole would break order and pairing. The rule below handles both.

## Keys

- A **key** is `{ "name": "SHORT.0014", "bank": "SHORT" }`. The name is the only identity (no separate opaque id: one repository, no server). It is the bank name plus a counter.
- The counter is **not a position**. Names are assigned once, never reused, never renumbered, even if the English entry is later removed or reworded.
- The **key registry** is a JSON file under `lang/`, generated from the English banks (`typing_word_data.inc`: 488 banks + 3 built-ins) by a tool in `tools/`, and then edited only by that tool.
  For a fixed bank it also records the entry order. A test fails if an English entry has no key or a name is reused.
- English is a locale like any other: its file holds one translation per key. There is no special "source text" field.

### The registry (done 2026-12-11)

`lang/keys.json` is generated from the English banks by `tools/make_key_registry.py` (14257 keys, 497 banks): `--write` creates or
updates it, `--check` verifies it (ctest `key_registry_test` runs the check and the migration cases, `tests/key_registry_test.py`).

```json
"SHORT": { "kind": "pool", "next": 42,
           "keys": [ ["SHORT.0001", "HP"], ["SHORT.0002", "ET"], ... ],
           "retired": [ ["SHORT.0007", "Off"] ] }
```

- `keys` are in the English order, each with the English text it was made for (the tool matches on it; nothing at run time needs it).
  `kind` is `fixed` or `pool` by the rule of `DictionaryBankGrows`. `next` is the next counter; retired names stay below it.
- **Migration** is the same command when the English data changed. Fixed bank: matched in order; same text keeps its key, a reworded
  entry (same place, same count) keeps its key, any other change retires the old keys and makes new ones and is printed as `REVIEW`.
  Pool: matched by text (a repeated text in order), a new text gets a new key, a gone text is retired, a returning text revives its key.
- Pack keys for shipped pool words: see "Shipped pool words".
- **Reader (done):** `src/game/typing_keys.{h,cpp}` (`TypingKeys`: `LoadRegistry`, `LoadPack`, `For` / `KeyOf` / `IndexOf` / `Retired`, `TypingKeyParse` for the three name forms). Read-only and not used by the game yet; `tests/typing_keys_test.cpp` checks it against the words the game loads (every English bank, every pack pool). 
- **Sparse file and resolver (done, not wired):** `src/game/typing_translations.{h,cpp}`: `UserTranslations` with `TranslationsToJson` / `TranslationsFromJson`
  (`"format": "todi18n-translations"`: `keys` for local keys, `translations` of `{key, text, measure, flags, symbols}`) and `ResolveBank`, which builds a
  bank of the active language from the pack's words (or English) and the records, with `translated` per entry. `tests/typing_translations_test.cpp`
  covers built-in English, de (fixed bank and pool, local key, bad records), fr (English fallback, a record equal to the English text is a translation)
  and vi (pack key, a local key with symbols that must be the Telex). Every shipped fixed bank has the English count, so the positional keys hold.
  Not done yet: switching the editor, the export / import and the user file over to it.

## Translations

A language file is a **sparse** list; each record is one key in that language:

```json
{ "key": "SHORT.0014", "text": "F1", "measure": 13 }
```

`measure`, `flags` and `symbols` stay on the record, since they belong to the translated text. The record exists, so the entry is translated, whatever its text.
There is no `english` flag and no text comparison. Import never sees English text, so the script-letters problem of `1e5aa2f` does not arise.

### Reference-line languages (ja zh yue wuu vi)

A record carries both lines: `text` is what the player types (romaji, pinyin, Jyutping, Telex), `symbols` what is shown above it.

```json
{ "key": "Z000L020.0031", "text": "mawtj", "measure": 19, "symbols": ["m:0:1", "ặ:1:3", "t:3:4"] }
```

- The translation is the whole record, not `text`: two records of one bank with the same `text` and other `symbols` are two translations
  (zh homophones). Today's text comparison needs a special case for this (`UntranslatedOf`); with keys it goes away.
- In Telex (vi) the text follows from the letters (`DictionaryTelex`, docs/TOD-LANGUAGES.md), so the symbols alone define the entry there.
- The game still finds a word's glyphs by its text (`TypingLanguageAksharas(text)`), so of two records with the same text only the first
  one's symbols are drawn. Keys do not fix that; the renderer would have to look glyphs up by record.

## Resolving a bank for a language

1. **Fixed bank:** walk the registry order. For each key use the language's record if present, otherwise the English one. Count and order are therefore always those of English.
   The editor marks the entries that fell back as untranslated.
2. **Pool bank:** the pool is the language's records plus the English entries that have no record (decided, same as today: untranslated English words stay in the pool).
   A translated entry replaces the English one of the same key; added (local) entries are extra.
   A pool the pack ships replaces the English pool, as today: its words are not translations of English ones, so English words must not be
   mixed in. English entries fill a pool only when the pack does not ship it. (For vi this matters most: English words have no symbols, and
   their `s f r x j` would read as tone keys.)
3. A bank with no records at all is the English bank (today's "fallback bank").

Progress ("12/40 translated", the yellow rows) counts keys with a record of the language.

## Entries added by the user (pools only)

Adding creates a **local key**: `de:7f3a`, a language prefix plus a random suffix, never a counter (two copies of a file would collide).
The player cannot write the shipped registry, so the user file carries the definitions of its local keys next to the translations:

```json
{ "keys": [ { "name": "de:7f3a", "bank": "SHORT" } ],
  "translations": [ { "key": "de:7f3a", "text": "Glotze", "measure": 24 } ] }
```

This replaces the `"added"` flag. A local key exists only in its language and is never shared with other languages (no promotion).

## User file and shipped packs

- The **user file** is the sparse list above (plus `keys` for local keys), written by `DictionarySaveUser`. Editing one entry now writes one record, not the whole bank.
- The **shipped packs** (`lang/LANG.bank`) come from `tools/import_typing_language.py`, matched to the port's banks by *name*, and are positional. They can get keys at build time:
  fixed banks by position against the registry; shipped pool words get pack-owned keys (see "Shipped pool words").

## Shipped pool words

German `Z000*` words and all Vietnamese words are not translations of anything, but each gets a key so that it can be edited and
counted (done 2026-12-11: `tools/make_key_registry.py --packs`, 20570 keys in 31 packs). The keys are `vi.Z000L010.0007`: the
language code keeps them apart from English keys. They live in one file per pack, `lang/LANG.keys` (same format as `lang/keys.json`,
`"format": "todi18n-pack-keys"`), not in `keys.json`, which would grow to 100 000 entries; the tool reads `lang/LANG.bank` and
`lang/LANG.map`, so no importer run is needed. Names are never reused, never renumbered. They have no English record. The English
packs (`en-*`) have no pack keys: their words are the English keys.

- **Identity of a word** is its cell text and, for languages with symbols over the text, the symbols as characters with their spans
  (`mawtj|m:0:1,ặ:1:3,t:3:4`), not glyph ids, which can change when an atlas is rebuilt.
- **Update** after a pack changed: run the tool; words still in the pack keep their key (by identity, a repeat in order), new words get new
  counters, gone words are retired, a returning word revives its key. `--check` (ctest) fails if a pack and its `.keys` differ.

- An edit of a shipped word is a per-key record in the user file, like the edit of a fixed-bank entry.
- A shipped pool word can be edited but **not deleted** (the user's own added words can be deleted, as today). Reset restores the shipped word.
- No English record means "translated" for these keys simply means "has a record of this language": the shipped word counts as translated.

## Switched (2026-12-11)

The game now works on records by key. State of the code:

- `typing_dictionary.cpp` keeps the active language's `UserTranslations` (`DictionaryUserTranslations()`), edits and adds records by key
  (`DictionaryEditEntry`, `DictionaryAddEntry` with a local key `code:xxxx`), resolves each bank it has records for with `ResolveBank` and
  installs the result as the override the game reads. `DictionaryEntryKey(bank, index)` names the key of an entry.
- A record that says what the shipped word says is dropped when it is made in a shipped bank; in a fallback bank it stays (a record means "translated").
- Export and import are the sparse `todi18n-translations` file (`DictionaryExportFile`, `DictionaryImportFile`, `DictionaryApplyTranslations`);
  the user file `<save>.typing.lang-CODE.json` is the same format. A file for another language, in another format, or invalid is refused;
  the user's own file is kept as `.bad` unless the keys cannot be read at all (then it is left alone and the load reports the problem).
- en-US ships its own pool `Z000L010`, so `lang/en-US.keys` exists (en packs only have keys for pools that differ from English).
- Packaging needs nothing new: the .deb copies `lang/` and the MSI includes `lang\**`, so `keys.json` and `*.keys` go with them.
- The whole-bank schema `lang/todi18n-dictionary.schema.json` and `tools/make_dictionary_schema.py` are removed.
- `tests/dictionary_support.h` is the test shim (`ExportAll`, `ApplyBanks`) for tests that want whole banks as plain records.

## What goes away

`english` and `added` flags, `UntranslatedOf`, the English-source branch of `DictionaryExport`/`DictionaryApply`, the `fallback` list of the file, whole-bank overrides as the unit of an edit
(`TypingLanguageSetOverride` stays as the cache the game reads, filled from the resolved banks), and the marker checks in `tools/check_edited_arcade.py` (they become "every key has a registry entry"; `tests/dictionary_markers_tool.cpp` was missing and is back, ported to the keyed files, with a CMake target `dictionary_markers`; in Telex it joins two words with a space).

## Decided
- **Added strings** stay local to their language. No promotion to shared keys.
- **Deterministic pack keys** for shipped pool words (above).
- **Registry migration is built** with the registry: when the English bank changes, the tool migrates the registry (new entries get new counters, removed ones keep their name, order is rewritten) and reports what changed. User files refer to keys, so they need no rewriting.
- **Glyph lookup by text is a known limitation** for reference-line languages: of two records with the same text only the first one's symbols are drawn. Keys do not change that.
- **Shipped pool words are editable, not deletable.**
- Pools with partial translation: English entries without a record stay in the typing pool, as today.
- Registry location: a JSON file under `lang/` (name to be fixed, e.g. `lang/keys.json`), read at run time by the editor and generated and maintained by a script in `tools/`.

## Normal form (decided and implemented 2026-12-11)

Dictionary files hold **NFC** (Unicode normal form C: a letter is one character where Unicode has one, `ặ` = U+1EB7, not `a` + breve +
dot below). Without a rule the same word could be saved two ways and a lookup would miss.

- `DictionaryNfc` (`typing_dictionary.cpp`, table `typing_nfc_data.inc` generated by `tools/make_nfc_table.py` from Python's
  `unicodedata`) normalizes `text` and `symbols` on import and in the editor; `DictionaryExport` writes the letter table's characters.
- **The language's letter table decides first.** `DictionaryTextToCells` takes text the table can type as written, and normalizes only
  when that fails. Bengali has a cell for U+09DF and for its parts, and Bengali and Tamil have cells for a vowel sign whole and in parts;
  NFC would change the cells there. `tests/typing_nfc_test.cpp` checks that every shipped word of the 33 packs types the same with and
  without NFC except Bengali's U+09DF, which is why the table wins.
- A word written in the other spelling of such a letter is a different cell sequence: the pack's table defines its spelling.
- No other language is affected. A new pack with both forms in its table shows up in that test.

## Shipping a translation

A translator edits a language in the game and sends the file of the Export button (`todi18n-CODE.json`). The shape of the file is described by [`todi18n-translations.schema.json`](todi18n-translations.schema.json) (the same file is in the translations repository; keep the two equal when the format changes). The file is never read by the game
as a shipped layer; an accepted one is **baked into the language pack** by a developer, like the German and English words:

    build/bake_translations lang CODE todi18n-CODE.json     # rewrites lang/CODE.bank
    python3 tools/make_key_registry.py --packs --write      # lang/CODE.keys follows the pack
    git diff lang/CODE.bank                                 # review, then commit both files

`bake_translations` (`tools/bake_translations.cpp`, a developer target that no installer contains) validates the file like Import does, then
writes every bank the file has records for in full into `lang/CODE.bank`, as the language plays it (the pack's words plus the records);
the other banks of the pack stay as they are. Joined scripts (Arabic, Persian, Urdu, Punjabi ...) work too: each baked word gets the `& ` line of per-character glyphs that the importer writes for the pack's own words (the pack's, or the run-time form rule's). Re-baking the shipped words of a bank normalizes the case of the cells (Arabic `h7` becomes `H7`: the same letter and glyphs); a bank that was a placeholder stops being one.
Baking the same file again changes nothing (ctest `bake_translations`). Afterwards players have the words with no file, and an edit they make
is a record in their user file over the shipped word; Reset goes back to the baked word.

- A translated built-in list (`KEYS`, `SHORT`, `ABBREVIATIONS`) becomes a pool the pack ships, with pack keys (`fr.KEYS.0001`), as for German.
- The pack stores cells, not letters: an accented capital and its lower case share one cell in the Latin overlay languages (French `Û` and `û`),
  so a baked `BRÛLANT` is played and shown as `BRûLANT`. The same holds for any pack word; capitals of those letters need their own cells.
- Bytes with bit 7 set (a French digit cell) are not UTF-8; `make_key_registry.py` reads such lines as Latin-1.

## Full-language session (French, 2026-12-11)

All 5119 keys of French were entered through the in-game editor (control socket driving the real UI, French text from work files only) and written by
the game's Export button: 5119 records, version 1. Findings: bulk typing through the control socket dropped an accent in 18 entries and mis-targeted
4 (not reproducible when typed slowly; cause unknown), so the final pass navigated by the editor's number jump. French digits and symbols needed the
bit-7 cell encoding (`docs/TOD-LANGUAGES.md`).

## Open questions

None at the moment.
