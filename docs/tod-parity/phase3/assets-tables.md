# assets-tables: pol/tex/mot/cam/evt/coli name tables, model->pol file, texture descriptors, palette banks

Method: Hod2 reader code in the port + Hod2.exe bytes; Tod_e located through code (Ghidra loaders FUN_00487ad0 pol, FUN_00487ca0 pol tex-load, FUN_004929e0/FUN_00493550 tex, FUN_00476080 mot, FUN_0040e320 cam, FUN_0047cca0 evt, FUN_0047cd50 coli, FUN_004873d0 palette) and checked by data scripts (pe.py). Machine-readable: assets-tables.json; per-file name->index maps: assets-tables_maps.json (pol, tex, evt, coli: Hod2 idx, Tod idx, counts, model id deltas, Hod2-only / Tod-only lists).
All tables are in the same record layout in both exes; only addresses, lengths and numbering differ. All VAs below: Hod2 -> Tod_e.

## 1. Pol side
| table | Hod2 | Tod_e | layout |
|---|---|---|---|
| pol file names | 0x4D0EF4 (first name at +4) | 0x4EFB78 | u32 char* per pol file id, 1-based; 326 / 355 files |
| id-list pointers | 0x4E794C | 0x508688 | u32 ptr -> s16 model ids, per file id |
| id-list counts | 0x4E803C | 0x508F20 | u16 per file id (also pol header = count*8+8 bytes) |
| model -> pol file | 0x4E83B4 | 0x509370 | u16 per global model id; Hod2 ids 0..8323, Tod 0..9284 (9285..9287 zero, then other data) |

