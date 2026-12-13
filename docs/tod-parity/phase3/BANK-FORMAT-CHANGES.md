# Bank format changes (Phase 3, identity bank)

`typing_reference.bank` is now built **offline from the pristine TOD folder alone** (`tools/import_typing_reference.py TOD_DIR OUT.bank`,
interpreter with pefile/Pillow for `tex_export`, e.g. `~/tod-work/xvenv/bin/python -I`), by a rewritten importer: no `Hod2.exe`, no HOTD2 data, no
`--model-map`, no `--extra-stages` (all 12 stage programs are always written). Every id inside is a **Tod id**; the old
HOTD2-namespace conversions are gone. Check: `tools/check_typing_bank.py NEW OLD TOD_DIR` compares resource by resource against the previous bank
(0 mismatches; the relations below are exactly what it asserts). A fresh bank for the pristine folder is `game/typing_reference.bank` (27 MB,
was 89.5 MB because the audio payloads are no longer embedded).

Header: `TOTDREF1`, **version 6** (was 5). The loader must accept 6 (`typing_reference.cpp:67` checks `version != 5`). Section order is unchanged, so the
reader in `TypingReference::Load` and `tools/typing_bank_io.py` (accepts 5 and 6) keep their structure; what changes is content and the id ranges.

## Section by section

