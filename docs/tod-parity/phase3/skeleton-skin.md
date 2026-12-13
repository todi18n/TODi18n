# skeleton-skin: skeletons, prop skeletons, skin defs, attach tables, TodModel, civilian/bat draw data

Method: port readers (`src/game/anim.cpp`, `props.cpp`, `skin.cpp`, ...) give the Hod2 layouts; Tod_e found by structure (pointer-wildcard byte search from a leaf skeleton node to its parent pointer table), then every record of each table compared Hod2 vs Tod with `pe.py` helpers (`scratch/skh.py`, `scratch/skin_cmp.py`, `scratch/modmap.py`). Ghidra used only to read FUN_00472e40 (Tod bat per-slot draw = Hod2 0x40F960/0x40F4F0 tail). Machine-readable: `skeleton-skin.json`; id maps: `skeleton-skin_idmaps.json`. Pol/mot name tables are in `assets-tables.md` (cross-family, not repeated).

Summary: **all layouts equal; only addresses and ids differ.** Skeleton type numbers, prop type numbers (0..28), skin-table kind numbers, mot file indices are unchanged; model ids and motion ids are renumbered.

## 1. Skeletons (LoadSkeleton, anim.cpp:10-11,26-52)
| table | Hod2 | Tod_e | n | notes |
|---|---|---|---|---|
| roots (u32 ptr per type) | 0x4E0430 | 0x4FE298 | 86 | delta +0x1DE68; entries 86.. are junk in both (0x9a7.. / 0x9d8..), bound loops at 86 |
| node counts (s16) | 0x4E0724 | 0x4FE590 | 86 | delta +0x1DE6C (NOT same delta as roots) |
| motion ticks (s16 per motion id) | 0x4E07D0 | 0x4FE640 | 1115 | |

Node record (identical): `u32 model; f32 off[3]; u32 flags; s16 index; s16 childCount; u32 child[childCount]`. Tod packs nodes at 0x18+4*cc; Hod2 pads. Read by pointer so no change.
Proof: for all 86 types the whole tree (depth, offset floats, flags, index, childCount) and the node count equal Hod2's. Model ids differ: per-node deltas +837/+841/+845/+961/+918/+973 (humans), +180, +49/50, +55, +61, +73/+79, +138, 0 (types 77..82 unchanged). 1197 of 1295 non-zero node ids equal the "same-name pol file, same list position" map (`idmaps.json model_hod2_to_tod_same_length_lists`); 90 sit in files whose list length differs, 8 (type 73, id 914 -> Tod 964 vs map 963) because id 914 repeats inside boss3's list. So reading Tod skeletons directly yields correct Tod ids; do not remap.
Sites: anim.cpp:10-15,26 (LoadSkeleton); literals 0x4E0430/0x4E0724 at world_enemy.cpp:226,739,1258,1304,1475,1604,1763; enemy.cpp:38; world_civilian.cpp:882,923; world_st2_enemy.cpp:458; world_st2c_boss.cpp:1913,1928; world_st4_boss.cpp:1624,1637; world_st4_enemy.cpp:372,388; world_st1b_bats.cpp:189,391; world_tutorial.cpp:1426,1483; world_typing_drill_visuals.cpp:114 (0x39*2); model_catalog.cpp:112 (comment/audit); world_internal.h:852 + world_player.cpp:869 (ticks). `sk = U32(root)+0x18` = first child ptr, layout equal. Comment "0..63" in anim.h is stale (86). Confidence: proved.

