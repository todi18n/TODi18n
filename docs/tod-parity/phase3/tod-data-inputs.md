# tod-data-inputs: everything the port reads that is not Tod_e.exe

Family `tod-data-inputs`, written 2026-12-03. Read-only research; nothing in the repo or in Ghidra was changed.
Evidence = bytes: the shipped bank `~/tod-work/bank-ext/tut.bank` (parsed with `tools/typing_bank_io.read_bank`), the pristine hashes
`~/todi18n-inv/tod_hashes.txt` (refbox folder), a local byte copy of the same data (`~/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd`,
checked: 1,490 of 1,502 files hash-identical to refbox, the 5 that differ are `Tod_e.exe` and 4 save blobs, see 1.3), `pe.py` (T = Tod_e.exe).
Machine-readable list: `tod-data-inputs.json`.

## 0. Summary

* The pristine folder is **the English RIP data set + the patched Tod_e.exe** (5ae36473...). Its `word/*.bin` and `evt/st3evtbl.bin`, `evt/st6evtbl.bin`
  are the UK variant (words say "Colour"; the port's `typing_word_data.inc` and `lang/en-GB.bank` match them 488/488 banks, `lang/en-US.bank` does not).
  US text exists only in the retail ISO, not in the pristine folder. Decision for the owner: en-US stays a lang pack, not a TOD-folder read.
* **`typing_reference.bank` (89.5 MB) is almost entirely a repackaging of pristine TOD files plus exe tables.**
  Raw pristine bytes: 322 of 324 resources (25.5 MB, 99.4 % of the resource bytes; all hash-equal to pol/ and tex/ files), 23 of 23 camera files,
  `comevtbl.bin`, all 12 stage programs up to id rewriting, 95 motion clips (slices of `mot/*.bin`), 334 audio payloads (61.3 MB, all hash-equal to `sound/` files).
  Everything else is exe tables (Tod_e, **already TOD addresses**: the importer was written for exactly this exe) or generated (name font, wordmark).
* The importer's only reason to exist is that the engine speaks HOTD2 ids. A loader that speaks TOD ids natively (Tod_e tables, the other families)
  needs **no conversion** for: evt, cam, coli, mot, pol, tex, sound. It needs two small readers (word, bank-equivalent exe tables) and two generated assets.
* The 85 "HOTD2-version" files the old build opened are all present in the pristine folder under the same name; 32 of them (16 pol + 16 tex) plus all cam/evt are already carried by the bank as
  `typing_*` copies (see 5). Nothing opened is missing from TOD.
* Dead in the tod build (nothing to port): `naomi_*.bank` (no reference left in the tree), HOTD2 save blobs (`SaveData::LoadOriginal` has no caller),
  front-screen BMPs, `world_modes_net.cpp:50` file checks (online, being removed).

## 1. Pristine TOD folder as the loader sees it (refbox, 2,810 files)

| dir | files | formats | notes |
|---|---|---|---|
| `cam/` | 23 | raw, offset table | `AssetStore::File` autodetects PRS vs raw by size word; cam is raw |
| `coli/` | 9 | raw | `coli0..6`, `coli`, `coliT`; all 9 identical to HOTD2 |
| `evt/` | 13 | raw, DC pointers 0x0CEB5xxx | `comevtbl` 428 B + 12 programs |
| `mot/` | 49 | raw, u32 offset table | not PRS |
| `pol/` | 358 | 257 PRS, 101 raw | 3 raw files are not models: `bg_adv19.bin`, `komono_0.bin`, `tv2.bin` |
| `tex/` | 554 | 438 PRS, 115 raw | 3 raw BMPs `scr_etc000..002.bin` |
| `sound/` | 1,314 | RIFF wav, **mixed-case dirs** (`bgm/`, `SE/COMMON/`, `voice/org/`) | importer lowercases every path; Linux needs case-insensitive lookup |
| `word/` | 489 | 488 `Z*.bin` + `font.bin` | see 3 |

### 1.1 PRS vs raw
`AssetStore::File` (asset_store.cpp:279) treats a file as PRS iff the first u32 `want` is 0 < want < 64 MiB **and** `DecompressPrsSafe` yields exactly `want` bytes.
Run over the pristine pol/tex: 257+101 pol and 438+115 tex classify cleanly; every "raw" pol (except the 3 non-models) has a valid header whose last
`start` equals the file size. So the existing heuristic is safe for TOD data; no per-file list is needed (proved by running tools/prs.py over all 912 files).

### 1.2 Texture / model / motion tables are not in the files
Texture descriptors, per-file model-id lists and motion id lists are exe tables (Tod_e, other families). The files themselves need no conversion.

### 1.3 Four files are save data, not assets
`pol/bg_adv19.bin`, `pol/komono_0.bin`, `pol/tv2.bin`, `tex/scr_tod_itm_itamidome2.bin` differ between the RIP and refbox (the game writes its save into them; `SaveData::kFiles`, save_data.cpp:93).
Treat as mutable user data: exclude from any hash manifest. The port never reads them in the tod build (`LoadOriginal` has no caller).

## 2. `typing_reference.bank` (format TOTDREF1 v5, 89,562,246 B)

Made by `tools/import_typing_reference.py SOURCE NATIVE OUT --model-map M.json` (SOURCE = TOD dir with Tod_e.exe, NATIVE = HOTD2 dir with Hod2.exe),
then patched with `tools/typing_bank_stage_patch.py`. Written by the end of main(), read by `TypingReference::Load` (typing_reference.cpp:55) and the
Python twin `tools/typing_bank_io.py`. Input exe = the Update-Fix Tod_e.exe (importer constants are its VAs; `scr_title.bin` name at 0x4F07B8).

| section | n / bytes | source | derivable from pristine folder directly? | conversion needed by a TOD-native loader |
|---|---|---|---|---|
| common | 428 B | `evt/comevtbl.bin` | yes, hash-identical | none (EventMemory relocates DC pointers) |
| stages (12: modes 0-5,7,9,6,8,10,11) | 367 KB, 12 x (common copy, program, routes) | `evt/st1..6evtbl, trnevtbl, endevtbl, traevtbl, lesevtbl, advevtbl, adv2evtbl.bin` | yes: same length as raw; 1.8-10.8 % of words differ and **every** difference is an id rewrite (4,265 model/motion/small ids, 1,692 `+0x4000` camera/motion ids, 1,318 file ids `0x10000+idx`) | none if the engine uses TOD ids (identity maps). Routes: see below |
| routes (per stage) | 8 B x (scenes+1) | Tod_e `0x5E45B0[vmMode]` pointer table, rows of 8 B | exe table | copy rows; vmMode = mode, except 9->11, 10->12, 11->13 |
| cameras (23) | 813 KB | `cam/*.bin` raw (23/23 byte-equal) + id list Tod_e `0x4DAC40[file]` (ptr) / `0x4DACA0[file]` (i16 count) | yes | ids stored `+0x4000`; native = plain ids |
| motions map | 1,115 pairs | TOD motion id -> HOTD2 id (identical payload+ticks) or `0x4000+id` | n/a | obsolete natively (identity) |
| extra_motions | 95 clips, 1.08 MB | slices of `mot/{playerend,player3,trn,player2,player,gold,player4,boss2,player1,player5,hod1}.bin` | yes | slice = bytes between consecutive offsets of the file's u32 offset table (table length = Tod_e `0x500C40[file]`), trailing `FF FF FF FF` removed (`.removesuffix`), ticks = Tod_e `0x4FE640[motionId]` (i16) |
| resources (324: 65 pol, 259 tex) | 25.7 MB | raw `pol/`, `tex/` files; 2 generated | 322 yes (hash-equal), 2 no | see "generated" |
| per-resource textures / palettes / models / canonical | 16 B x count... | Tod_e `0x5872C8` / `0x587B60` (descriptors), palette rules (below), `0x508688`/`0x508F20`/`0x509370` | exe tables | none beyond the other families' readers |
| palettes (59 x 32 B) | 1.9 KB | Tod_e `0x5B48E0`, 12-byte records `{s16, s16 count==16, u32 ptr, s32}` until count != 16 | exe | none |
| civilian | 19,248 B + 68 script ptrs | Tod_e `0x50E400..0x512F30` (67 programs, root table 0x512F30), converted by `typing_actor_schemas.prepare_civilian_bank` | exe | relocate only (TOD ids) |
| sprites (4,053 = 3,956 + 96 + 1) | 32 KB | Tod_e `0x5BC050[i]` file, `0x5BFE20[i]` texture id, i < 0xF74; +96 name-font glyphs, +1 wordmark | exe | none |
| rewards (3: items 1, 9, 4) | | Tod_e `0x592770` model, `0x592718` sprite, `0x5927C8` 12-B record | exe | none |
| models map | 9,285 pairs | TOD model id -> HOTD2 id (2,576 -> `0x4000+id` "prepared"), from `typing_model_map` | n/a | obsolete natively |
| audio ids (1,138) | 44 KB | Tod_e SE `0x5CA658` (332 x 52 B: u32 id + name[48]), voice `0x5C3DB8` (744 x 36 B: +2 s16 == -1 -> empty, name[32] at +4), BGM `0x5C3CC0` (42 ptrs), alt BGM `0x5C3D68` (20 ptrs), loop ids `0x5CE9C8`, stop ids `0x5CEA80` | exe | path = `sound/` + lowercased, backslash->slash, empty path parts dropped (4 voice names start with `\`) |
| native_audio (811 pairs) | | HOTD2 id -> TOD id | n/a | obsolete natively |
| audio_files (334) | 61.3 MB | `sound/*.wav` (all 334 payload hashes exist in refbox) | yes | none |
| dialogue (5 blobs) | 35 KB | Tod_e `0x5958F8` choices, `0x593FD8` dialogue, `0x595EB0` records, `0x59BC70` (402 x 8) segments, `0x4DBCF8` (128 x i16) glyph map | exe | none |
| bindings (589 x 4 words) | 9.4 KB | `typing_model_bindings` from skeleton/attachment tables (0x4FE298, 0x4FE590, 0x555E58, 0x5142E8, 0x5709A0, 0x596C80/90, 0x5B3E1C/2C, 0x4E4888, 0x4C7160 ...) | exe | obsolete natively (HOTD2 semantic ids -> prepared ids) |

Two resources are generated, not files: `typing_name_font.bin` (file 0x10300, 512x256 ARGB1555 atlas, 96 glyphs, from `word/font.bin` +
Tod_e `0x592878` (i16 per SJIS code), `0x5AFDD8` (26 punctuation bytes), `0x5AFDF4` (26 SJIS codes), outline offsets dx `0x4F13C4` / dy `0x4F13CC` (8 signed bytes each)) and `typing_wordmark.bin`
(512x320, derived from `tex/scr_title.bin` descriptors 86..90 of file 428: flood-fills the character's alpha component (19,619 px, bounds 434,1,589,317)
and three hand rectangles (1,489 px) out of the title; expected bounds 9,17,498,321). Both must be produced at install time or shipped prepared;
the wordmark is a modified copy of a TOD texture, so install-time generation from the user's `tex/scr_title.bin` is the clean route.

### 2.1 Texture palette selection (inside the texture table of each resource)
Sprite texture files (index >= 0x164) take palette `rule(file,index)+1`; rule from Tod_e code/tables: category byte `0x492D84[file-0x164]` (files 0x164..0x222),
rule pointer `0x492D10[category]`, constants and tables `0x5BC008, 0x5BBFEC, 0x5BBFE4, 0x5BBF88`. Model files (< 0x164) use bank 0. This is code-derived
(importer `source_palette_rule`, 16 constants/branches); a TOD-native texture reader needs the same function. Not proved here beyond what the importer does.

### 2.2 What the bank does that a TOD-native loader must still do
1. Load `comevtbl.bin` at kCommonBase and the stage program at kStageBase (both raw; EventMemory::Load relocates 0x0CE8xxxx words).
2. Select the program by mode: **Tod_e `0x5B3F94`, 14 x u32 = {4,5,6,7,8,9,10,11,12,-1,-1,3,1,0}** indexes the evt names (0-based over `0x4F0B0C`: 0 adv2, 1 adv,
   2 com, 3 end, 4..9 st1..st6, 10 tra, 11 trn, 12 les). Modes 0-5 st1..6, 6 tra, 7 trn, 8 les, 11 end, 12 adv, 13 adv2: this is exactly the importer's list with
   port modes 9/10/11 = VM modes 11/12/13. (likely: structure matches the importer's hard-coded list; the Ghidra function was not read.)
3. Collision: `coli0.bin` + chapter file `coli{mode+1}.bin` (mode 6 -> `coliT.bin`); mode 7 loads `coli1` for scenes 11/13 and `coli2` for 3/23 (world_collision.cpp:35-52).
   All 9 files are identical to HOTD2, so only the file indices (`0x4F0B4C` names, 9) change in the exe-side table.
4. Resource lookup by name: pol `0x4EFB78[i]` (355, i >= 1), tex `0x4F0108[i]` (548), mot `0x4F09A0[i]` (49), cam `0x4F0A68[i]` (23), evt `0x4F0B08[i]` (13), coli `0x4F0B4C[i]` (9).
   (All tables have a null entry 0.)

## 3. Word dictionaries and `typing_word_data.inc`

* `word/*.bin`: 488 `Z*.bin` named by Tod_e `0x4F0B78[0..487]` (0-based; `Z000L010.bin`..`ZE07L202.bin`) + `font.bin`. The importer asserts the name set == the 488 files.
* File format (import_typing_words.py): every byte XOR 0x41; array of 12-byte records `{u32 metadata, u32 textOffset, u32 glyphOffset}` (offsets inside the decoded file,
  NUL-terminated strings), terminated by `metadata == 0xFFFFFFFF`. `metadata & 0xFFFF` = measure, `metadata >> 16` = flags. Glyph string = font codes, 0xFF skipped.
* **Proved:** decoding all 488 pristine files reproduces `kWords/kBanks` of `typing_word_data.inc` exactly (488/488 banks, 14,061 records) and `lang/en-GB.bank` (497/497 incl. builtins).
  Bank order = table order; group by name prefix: `Z000`=0 (20), `ZB01`=1 (4), `ZE00`=2 (10), `ZE01`=3 (98), `ZE02`=4, `ZE03`=5, `ZE04`=6 (187), `ZE05`=7 (88), `ZE06`=8 (75), `ZE07L1xx`=9 (2), `ZE07L2xx`=10 (2); level = index in group + 1.
* 9 built-in banks come from Tod_e (12-byte records `{metadata, textVA, glyphVA}`): KEYS 0x58A270 x26, SHORT 0x58A3A8 x41, STAFF_A 0x58A598 x21, STAFF_B 0x58A698 x27,
  ABBREVIATIONS 0x58A7E0 x60, HOME_KEYS 0x58A058 x2, NUMBER_KEYS 0x58A070 x9, ZERO_KEY 0x58A0E0 x1, SYMBOL_KEYS 0x58A0EC x9 (Shift-JIS fullwidth text NFKC-normalised to ASCII);
  bonus-bank selectors `kBonusBanksEarly` 0x589F18 x35, `kBonusBanksLate` 0x589FA8 x41 (u32 levels 1..88). All read straight from Tod_e (spot-checked: first records and strings match).
* Runtime today: the table is compiled in (typing_words.cpp:12). To read from the TOD folder at run time instead, parse `word/` on start (14 k records, XOR + 12-byte rows; trivial),
  keep the built-ins/bonus tables either baked or read from Tod_e. Bank **names and record counts must stay identical**, because `lang/*.bank` packs are matched by name and
  banks whose count differs are dropped (`import_typing_language.py`, `import_typing_english.py`). They do: counts come from the same files.
* Language packs (`lang/X.lang .bank .atlas .map .cells .menu .keycaps`, `ui.atlas/.map`, `flags/*.png`, voice overrides `lang/X/voice/...`) are todi18n content, not TOD data; no TOD-folder dependency
  except en-GB (= pristine words, redundant with the inc) and the voice override key `TypingSound/voice/<rel>`.

## 4. Sound, concretely
* The bank maps ids to `Sound/...` (HOTD2 copy, 759 entries, hash-identical to the TOD file) or `TypingSound/...` (368 entries, payload in the bank). With the TOD folder every id resolves to `sound/<lowercased table path>`.
* Misses that are normal: 34 SE names end `_off.wav` and do not exist in the folder (the "stop" command runs without a file; importer tolerates `_off.wav` only). 4 voice names have a leading `\` (`voice/com//22_ga.wav`...).
* Behavioural gain: the language voice override (`TypingVoiceOverride`, typing_language.cpp:353) triggers only on the `TypingSound/voice/` prefix, which today covers 277 of 373 `voice/org` files; the other 10 `voice/org` files are aliased to HOTD2 `Sound/voice/org/..` and are never overridden. With one native path scheme all 373 are overridable.
* Sound opens were **not** captured by the old 25 cases (no `--audio`), so `opened.json` has no sound files. The set of sound files used is exactly the ids reachable from the Tod_e tables above (1,072 of 1,314 files are referenced by the SE/voice/BGM tables; 242 are unreferenced, incl. many `SE/DC_SE/*` and `SE/ETC/*`).

## 5. The 85 HOTD2-version files the old build opened (all replaced by the same-named pristine file)

Opened-and-present: 394 (cam 23, coli 7, evt 2, mot 43, pol 157, tex 162; list in `opened.json`); 309 identical, **85 differ**. Replacement = `<dir>/<same name>` from the pristine folder; none is missing.
Beware: replacing the file is only half: the *tables* that interpret it (ids, counts, descriptors) change with it (other families).

* cam (10): cp_demo, cp_end, cp_st1, cp_st2, cp_st3, cp_st4, cp_st5, cp_st6, cp_test, cp_train. (The bank already carries all 23 TOD cam files.)
* evt (2): comevtbl, st1evtbl (the port reads these for HOTD2 modes and in `scene.cpp` env lookup; see 6).
* mot (39): assb bat boss1 boss2 boss3 boss4 boss5 boss6 cha cibi debu ebi frog g gold hzom kage kame katana komono komono_niwa ksei lsr mol nick nya ono people player player1 player2 player3 player4 player5 player6 skag szom trn zom.
  (Read at world.cpp:584 and props.cpp:106 by file name from the HOTD2 motion list; TOD names/ids in Tod_e `0x4F09A0`/`0x500B78`/`0x500C40`.)
* pol (17) and tex (17), same names: boss1z boss2 boss3 boss4 boss5 boss5b common etc_2 komono_1 kyoukai_garasu player3 znebi2 znebi3 znebi4 znonoo zsass zstin.
  Of these, **boss1z has no `typing_*` copy in the bank** (opened by arcade1, boss1, boss10, menu, original1, vscpu1/3), the other 16 do (`typing_boss2` ... `typing_zstin`; znebi3 and znebi4 are the same TOD bytes).
* Files identical to TOD (309) need no replacement. Which TOD files are loaded at all in a TOD-native run is decided by the Tod_e tables; the TOD folder additionally has 32 pol, 111 tex that HOTD2 lacks.

## 6. `scenes/st1_play.scene` and other small inputs
* Content (4 lines): `world external` and `env st1evtbl.bin 0x0097A208 0x0097A28C`. The env line runs event ops 0x18/0x20 of **HOTD2's** `st1evtbl.bin` between those memory addresses (`scene.cpp:162-175, 270-285`).
  In the TOD file the same range holds unrelated data (checked: file offset 0x2E08..0x2E8C in TOD st1evtbl are small ints/pointers, not ops 0x18/0x20), so it must go.
  Replacement: `env default` (supported, scene.cpp:164: defaults, no script ops, no fog). The initial lighting is overwritten every frame by `world.Env()` once `fl.valid && worldEnv` (scene.cpp:450-463), so this is likely a no-op change; verify on the title/menu where no world env exists.
* `typing_reference.bank` location: `<gameDir>/typing_reference.bank` or `$TOD_TYPING_REFERENCE` (world.cpp:1806, play.cpp:606-618).
* `FindGameDir` (play.cpp:322-330) requires `game/Hod2.exe`; AssetStore::Open (asset_store.cpp:256), World::Load (world.cpp:1800) and the sound table (play.cpp:975) load `Hod2.exe`. All become `Tod_e.exe` (exe family).
* Dead for tod: `naomi_audio.bank`, `naomi_visuals.bank` (opened by the instrumented old build only; zero hits for "naomi" in src/ now); `FrontScreens::Load` BMPs (`tex/scr_etc000..002.bin` are the only BMPs in TOD; none was opened);
  `world_front.cpp:303 FrontScreenAdd` existence check; `save_data.cpp:117`; `world_modes_net.cpp:50`.
* User state (not TOD data, keep names/rename later): `todi18n_settings.ini`, `todi18n_save.bin.typing.{profile,unlocks,bossgrades,bosstimes,lessons}`.
* Old run-time opens by the 25 cases: pol 157, tex 162, mot 43, cam 23, coli 7, evt 2 (+ Hod2.exe, 2 naomi banks, the bank, the scene, lang files). Everything under `lang/` is repo content.

## 7. Recipe: what the TOD loader reads, per file kind
| kind | read from | conversion |
|---|---|---|
| exe | `Tod_e.exe` (5ae36473...) | none (other families) |
| `evt/*.bin` | raw, 13 files | none; mode->file via Tod_e `0x5B3F94`; routes `0x5E45B0` |
| `cam/*.bin` | raw | none; ids `0x4DAC40/0x4DACA0` |
| `coli/*.bin` | raw | none |
| `mot/*.bin` | raw | none; split by offset table, trailing 0xFFFFFFFF stripped |
| `pol/*.bin`, `tex/*.bin` | raw or PRS | PRS autodetect (existing heuristic is correct for all 912 files) |
| `sound/**.wav` | case-insensitive path | none; tolerate missing `_off.wav`, `\`-leading voice names |
| `word/Z*.bin` | XOR 0x41 | parse 12-byte records; built-ins from Tod_e |
| `word/font.bin` | 24x24 2-bit glyphs, 6 B/row | generate name font atlas (only artefact besides wordmark) |
| `tex/scr_title.bin` | PRS | generate wordmark (alpha-component removal) |
| save blobs (4) | -- | exclude from manifest |

## 8. Open / unknown
1. Decision: keep an offline-built bank (then regenerate it with identity maps against Tod_e only, dropping `NATIVE`/`--model-map`) or read the folder at run time (recipe above). Both need the same two generated textures.
2. Palette selection rules for sprite textures (section 2.1) must be re-expressed against Tod_e tables; I did not re-prove them.
3. Mode->evt table `0x5B3F94` is structure-matched to the importer, not traced in Ghidra (likely).
4. Whether the `bank` stage fixes (s78 NPC scripts, ch3/ch5) are all id rewrites: yes for the 12 stages by word-diff classification (no length changes); native ids make them moot. Not independently verified that no non-id word changed (the three categories cover all 6,275 changed words, but "small remap" is not decoded per op).
5. The 34 `_off.wav` cases need a rule for the stop-command semantics (importer says "stop command still runs before the absent OFF file").
6. Language voice override scope: should `voice/st*` / `voice/com` be overridable too? (today only `voice/org`.)
7. The pristine folder is UK-spelling; en-US can only come from the ISO. `evt/st3evtbl.bin` / `st6evtbl.bin` differ between UK and US (frame counts 300/180, three floats 0.3/0.8), so the editions are not interchangeable for parity tests.
8. Wordmark / name-font generation constants are asserted against RIP/refbox data (they raise on mismatch); an install with a different edition would fail loudly.
9. Sound opens were never logged by the old matrix; the file set is inferred from the tables, not observed.