| section | before (version 5) | now (version 6) |
|---|---|---|
| issues | 0 | 0 (`complete` = 1) |
| common / stages | per stage: common + program with ids rewritten to HOTD2 numbers (camera ids + 0x4000, file ids + 0x10000, model / motion / pol / tex / motion-file ids to HOTD2 numbers or 0x4000 + id) | the **raw** `evt/comevtbl.bin` and `evt/*evtbl.bin` bytes (12 programs, all byte-equal; each stage's common copy is the raw `comevtbl.bin`, the old copies differed by the id rewrites). Scene directory, DC pointers 0x0CE8xxxx / 0x0CEB5xxx untouched: `EventMemory::Load` relocates them as before. Order of modes unchanged: 0-5, 7, 9, 6, 8, 10, 11. |
| routes | rows copied from Tod_e `0x5E45B0[vmMode]` | same rows, same VM-mode mapping (9->11, 10->12, 11->13); the over-read row after the last scene of mode 6 now holds this exe's next-table bytes (never a real scene) |
| cameras (23) | ids stored `+0x4000` | **plain Tod camera ids** (`0x4DAC40` / `0x4DACA0`), payload = raw `cam/*.bin` (unchanged). `CameraBank::AddPreparedFile` must stop adding / expecting the 0x4000 offset; event operands (0x30 / 0x6C / 0x6D camera blocks, actor camera fields) now carry the plain id too |
| motions map | 1115 pairs Tod id -> HOTD2 id or 0x4000 + id | 1115 pairs **id -> same id** (identity; delete when `MappedMotion` goes) |
| extra_motions | 95 clips under id 0x4000 + Tod id | **0 clips**: every clip is in `mot/` and read through the Tod tables (they were exactly the slices `mot` offset table / `0x500C40`, trailing FFFFFFFF removed, ticks `0x4FE640`; check script proves it) |
| resources | 324 (65 pol, 259 tex), file id `0x10000 + Tod index`, name `typing_<file>` / `pol_typing_<file>` | **326** (66 pol, 260 tex: the old set + `boss1z`), file id = **Tod file index** (pol `0x4EFB78`, tex `0x4F0108`), name = **the TOD file name** (`common.bin`, `znebi2.bin` ...). Payload = raw file bytes (pol/tex, PRS or raw as in the folder). Model lists = plain Tod model ids (old: HOTD2 id or `0x4000 + id`), `canonical` / texture descriptors / palette bytes unchanged. Default set listed in `tools/typing_bank_resources.txt`; `--all-resources` carries all 355 pol / 548 tex. The two generated resources keep their ids and names: file `0x10300` `typing_name_font.bin`, file `0x10301` `typing_wordmark.bin` (texture ids `0x70000000` / `0x70000001`, byte-equal to the old ones, regenerated from `word/font.bin` and `tex/scr_title.bin`) |
| palettes (59) | Tod_e `0x5B48E0` | same, bytes equal |
| civilian | 19,248-byte block, 68 root addresses (namespace `0x02000000 + offset`), HOTD2 motion ids, camera ids + 0x4000, callbacks translated to HOTD2 VAs | same block layout and namespace, **Tod ids**: motion ids and camera ids plain, command 0x10 callbacks are the **Tod_e VAs `0x482520 / 0x4825C0 / 0x4826A0 / 0x4826E0`** (old: `0x48D9F0 / 0x48DA90 / 0x48DB90 / 0x48DBD0`). Pointers into the DC table keep the `+0xF3AC1A00` relocation (kCommonBase 0x00977200 scheme). 383 words differ from the old block, all of them these three kinds |
| sprites (0xFD5) | entry i = (`0x10000 + tex file`, texture id) for i < 0xF74 | (**plain tex file index**, texture id); i = Tod sprite id as in `0x5BC050/0x5BFE20`. Entries 0xF74..0xFD3 (96 name-font glyphs) and 0xFD4 (wordmark) unchanged (files `0x10300` / `0x10301`). `SourceSprite(id)` takes the **raw** sprite id: the `id >= 0x4000` / `id - 0x4000` convention is gone |
| rewards (3: items 1, 9, 4) | model = prepared id, sprite = `0x4000 + id`, 12-byte record | model = Tod model id (`0x592770`), sprite = Tod sprite id (`0x592718`, **no 0x4000**), record unchanged |
| models map | 9285 pairs Tod -> HOTD2 / 0x4000 + id | 9285 pairs id -> same id (identity). `ModelFile()` has no `model < 0x4000` guard to keep any more |
| audio ids (1138) | `Sound/<HOTD2 path>` (759, aliased by hash) or `TypingSound/<lowercased path>` (payload in the bank) | **`sound/<lowercased table path>`** for every id, relative to the game folder (backslash -> `/`, empty parts dropped, `_off.wav` names kept though the file may be absent: 34 ids). Ids and loop/stop flags unchanged. 19 ids that used to alias another HOTD2 file with identical bytes now name their own TOD table path |
| native_audio | 811 pairs HOTD2 id -> TOD id | **0 pairs** (`NativeSound` has nothing to translate) |
| audio_files | 334 embedded payloads (61 MB) | **0**: payloads are read from `sound/` (all 334 were hash-equal to the folder files). The loader must find `sound/...` case-insensitively on Linux (folder dirs are mixed case: `bgm/`, `SE/COMMON/`, `voice/org/`). The language voice override key prefix `TypingSound/voice/` (typing_language.cpp:352) becomes **`sound/voice/`**, which now covers all 373 `voice/org` files |
| dialogue (5 blobs) | Tod_e tables | equal |
| bindings | 589 rows native model -> prepared model | **0** (no native-id semantics left; `NativeEnemyModel` returns its argument) |

## What was removed from the tools
`import_typing_events.py` (incremental, needed HOTD2 data), `typing_bank_stage_patch.py` (patched id conversions), `typing_actor_schemas.py` /
`typing_enemy_schemas.py` (the HOTD2 id conversion of the stage programs; only the civilian block survives, now `typing_civilian.py`),
`typing_model_bindings.py`, `typing_model_map.cpp`. `typing_layouts.py` is now a single registry of the Tod_e table addresses (+ exe sha256 / PE timestamp
check) instead of per-build relocation. `typing_name_font.py` and the wordmark code read only the TOD folder.

## Scenes
`scenes/st1_play.scene` now has `env default` (the `env st1evtbl.bin 0x0097A208 0x0097A28C` range does not exist in TOD's file; the world sets its own
environment every frame once a stage is loaded).

## Why the stage programs can be copied raw (evidence)
Old bank vs raw `evt/*.bin`, same length, 7275 changed 16-bit halves in the 12 programs: every one is camera + 0x4000, file + 0x10000, a model /
motion id of the old maps, a pol / tex / motion-file name-table renumbering, or the same +0x4000 on a 16-bit half (31 halves of the motion-file kind
(ops 0x56 / 0x57) and similar shift by one in the Hod2 name table; they are ids too). No operand outside ids differs. Words per section: see
`tools/check_typing_bank.py` output.

## The 85 HOTD2-version files (opened by the old build, bytes differ between the HOTD2 and the TOD folder)
All are in the pristine folder under the same name. The bank carries the TOD bytes of all cam, evt, pol and tex ones (cam: all 23 TOD cam files; evt: comevtbl,
st1evtbl and the other programs; pol/tex: 17 + 17, `boss1z` was added to the default set for this). The 39 mot files stay in `mot/` (read through
the Tod_e motion tables; the bank carries only their id list as the identity motion map).
* cam (10): cp_demo, cp_end, cp_st1, cp_st2, cp_st3, cp_st4, cp_st5, cp_st6, cp_test, cp_train
* evt (2): comevtbl, st1evtbl
* mot (39): assb, bat, boss1, boss2, boss3, boss4, boss5, boss6, cha, cibi, debu, ebi, frog, g, gold, hzom, kage, kame, katana, komono, komono_niwa, ksei, lsr, mol, nick, nya, ono, people, player, player1, player2, player3, player4, player5, player6, skag, szom, trn, zom
* pol (17): boss1z, boss2, boss3, boss4, boss5, boss5b, common, etc_2, komono_1, kyoukai_garasu, player3, znebi2, znebi3, znebi4, znonoo, zsass, zstin
* tex (17): boss1z, boss2, boss3, boss4, boss5, boss5b, common, etc_2, komono_1, kyoukai_garasu, player3, znebi2, znebi3, znebi4, znonoo, zsass, zstin

Full table with "bank / folder" per file: (the old `hotd2_version_files.txt` was deleted 2026-12-07 with the bank-out folder; the table is regenerated by the importer).

## Requests / notes for the C++ merge
1. `TypingReference::Load`: accept version 6; drop the range checks that assumed namespaces (`native >= 32768` etc. still pass, nothing is >= 0x4000 now).
2. Sprites: `SourceSprite(raw id)`; reward sprite and every caller that adds `0x4000` (audio-ui spec).
3. Resource lookups by file id use the Tod pol / tex index (no `0x10000`); names are the plain TOD file names (alias names `typing_*` / `pol_typing_*` are gone).
4. Camera ids and civilian command operands carry plain ids; civilian callback switch must use the Tod VAs.
5. Sound: path is relative to the game folder, `sound/...`; no `Sound/` / `TypingSound/` prefixes; no embedded payloads (`SoundData` stays empty).
6. `MappedMotion` / `SourceModel` / `NativeSound` / `NativeEnemyModel` / `ExtraMotion` are identities or empty now; remove with their callers.
7. The en-US edition cannot be built from the pristine folder (UK words); `evt/st3evtbl.bin` / `st6evtbl.bin` are the UK variants.