ModelById algorithm (file = table[id]; find position k of id in file's list; k-th pol entry) is identical in FUN_00487ad0: proved. In both exes every listed id's table-file contains the id (checked all 8323 / 9284); 567 / 575 ids appear in more than one list, the table gives the owner.
Renumbering: 
- pol file ids shift by file name: delta 0 (25 files), +6 (202), +27 (85), +29 (14). Use name lookup (assets-tables_maps.json pol.files).
- 31 Tod-only pol files (boss5c..boss5h = 26-31, tod_* = 234..254, tod_etc 340, tod_etc2 341); no Hod2-only pol file in 1..326.
- model ids renumbered: same-name, same-length lists differ by constant runs (+49, +180, +61, +845, +55, +138 ...), 45 files are id-identical; 13 files have different list lengths (common 373->368, boss5b 362->121, komono_1 117->156, komono_4 1->224, komono_title, tutorial 50->42, znassb, znonoo, znonoopa, zsass, zstin, player1-4, logan, boss5 ...). So HOTD2 native model ids hard-coded in the port (0x136F, 0x13A2, 0x10D2 ...) are NOT valid Tod ids; they must be re-derived by file name + list position. Cross-family: model id constants.
- Link to MODEL-ID-AUDIT: the typing bank ids are Tod exe ids + 0x4000 (kyoukai_garasu pos 0: exe 4740, bank 21124 = 4740+0x4000, 1 data point). Tod exe ids max 9284 < 0x4000. Likely, only one sample checked.
Readers to change: asset_store.cpp:335-339 (ModelById: 0x4E83B4, 0x4D0EF4, 0x4E803C, 0x4E794C), :703 (PolFileName 0x4D0EF4); world.cpp:389,442,494,1886; world_typing_report.cpp:83; world_typing_drill_result_visuals.cpp:72; world_typing_challenge.cpp:121; world_st2_komono.cpp:142 (0x10D2 is a Hod2 id!); play.cpp:632,2058,2064; tools: import_typing_reference.py:414-448 and typing_model_map.cpp:34-50 already hold the Tod addresses (0x4EFB78/0x508688/0x508F20/0x509370 confirmed correct); remaster.py:44, skel_pose.py:83,141.
Confidence: proved.

## 2. Texture side
| table | Hod2 | Tod_e |
|---|---|---|
| tex file names | 0x4D1410 (n=1..443; n=444 null) | 0x4F0108 (n=1..548; 549,550 null) |
| descriptor array ptr | 0x55B9B8 | 0x5872C8 |
| descriptor count (s16) | 0x55C0A8 | 0x587B60 |
Both name tables run directly into the mot name table (Hod2 0x4D1B04 = n 445, Tod 0x4F09A4 = n 551), so ListTextureFiles must bound n (Hod2 <=443, Tod <=548, or stop at first null for Tod: 549 null) instead of "8 misses". Tod has no duplicate names (Hod2 neither; "first wins" in AssetStore::Open is harmless).
Descriptor (16 B): u16 w, u16 h, u32 format, u32 offset, u32 texture id (ReadTextureDesc offsets 0,2,4,8,12 unchanged). Compared 9495 records of same-name/same-count files: w,h,format,offset equal except 190 records in 20 files (boss2, boss4, etc_1/2, komono_souko, kyoukai_garasu, scr_item*, ...); **texture ids all differ** (global renumber, deltas +16 x2041, +1236, +1039, +147, ...). Anything keyed by Hod2 texture id or tex file index needs a name-based remap (cross-family: typing bank fileIndex users, asset_store.h:79,126, redBloodTextures_).
File index renumbering by name (Hod2->Tod): -31 (36 files), -24, -21, 0 (25), +6 (202), +27 (85), +28 (2), +29 (25), +30, +63 (10), +65 (20), +104..+108, +121. Hod2-only (5): scr_dc_common, scr_dc_taiken, scr_setumei, scr_setumei_e, scr_dc_option (Dreamcast/HOTD2 screens, not in Tod). Tod-only: 110.
Count differences (29 files): common 85->80, boss5b 7->2, char_adv05 66->79, char_adv06 58->71, komono_1 6->8, komono_4 0->3, komono_title 7->10, tutorial 51->41, znassb 27->29, znonoo 28->33, znonoopa 32->36, zsass 23->27, zstin 24->22, player1-4 +13, logan +13, boss5 23->18, scr_common 76->67 ...
Readers: exe_image.cpp:10-12,84-100 (ListTextureFiles), :120 (ReadTextureDesc), asset_store.cpp:260-266 (Open; also loads "Hod2.exe" at :251, must open Tod_e.exe). Confidence: proved.

## 3. Palette banks (LoadPaletteBanks)
Hod2 0x57A010 -> Tod 0x5B48E0 (consumer FUN_004873d0 passes it to FUN_004bee10). Entry 12 bytes: s16 pad, s16 0x10, u32 ptr to 16 x u16, s32 16 (reader adds +2; same loop works). Hod2 50 banks, Tod 59. Tod bank i+1 == Hod2 bank i byte-for-byte for 28 of 50; 22 differ (edited palettes). Tod index 0 is an extra bank, so every Hod2 palette index maps to +1 (cross-family: palette index users, asset_store.cpp:663 banks_/Palettes()). Reader: exe_image.cpp:103-118. Confidence: proved (layout), likely (index +1 rule: from content matches only, the 22 edited banks assumed to follow the +1).

## 4. mot / cam (file name + id lists)
- mot names Hod2 0x4D1B00 -> Tod 0x4F09A0 (49, 1-based, identical names and indices); id ptrs 0x4E2B14 -> 0x500B78; counts 0x4E2BDC -> 0x500C40. Id lists renumbered (per file delta 2/29/36/39/41/43/44/57; boss2, gold, hod1, player2/4/6, playerend, trn longer). Only 6 mot files are byte-identical (so file contents differ too: motion family).
- ticks per motion id: Hod2 0x4E07D0 -> Tod 0x4FE640 (s16; 884 of 888 paired ids agree; outliers ids 705/736/739/743 in player/player3). Likely.
- cam names 0x4D1BC8 -> 0x4F0A68 (23, identical); id ptrs 0x4C470C -> 0x4DAC40; counts 0x4C476C -> 0x4DACA0 (cp_* delta +16, op_* +34; cp_demo 18->34, cp_st4 40->42, st5 14->15, st6 16->21, end 6->10, train 12->15, test 1->4).
Readers: anim.cpp:12-15 (and ListMotionFiles :54-75, "8 misses" bound: Tod mot has 49 entries then next table - bound at n<=49), camera.cpp:11-13,19. Confidence: proved (names, ptrs, counts); ticks likely.

## 5. evt / coli
- evt names Hod2 0x4D1C58 (20) -> Tod 0x4F0B0C (13). Hod2 stage tables started at 0x4D1C7C (= entry 9). Tod order: 0 adv2, 1 adv, 2 com, 3 end, 4 st1 .. 9 st6, 10 traevtbl (new), 11 trnevtbl, 12 lesevtbl (new). Gone: STAGE_COM, STAGE_COM2, START_COIN, STAGE1..6_SE.
- mode -> table index: Hod2 0x579928[mode] (s32; modes 0..6: 4..10, 7,8: -1, 9:3, 10:1, 11:0), added to base 0x4D1C7C. Tod 0x5B3F94[mode]: 0..8 -> 4,5,6,7,8,9,10,11,12; 9,10 -> -1; 11 -> 3, 12 -> 1, 13 -> 0; index straight into 0x4F0B0C (FUN_0047cca0). Tod modes >= 7 are shifted +2 vs Hod2 (7,8 new = trn/les; Tod mode 6 -> traevtbl where Hod2 mode 6 -> trnevtbl: check). Reader: world.cpp:1808-1848 (LoadStageTable).
- coli names Hod2 0x4D1CAC (14: bs1-6, coli0-6, coliT) -> Tod 0x4F0B50 (9: coli0-6, coli2, coliT, 0-based). The port does not read it: names hard-coded at world_collision.cpp:37-44; Tod's index 7 repeats coli2.bin.
Confidence: proved (names/lists); mode table proved by data, semantic of mode 6 unknown.

## Open / unknown
1. Exact end of the model->pol file table in Tod (>= id 9284; 9285..9287 are 0, then unrelated data): only the max listed id is known.
2. Tod mode 6 -> traevtbl vs Hod2 trn: confirm what mode 6 is in the port (cross-family: events).
3. Which palette index users exist in Tod code and whether Tod palette 0 (extra) is used (palette family).
4. Per-id motion ticks outliers (4) not explained; confirm in motion family.
5. Texture id / model id / pol-file-id constants hard-coded in the port (0x10D2, 0x136F, 0x13A2 ..., fileIndex literals) were not enumerated here; they need the name-based map (assets-tables_maps.json).
6. The +0x4000 relation of bank model ids has one sample only.
