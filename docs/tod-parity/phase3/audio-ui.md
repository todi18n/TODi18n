# Family audio-ui: sound tables, front/title/menu tables, sprite tables, camera tables, subtitles, menu font

Target exe: `~/todi18n-inv/Tod_e.exe` (PE timestamp 0x3B5B8887, the July 2001 build, image base 0x400000; sha256 5ae36473...).
Finding that matters for everybody: **this exe is the "LEGACY" build of `tools/typing_layouts.py`** (zero delta).
Every legacy address in `tools/import_typing_reference.py` / `typing_layouts.py` (0x5BC050, 0x5CA658, 0x4DACA0 ...) and every
"Todus 0x..." data address in the port comments is already the VA in this Tod_e. The `0x3A1CF9B4` delta table is for the Nov-2000 RIP
exe and must NOT be applied to this file. Code addresses quoted below were decompiled from Tod_e in Ghidra (read-only).
All checks were done by byte comparison with Hod2.exe through `~/todi18n-inv/pe.py` plus Ghidra decompiles of the Tod_e readers.

Conventions: "idx" = table index. Strings in the sound tables are UPPERCASE with `\` (a few voice records use `\\`, see 1.3);
the files on disk (`sound/SE/COMMON/...`, `sound/voice/com/...`, `sound/bgm/...`) are lower/mixed case, so the reader needs a case-insensitive
open on Linux and must collapse `\\` to one separator.

## 1. Sound tables (reader: `SoundTable::Load` src/game/sound_table.cpp:20-60, `ResolveSound` :63-157; `sndExe.Load("Hod2.exe")` at
src/port/tools/play.cpp:971-975, src/port/tools/scene_viewer.cpp:112-116, `exe.Load` in src/port/tools/snd_play.cpp:38-40, model_gallery.cpp:140)

Reader in Tod_e = `FUN_00494A20(id)` (Hod2 Snd_PlayGameSound 0x41CFD0). Decision tree identical (id>>28: 0 SE, 1 BGM, 2 voice, 8 stop),
path prefixes at 0x5CED48 `Sound\SE\`, 0x5CED3C `Sound\bgm\`, 0x5CED2C `Sound\Voice\`; channels 0x11 coin SE (ids 0x21A9 / 0x121A9), 0xF BGM, 0x10 voice.

### 1.1 SE table  (Hod2 0x5845F8, 324 recs -> Tod_e 0x5CA658, **332 recs**)
Record 0x34 bytes: u32 id, char file[0x30] (relative to `Sound\SE\`). Same layout (proved: 300 ids have identical id+file, remaining differences below).
* **No 0xFFFF terminator record in Tod_e.** The original loop (`FUN_00494A20`) still tests `== 0xFFFF` and would walk into the loop lists; the table ends at 0x5CE9C8
  where the loop list starts. Use the fixed count 332 (0x5CA658 + 332*0x34 = 0x5CE9C8).
* ids are NOT renumbered for shared files, with one exception: Hod2 `DC_SE\STAR_44 0xF00A9, STAR2_44 0x1000A9, MOV_RANK_22 0x1100A9, MOV_RANK2_22 0x1200A9,
  TIME_CNT_16 0x1800A9, TIME_UP_16 0x1900A9, SHOSE_44 0x1A00A9` are Tod ids `0x600A9, 0x700A9, 0x800A9, 0x900A9, 0xA00A9, 0xB00A9, 0xC00A9`
  (the DC_SE block lost its unused entries and shifted). Everything else (STAGEn_SE, COMMON, COMM3, COMMON2, START_COIN, DAMEGE_*) keeps its id.
* Hod2-only (gone in Tod_e): ETC `0x15A9 vo_title_16k`, `0x115A9 vo_RELOAD_16`, `0x215A9 vo_SHOOT_16` (files exist in sound/SE/ETC but no table row; the TOD title voice is voice id 0x20000131);
  DC_SE TOY_GUN1, UFO, UFO_OFF, AIR_GUN, AIR_G_REL, GRENADE, GR_REL, MAGNUM, MCHN_GUN, RULE1(+_OFF), RULE3, SHOT_GUN, TRUNK (0x600A9..0xE00A9 old, 0x1300A9..0x1700A9).
* Tod_e-only: 9 x COMMON2 (`0x5417A9 BUZZER2, 0x5517A9 MISINPUT1_22, 0x5617A9 MISINPUT2_22, 0x5717A9 GODHAND_11, 0x5817A9 ITAMIDOME_11, 0x5917A9 KIDOU2_22,
  0x5A17A9 ATTENTION, 0x5B17A9 PC_OPEN_11, 0x5C17A9 WINDOW_OPEN3_22`) and 12 x TYPOD_Y (`0x36A9 BOOK_S1, 0x136A9 PAGE4, 0x236A9 BOOK_L1, 0x336A9 BOOK_CLOSE2, 0x436A9..0x636A9 MAKIMONO1-3,
  0x736A9..0xB36A9 TYPING1-5`; the title key stroke 0x836A9 = TYPING2).
* Of the 332 file names, 298 exist under sound/SE; the 34 missing are all `*_OFF.WAV` stop markers (no file, the id is only matched against the loop-off list).
* Confidence: proved (layout via Ghidra decompile of FUN_00494A20 + byte equality; file existence against tod_files.txt).

### 1.2 Loop lists  (Hod2 0x5887FC / 0x5888B0, 44 ids each, 0xFFFFFFFF terminated -> Tod_e 0x5CE9C8 / 0x5CEA80, 45 ids each, same terminator)
Parallel arrays: `ids[i]` plays looped, `offIds[i]` first runs the stop-looped-SE command (Hod2 `Snd_StopLoopedSe`, Tod_e `FUN_004C3BC0(0,0x300A0,0)`). Scan stops at first hit, same in both.
Tod_e differences: entries 0-1 are `0x80000001` (never matches; replace Hod2's UFO/RULE1 DC entries), entry 4 added (`0xF00A9`->Tod id, off `0x1000A9`); the rest equal.
Proved (lists compared id by id).

### 1.3 Voice table  (Hod2 0x580448, 467 recs -> Tod_e 0x5C3DB8, **744 recs**, exactly 0x5CA658-0x5C3DB8)
Record 0x24 bytes: u16 group, s16 number (-1 = empty slot, Tod_e: 4 empty slots at idx 485, 521, 544, 629), char file[0x20]. Index = `id & 0xFFF`.
* The `group` word is NOT consistent between exes (Hod2 2..9 = COM,ORG,ST1..6; Tod_e 9..16 = COM(9) ORG(10) ST1..ST6(11..16)). The Tod_e reader ignores it (only `number != -1` is tested), so do not use it.
* Index renumbering by file name (all 463 non-empty Hod2 voices exist in Tod_e): Hod2 idx 0..56 -> same idx; 57 -> 58; 58 -> 57; 59 -> 310; 60 -> 314; 61 -> 320; 62 -> 327; 63 -> 329; **64..466 -> +277**.
  Voice ids used by native Hod2 code (0x2000xxxx) therefore need this remap; TOD-native ids are used as is. 4 Tod_e records (idx 0..3) contain a doubled backslash (`COM\\22_GA.WAV`, `COM\\22_J`, `COM\\49_C`, `COM\\53_M`).
* All 740 non-empty file names exist under sound/voice (case-insensitive). Proved.

### 1.4 BGM tables  (Hod2 0x580354 / 0x5803F8 -> Tod_e 0x5C3CC0 / 0x5C3D68)
`char*` tables (pointers into .data strings, null = none). Table A: 41 used entries (Tod_e has one extra null slot at idx 41, pointer gap 0x5C3D64), table B: 20 entries.
All entries equal Hod2's by index (A[0]=ST2_AR ... A[40]=ITEM_SELECT, B equal): **no renumbering**. Selection in Tod_e: `DAT_00A37038 == 6 && DAT_00A39F40 == 0` -> table B (same as Hod2 gameState 6 / altFlag 0).
Loop rule differs: Tod_e plays once only ids `0x10000009` and `0x10000025`; Hod2 additionally `0x10000014` (HOD1_ADV) - drop `0x10000014` from `BgmPlaysOnce`. `0x1xxx` sets current BGM `DAT_00A37184`. All 38+ files exist. Proved.

### 1.5 Source sites to change
* `SoundTable` constants (sound_table.h:44-50: kSeTable, kVoiceTable, kBgmTableA/B, kLoopSeList, kLoopOffList, kVoiceCount 467 -> 744, kBgmCountA 41, kBgmCountB 20, SE count fixed 332, loop terminator).
* `SoundTable::Load` loop `exe.U32(a) != kSeEnd` (sound_table.cpp:25) must become a count; `ResolveSound` BgmPlaysOnce (sound_table.cpp:14).
* `ExeImage` instance for sound: play.cpp:971-975, scene_viewer.cpp:112-116, snd_play.cpp:38-40, model_gallery.cpp:140 (SoundTable users), attraction_audio.h:81, world_sound.h:15/36.
* Native Hod2 sound ids still compiled into the engine (play/model_enemy_sounds.h `0x216A9`, `0x1317A9`..., typing_sound_groups.inc, world_*.cpp `Sound(0x121A9)`): SE ids exist 1:1 in Tod_e except the 7 DC ids, voices need 1.3.
  `TypingReference::NativeSound` (world.cpp:257-259) currently does the native->TOD translation through the bank; with a direct Tod_e table it reduces to the rules above.

## 2. Sprite tables  (reader: `SpriteTables::{Load,TextureFile,TextureId}` src/game/sprite.cpp:195-201; sites world_menu_sprites.h:10, world_tod_menu.cpp:59, scene.cpp:758 `MakeSpriteDraws`, model_gallery.cpp:759, play.cpp:2018)
| table | Hod2 | Tod_e | count | notes |
|---|---|---|---|---|
| sprite id -> texture file idx (u32) | 0x57A5BC | **0x5BC050** | 2979 -> **3956 (0xF74)** | bound check in Tod_e `FUN_00493000`: `id < 0xF74` |
| sprite id -> texture id (u32, bit31 = ?) | 0x57D448 | **0x5BFE20** (= 0x5BC050 + 0xF74*4) | 2979 -> 3956 | passed to the quad builder `FUN_004C3E50` |
| texture-file state byte array | 0x9C7328 [file*12] | 0xA34FC8 [file*12] | runtime | `== 4` loaded test, not an exe table |
Code: Spr_Draw = `FUN_00493000` (plain, uv 0,0,1,1), atlas variant `FUN_004930B0` (Hod2 0x41C630 / 0x41CCE7). Quad corner table (Hod2 0x598B78 {1,3,3,3,1,1,3,1}) = Tod_e 0x5E6778 (used by `FUN_004BF330`); the port holds it as a constant (sprite.cpp:21).
* File index space: Tod_e texture-name table 0x4F010C (548 names, see family `assets` / MODEL-ID-AUDIT) - NOT the Hod2 index space. 17 Hod2 file indices shift.
* **Sprite ids are renumbered/re-purposed**, not shifted: Hod2 ids 0..~26 of scr_* sheets move (-9/-12), ids 27+ in Tod_e are mostly TOD sheets (scr_tod_*). Texture ids differ too (e.g. font 0xEC2 -> 0xF65).
  Only the TOD id means anything in Tod_e: `SourceSprite(0x4000 + raw)` in the port already uses `raw` = Tod_e table index (tools/import_typing_reference.py:473-474 reads exactly 0x5BC050/0x5BFE20; docs importer-layout.md "3956 of 3956").
  So: replace `SpriteTables` by a Tod_e reader (file = U32(0x5BC050+4*id), texture = U32(0x5BFE20+4*id), n = 3956) and drop the `id >= 0x4000` special case (all ids are plain Tod ids). Native Hod2 sprite ids in the engine (e.g. 0xAFF arrow, 0xA28/0xA29 gun icons, 0x43E GAME OVER, 0x7F2 tilde, route-map 0xCE.., title logo list) must be re-expressed in Tod ids; only the font and subtitle families are mapped here (sections 4, 5). Confidence: tables proved (Ghidra + 3956/3956 importer check), id correspondence of other Hod2 ids UNKNOWN.

## 3. Camera tables  (reader: `ListCameraFiles` src/game/camera.cpp:16-31 (consts :11-13), `CameraBank::Load` :102, scene.cpp:260; CameraDirector src/game/event_runner.cpp:60-90,227+; shoot_camera.cpp:393-402)
| table | Hod2 | Tod_e | layout |
|---|---|---|---|
| camera file names (char* x 24, slot 0 = null, slots 1..23) | 0x4D1BC8 | **0x4F0A68** | identical names/order (23 files) |
| per-file camera-id list pointers (u32 x 24) | 0x4C470C | **0x4DAC40** | pointer to s16[count] |
| per-file counts (s16 x 24) | 0x4C476C | **0x4DACA0** | |
| camera id -> file idx (u8 per id) | 0x4C479C | **0x4DACD0** (= counts + 0x30) | proved: all 452 ids point back to their file (418 in Hod2 likewise) |
Total ids 418 -> **452**. Per file the id ranges moved (Tod id = Hod2 id + k): cp_demo 0..33 (18->34 ids), cp_demo2/title/tuto/gmovr/cp_st1/st2/st3/st4 +16, cp_st5 +18, cp_st6 +19, cp_end +24, cp_train +28, cp_test +31 (1->4 ids), op_* +34.
Files with byte-identical content in both games: cp_demo2, cp_title, cp_tuto, cp_gmovr, op_*; the rest differ (more paths in TOD). Camera ids named in native code therefore must be Tod ids (src/game/camera_ids.h `Cam()/PathKey()` currently adds 0x22 for HOTD2 paths; that rule only holds for the op_* range).
Other camera director tables (read only by the port, `0x…` Hod2 -> Tod_e):
* setup-fn table 0x576C14 (27 code ptrs, `SubmodeSetup`) -> **0x593080** (same 27-slot pattern incl. the "hang" fn 0x40CC50 slots; the port only keeps the pointer value; delta +0x1C46C).
* preset poses 0x576CF0 (24 B: 3 f32 pos, i32 pitch, yaw, roll; 3 poses) -> **0x593158**, first 3 poses byte-equal; the path-end tick table `0x576D38[path]` (i32) -> **0x5931A0** (importer docs "pose 0 differs" refer to the other build).
* gameplay start-fn table 0x576B20 (8 ptrs, [4]=GameStart4, [6]=GameStart6, [7]=GameStart7) -> **0x592F88** (code ptrs 0x40C9A0 / 0x40CAC0 / 0x40D2F0).
* look-table pointers 0x576C04 (4 ptrs) -> **0x593070**; 64-byte tables 0x576B44/0x576B84/0x576BC4 -> **0x592FB0 / 0x592FF0 / 0x593030**, byte-equal (proved), `0x576C0C` -> `0x59307C`.
* player-fn / route table 0x579E90 (ptrs at [0],[1], then route-offset floats; read by `SetPlayerFn` and world_player.cpp:791) -> **0x5B4760**, same layout, floats equal; [0],[1] ptrs 0x486300 / 0x4865E0; the model-id words at 0x579F58..0x579FCC (-> 0x5B4828..) are shifted (0x93B -> 0x96C, 0xAA8 -> 0xB57 ...: cross-family `models`/player).
Proved by byte comparison unless marked. Source sites to change: camera.cpp:11-13, event_runner.cpp:64,244,246+, shoot_camera.cpp:393,402, world_player.cpp:787-791,1155,1287.

## 4. Menu text font  (src/game/menu_text.cpp: MenuGlyphs :55-80, MenuText :83, MenuTextAdvance :106, MenuNum :128-136; users: world_tod_menu.cpp:29, world_typing_drill.cpp:18, world_tod_password.cpp:133, stage_results.cpp, play.cpp:2225, model_gallery.cpp:763 ...)
Tod_e functions: MenuText = `FUN_0047BCA0` (Hod2 0x487CA0), MenuNum = `FUN_0047BEE0` (0x487EE0), glyph sprite emit `FUN_0047C050`.
| item | Hod2 | Tod_e | note |
|---|---|---|---|
| char -> sprite id (s16 per ASCII code; 0 = none) | 0x56AED0 | **0x503478** | same indexing (`c*2`); ids all renumbered: digits 1900..1909 -> 2027..2036, A..K +127/+129, L..S 1921..1928 -> 2049..2055,2057, T..Z 1955..1961 -> 2084..2090, a..z 1929..1954 -> 2058..2083 |
| digit sprite ids (overlaps the char table at '0') | 0x56AF30 | 0x5034D8 | = char table + 0x60 |
| '~' sprite | id 0x7F2 literal | id **0x86F** literal | in code |
| char cell width 16.0 | 0x55DCF0 | 0x4DA870 | f32 |
| right-edge 320.0 | 0x4C49CC | 0x4DA6D8 | f32 |
| per-char right-align 8.0 | 0x4C43A0 | 0x4DA534 | f32 |
| lower-case drop 7.0 | 0x5644FC | 0x4E2178 | f32 |
| 'C'/'G' shift 3.0 | 0x4C49C0 | 0x4DA4C4 | f32 |
| row height 24.0 | 0x4ECB84 | 0x4F4478 | f32 |
| digit x offset 32.0 | 0x56AFD0 (f64) | 0x503580 (f64) | |
Semantic differences: flag 4 scale 0.8 (0x3F4CCCCD) same; **MenuNum in Tod_e prints 4 digits (thousands at x-16, `(v%10000)/1000`)**, Hod2 prints 3; the other flags (0x10 red, 0x40 grey 0.6, 0x100 depth 0.9, 0x8 alpha 0.5) are equal. Since every value is a constant (16/24/8/7/3/320/32) the clean rewrite should use literals and read only the char table (128 s16) and `'~' = 0x86F`. Confidence: proved (decompile + values).

## 5. Subtitle / dialogue tables  (src/game/hud.cpp:461-486 `SubtitleTables`; users hud.cpp TextLine/SubtitleSprites, world_*; play.cpp g_subtitles.Load)
| table | Hod2 | Tod_e | layout |
|---|---|---|---|
| group records 16 B: s16 image sprite id, s16 duration, f32 x, f32 y, u32 flags | 0x589DA8 (401 groups) | **0x593FD8** (402) | same; image id is a Tod sprite id (Hod2 819 -> Tod 928); rows 0,1,2 equal |
| voice line -> 3 groups (s16 x 3: 1P, 2P?, intro) | 0x58B6B8 (241 lines) | **0x5958F8** (244) | same, first rows equal |
| text records 64 B: f32 x, char text[58], s16 threshold @0x3E | 0x58BC68 (373) | **0x595EB0** (375) | same; 244 distinct strings shared |
| group -> 4 records (s16 x 4) | 0x5919A8 | **0x59BC70** (402 x 8 B) | same; first 5 rows equal |
| glyph map (s16 per char, sprite ids) | 0x55E054 | **0x4DBCF8** | ids renumbered (+114: 1574 -> 1688) |
`GroupForVoice` row index = voice-line * 3 + k (k = players, or 0 in modes 10/11). Importer evidence: tools/import_typing_reference.py:167-170. Proved for layout; the Hod2 -> Tod record index correspondence is by text, not by index.
(Cross-family: voice-line ids come from event scripts / enemy code, family `events`.)

## 6. Front screens / title / menu tables (src/game/world_front.cpp)
* `FrontScreenAdd` (0x0049E950 + LoadImageA loader 0x49E9F0, world_front.cpp:299-318) and every name table it is fed: boot logos 0x588CCC..0x588DD4 (`tex\segalogor_xx`, `tex\empireBlack_xx`), menu background `tex\hod2title00..11` (0x597B60 stride -0x14) and the 8 label groups 0x597954..0x597AE8 (arcade/original/training/boss/ranking/option/network/exit bitmap names): **no counterpart in Tod_e**. None of those files exist in the TOD install and Tod_e has no string for them; the only LoadImageA user in Tod_e is `FUN_004765C0`, loading `.\tex\scr_etc000..003.bin` (strings 0x5B3BCC..0x5B3C14, via `FUN_00476AF0`, plus a CreateFontA font), which the port does not use. => delete FrontScreenAdd, BootFrame logos and the Hod2 menu bitmaps; the TOD menu is the bank-driven classic menu already. (24 reads/678 distinct per callers.json are all HOTD2 data.)
* Title scene tables (Hod2 0x576AEC section list s16[12] -1 terminated; 0x576B04 objects `{s16 model, s16 flag}` x N, world_front.cpp:482-490 and play.cpp:628-630): Tod_e **object table at 0x591000** (4-byte records, same layout; obj 1 = 0x1887, 2 = 0x18B7, 3 = 0x18B8, 0x22 = 0x18C0, 0x2E = 0x18A9 proved against `TodTitleInit`'s hard-coded kObjects/kModels in world_tod_front.cpp:70-71); the section list at 0x590FE8 holds `{58,-1,...}` and is NOT the title's (the TOD title list {1,2,3,0x22,0x2E} is built in code, so the port constants are right; location of the original's list: unknown). Model ids are Tod ids (family `models`).
* Other Hod2 front tables, HOTD2-only (no TOD use; TodFront() bypasses them): NextMode `0x4E1014` s8[mode] (no Tod_e copy found; TOD flow is hard-coded in port code; world_front.cpp:39, world_front_tut.cpp:93), PRESS START mode table `0x4C4B90` (s16[mode], HOTD2 branch only, :219), cheat string `0x5978C0`, pad masks `0x5978C8/D0/D8`, demo table `0x589828` (0x14-byte rows, :738-770), tutorial part list `0x597BE4`, lives table `0x4D0EDC` (value is just 1,2,3,4,5 -> use a literal; world_modes_menu.cpp:95,106), logo fade floats `0x4C4CC0/C8/C4380/C436C`. All reached only from non-TOD branches or are literals.
* Boss/typing save tables `0x57A354` (world_modes_menu.cpp:22,45): not an exe read (port save format), nothing to map.

## 7. Open / unknown
1. Hod2-sprite-id -> Tod-sprite-id map for every native sprite id the engine still uses (non-font, non-subtitle): the tables are proved, the correspondence is not (a name+rank heuristic gives equal sprite/texture counts for 89 of 111 shared sheets but fails inside scr_org (font has a gap at 2048), so it needs per-id review). Needs the texture-descriptor family (global ids) to be done properly.
2. Hod2->Tod model ids at 0x579F58..0x579FCC (player block) and 0x58A130 glyph-model table (= Tod_e 0x58A130, char c at +2*c, proved by s16 search 7056,7063,7335,7061 at 0x58A172): model family, only noted.
3. Where Tod_e keeps the original's title section list (not at 0x590FE8); irrelevant unless a pure-table title is wanted.
4. Semantics of the high bit (0x80000000) of the sprite texture id (`texture & 0x7FFFFFFF` in the port).
5. TOD-side owner of the route table `0x597890[mode]` (event_runner.cpp:739, world_st2.cpp:135): importer says Tod_e 0x5E45B0 (family `events`).
6. Voice `group` word and the 0xFFFF SE terminator are not used by Tod_e (see 1.1, 1.3); no need to resolve.