## 2. Motions (anim.cpp ListMotionFiles/SplitMotionFile/MotionTicks, world.cpp:534,543)
| table | Hod2 | Tod_e | note |
|---|---|---|---|
| file names | 0x4D1B00 | 0x4F09A0 | idx 0 null, 1..49 names+indices identical (stop at 49: loop "8 misses" would run into next table) |
| id ptrs | 0x4E2B14 | 0x500B78 | s16 ids per file |
| id counts (u16) | 0x4E2BDC | 0x500C40 | 8 files longer in Tod (boss2 38->40, gold 19->26, hod1 38->39, player2 21->23, player4 27->28, player6 4->5, playerend 15->48, trn 8->19) |
| id -> file (u8) | 0x4E2C40 | 0x500CA8 | indexed by motion id; Tod has 4 pad bytes after the counts; checked every listed id (1 duplicate id 896 resolved last-wins like Hod2) |
Motion ids are renumbered per file (shifts +2, +29, +36, +39, +41, +43, +44, +57 ...). Ticks per id equal after renumbering (884/888 paired; 4 are +1 in Tod). `idmaps.json motion_hod2_to_tod`: equal-length files by position (flag eqlen, certain by ticks), longer files aligned by tick sequence (flag aligned-by-ticks, likely). Port-hard-coded motion ids (cross-family; e.g. NativeMotion, EnemyMotion calls) need this map or re-derivation. Confidence: proved (tables), likely (aligned ids).

## 3. Prop skeletons (PropSkeleton::Load, props.cpp:75-100)
roots 0x4D5390 -> 0x4F4370 (delta +0x1EFE0); counts s16 0x4D5404 -> 0x4F43E8; interp bytes 0x4D5440 -> 0x4F4424 (delta +0x1EFE4).
Hod2 has 29 types (0..28), **Tod 30**: type 29 is TOD-only (count 46, root 0x4F42B0, 45 children all model 3414). Types 0..28: counts, interp bytes, tree shape (depth/index/childCount) identical; models renumbered (+180, +49, +79, +709, +710, +73, +138, +40, +55, +60, +61, 0 ...; 560 of 674 ids agree with the list-position map, rest in different-length files). Node record `u32 model; s16 index; s16 childCount; u32 child[]` equal. Sites: props.cpp:78,80,82; props.h comments; world.cpp:550 PropSkel. Confidence: proved.

## 4. Skin defs (LoadSkinDef / SkinDefsByModel, skin.cpp:9-65)
Table of 86 `{u32 n, u32 defs*}` pointers: Hod2 0x52ED08 -> Tod 0x555E58 (delta +0x27150). Same kind numbering (index = skeleton type); null-entry sharing identical (Hod2 0x52ED00 / Tod 0x555E50). Entries >= 86 are junk in Tod (0x3b000000, 0x43dc0000, ...): change loop bound 0x60 -> 86. n and null pattern equal for all 86 kinds.
SkinDef (0x38): `u32 model; u32 vt*; {u32 count; f32* src(count*6); s8* groups}[4]`; vt header (0x18 bytes: off2 +0xC, size2 +0x10, a +0x14, b +0x16), the vertex-reference table and all src/groups arrays are byte-identical for all 103 defs (compared with `skin_cmp.py`); only `model` differs (97 of 104 defs agree with list-position map, 7 in changed files). Exception: kind 23 def 1 is `{9, <model-id-like value>}` (Hod2 8121 / Tod 9094, = +973), not a skin; skipped already by `!InData(vt)`. SkinDefsByModel result keyed by Tod model ids when read from Tod. Fixed-offset readers: world_enemy.cpp:222,1706; world_tutorial.cpp:1379; world_typing_drill_visuals.cpp:92 (0x39); scene.cpp:469,542; model_gallery.cpp:231,274. Confidence: proved.

## 5. Attachment draw tables (AttachDraw4C, world_enemy.cpp:1710-1717, world_st5_actors.cpp:586-603, model_gallery.cpp:278-304, scene.cpp:535-536)
- Node-index tables stride 0x14 (4 skin node idx + base node at +0x10), 18 records each (0x168 B): Hod2 0x4ED1E0, 0x4ED348, 0x4ED4B0, 0x4ED618, 0x4ED780, 0x4ED8E8 -> Tod +0x271F0 = 0x5143D0, 0x514538, 0x5146A0, 0x514808, 0x514970, 0x514AD8. Byte-identical. (0x4ED1D0/shooting.h:61 and 0x4ED1D8/DC is another family.)
- Twin model table 0x4EDA50 -> 0x514C40: s16 pairs, entries 0..5 used; every id +49 in Tod (1972->2021, 1999->2048, ...; consistent with list-position map: proved).
Per-kind draw-function table 0x4EDAEC holds code pointers: not read by the port (comments only). Confidence: proved.

## 6. Civilians (CivDrawNode, world_civilian.cpp:1051-1100)
Face-animation table `{u32 byteList*, u32 count}[6]` Hod2 0x56B950 -> Tod 0x50E45C (modes 0..5, counts 21,38,34,13,20,56; byte lists at Tod 0x50E39C.. byte-identical; entry 3 count (13) doubles as faceTimer). Records 6/7 are not valid in either exe (mode 6 skips). Face value is a signed byte ADDED to the node-2 model id: still valid because Tod renumbering keeps the consecutive run. Sites 1059, 1074. Skeleton/skin of civilians follow sections 1/4. Confidence: proved for table, likely for "run stays consecutive" (not checked per face model).

## 7. Bats (BatSkelDraw, world_st1b_bats.cpp:361,429,446-455)
Tod equivalent: FUN_00472e40 (per-slot draw; uses its constants and wing models). Float pool moved: Hod2 -> Tod: 0x4E1FBC (0.016393) -> 0x4FFEF4; 0x4E1FC0 (0.0125) -> 0x4FFEF8; 0x4E1FC8..0x4E1FD8 (-544, -542.5, -542, -540.8, -515) -> 0x4FFEFC, 0x4FFF00, 0x4FFF04, 0x4FFF08, 0x4FFF0C. **0x4E1FC4 (80.0) has no neighbour in Tod**: Tod uses 80.0 at 0x4DB350 (that value is shared, not Bat-private). 0x4E1FDC (65536.0) / 0x4E1FE0 (32768.0) / 0x4E1FE4 (3.5) are used by other families (water, enemy angle fixes, boss3): not located here. 0.5 (0x4C43AC) and 1.0 (0x4C4380) pool constants: not located (cross-family `consts`). Wing models: Hod2 0x1371/0x1370 -> Tod 0x13BF (5055) / 0x13BE (5054) (FUN_00472e40 uses 0x13bf when +0x1354==0 else 0x13be, same as port wing==0 -> 0x1371); model_gallery.cpp:268 also hard-codes 0x136F/0x1370/0x1371. Lit threshold 0x4E1FD8 (-515) ok. Confidence: likely (constants by value + xrefs; per-slot semantics matched on read of FUN_00472e40, not all branches compared).

## 8. TodModel (world.cpp:148-180)
Becomes unnecessary once skeleton/skin/prop/attach data and all hard-coded ids are Tod ids (it only maps Hod2 id -> Tod id for ids no Tod list contains). If kept as an offline tool: Tod tables = names 0x4EFB78 (1..355, null at 356 then a repeated copy of the names, so bound at 355), id ptrs 0x508688, counts 0x508F20 (see assets-tables.md); Hod2 0x4D0EF4 (1..326), 0x4E794C, 0x4E803C. Same-length same-name lists give 6777 id pairs with no conflicts (`idmaps.json`); 13 files differ in length (common 373->368, boss5b 362->121, stage4 1->0, komono_1 117->156, komono_4 1->224, komono_title 7->10, tutorial 50->42, znassb 41->49, znonoo 44->56, znonoopa 43->52, zsass 42->54, zstin 141->129, boss5 376->133): ids there cannot be mapped by position. Confidence: proved (lists), likely (equivalence with the bank-derived map: not compared).

## Open / unknown
1. Model ids and motion ids hard-coded in port code (e.g. 0x1371/0x1370, 0x136F, NativeMotion tables) belong to model/motion-constants families; maps provided but not applied.
2. Consts 0.5/1.0 (0x4C43AC/0x4C4380), 65536/32768/3.5 (0x4E1FDC..E4): Tod VAs not found by me (other families).
3. Whether `Skeleton::nodeCount` pad (Tod has 2 spare entries before the tick table) is ever read beyond 86: no.
4. Aligned-by-ticks motion ids for the 8 longer mot files are heuristic (167 ids).
5. EnemyInitPose/AnimDraw/AnimBlendTrack/AnimTick0 (other family) read per-kind tables near these; not covered.
