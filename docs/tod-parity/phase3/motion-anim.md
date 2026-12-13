# motion-anim spec (Hod2 -> Tod_e), 2026-12-03

Scope: ListMotionFiles, SplitMotionFile, MotionTouch/MotionResident, AnimDraw, AnimBlendTrack, AnimTick0, motion/skeleton/attachment tables.
Machine-readable: `motion-anim.json` (tables) and `motion-anim.idmap.json` (full Hod2->Tod motion-id map, 1058 pairs, runs, Tod-only ids).

Method: positional/tick-sequence alignment of the per-file id lists (difflib on the tick values), then verified against (a) the byte table motion->file, (b) the *content* of the motion blocks in the pristine Tod `mot\*.bin` (refbox) vs Hod2 `mot\*.bin`: 1021 of 1058 mapped motions are byte-identical (the other 37 are rewritten player/gold animations of equal or +1 tick length). Node counts / skeleton trees compared structurally. Confidence on everything below: **proved** unless marked.

## 1. Motion file table (ListMotionFiles)
| table | Hod2 | Tod_e | layout |
|---|---|---|---|
| names | 0x4D1B00 | 0x4F09A0 | u32 ptr[51]; [0]=null, [1..49]=ans.bin..zom.bin, [50]=null, [51]=cp_demo.bin (no file). Names AND indices identical |
| id-list ptrs | 0x4E2B14 | 0x500B78 | u32[50], index = file index, ->s16[] ids |
| counts | 0x4E2BDC | 0x500C40 | u16[50] |
| id -> file byte | 0x4E2C40 | 0x500CA8 | u8[1115] |

Tod xrefs: the loaders are FUN_00476080 (queue op 0x56 = Hod2 0x412C10), FUN_004761E0 (0x412D90), FUN_00476280 (release op 0x57 = 0x412E40), FUN_00476380 (frame fetch = MotionTouch 0x412F50; it also returns the frame pointer: `(nodes*6+0xF & ~3)*frame + 4 + dataPtr`, nodes from 0x4FE590[skeleton type]). The 0x41xxxx animation cluster sits at about +0x63430 in Tod (0x412200 -> 0x475660, 0x4112E0 -> ~0x474710; AnimDraw ~0x474500..0x474650, unverified).

Counts differ in 8 files (Tod/Hod2): boss2 40/38, gold 26/19, hod1 39/38, player2 23/21, player4 28/27, player6 5/4, playerend 48/15, trn 19/8. 49 files total, same names.

## 2. Motion id renumbering (this is the important part)
Ids are NOT stable. Tod id = Hod2 id + delta, runs [lo..hi]:delta
0-22:0, 23-214:+2, 215-252:+4, 253-316:+29, 317-335:+36, 336-351:+37, 352-484:+39, 485-898:+41, 899-953:+43, 954-955:+44, 956-1057:+57
(all 1058 Hod2 ids map; full table in idmap json; every pair has equal tick length except the 7 listed in `ticks_changed`: 337->374 (374->949 ticks, gold, likely a different motion: LOW confidence), 866->907 (29->149, player4, LOW), 705/736/739/743/887 +1 tick).
57 TOD-only ids (list with file+ticks in idmap json): boss2 23,24; gold 217,218,372,389,390,940,941; hod1 1002; player6 896; player4 997; player2 1000,1001; playerend 257-281,346-352,525; trn 524,1003-1012. Id 896's byte in the file table is 0x26 (anomaly).
Consequence: every motion-id literal in the port (e.g. MotionTicks(0x3DC), 0x31A, 0x195, 0x284, `a.anim.motion[0]==0x31A`, EnemySetMotion ids, Anim ids in spawn tables read from the exe) is a Hod2 id and must be translated via the map (or re-derived by reading the Tod tables the spawners read). Content check: 30 mapped motions have same length but changed keyframes (player*.bin: ids 699,722-724,737,738,744,748,749,753,754,812,813,841,843,846,849,853,860-863,874-877,882,883,886,889), i.e. visual differences are expected there.

## 3. mot\*.bin file layout differences (SplitMotionFile) -- MUST CHANGE
Tod files: u32 offsets[n+1] (n+1 entries, last = file size in most files), then blocks. Block = u32 stored-frame count, then frames of stride `(12+6*nodes+3)&~3`: identical to Hod2 (first 8 bytes of ans.bin motion 0 equal in both).
Differences:
1. **Offsets are NOT monotone in 11 files** (boss2, gold, hod1, player, player1-5, playerend, trn): the port's "end = next entry's offset" is wrong; use block length `4 + ((ticks-1)/2+2)*stride` (ticks from the Tod ticks table, stride from the skeleton node count) or sort offsets.
2. Tod pads many blocks to 8 bytes (529 blocks +4 bytes, 538 unpadded): `Motion::SizeConsistent` (`size == 4+frames*stride`) must allow +4 / trim the block to the computed length (likely; verified on 1100 of 1116 blocks, the remainder are komono* with node counts above my test range).
3. Id -> block: index within the file's id list (unchanged rule).
Not checked against the Hod2 pipeline: port runtime reads `mot\` from a Hod2 data dir; with Tod it must read Tod's mot dir (refbox: 49 files, 5.7 MB).

## 4. Skeletons (LoadSkeleton / AnimBlendTrack / AnimDraw)
Roots 0x4E0430 -> 0x4FE298 (86 types), counts 0x4E0724 -> 0x4FE590, SAME type index; all 86 trees structurally identical (node = {modelId u32, offset f32[3], flags u32, index u16, childCount u16, child ptrs}); modelIds are Tod's (use them as-is, do not translate). The port's loop `type 0..63` / 188 entries should be 0..85. (A skeleton type is also the key of the attachment table below.)
AnimBlendTrack/AnimTick0/MotionTouch themselves read only: roots, counts, ticks, file-byte table, and the s16/u32 tree fields (+0x14 index, +0x16 child count, +0x18 children).

## 5. AnimDraw attachments
- kind -> {count, defs}: 0x0052ED08 -> **0x00555E58** (86 kinds, same index and counts); def[i] -> {model u32, vgroup ptr, ...}; def models are Tod ids (kind1 7054->7895 etc.; shift +841..+961 for most, +180 for kind 21, +49 for kind 69..., +0 for 79/81).
- skin-node tables (stride 0x14, six variants) 0x4ED1E0/348/4B0/618/780/8E8 -> 0x5143D0/538/6A0/808/970/AD8 byte-identical.
- 0x00449610 (13 bytes in code, actor 0x20 node 'draw first child' flags) -> 0x00437DFC byte-identical.
- 0x004C4D10 float 0.3f: literal.
- Callback pointer tables (0x004EDAEC[kind][i] etc.) are code, belong to the actor families.

## 6. Source sites to change
- src/game/anim.cpp:10-15 (all six constants), ListMotionFiles (anim.cpp:54-75), MotionTicks (77-79), SplitMotionFile (81-100: end offset + block trim + padding)
- src/game/world.cpp:534,543 (0x004E2C40 file byte), 585 (SplitMotionFile call), 1820; props.cpp:103-108 (LoadMotionById); props.h:172
- 0x004E0724/0x004E0430 users: enemy.cpp:38, world_civilian.cpp:882,923, world_enemy.cpp:226,739,1258,1304,1475,1604,1763, world_st1b_bats.cpp:189,391, world_st4_boss.cpp:1624,1637, world_st4_enemy.cpp:372,388, world_typing_drill_visuals.cpp:114, world_tutorial.cpp:1426,1483 (skeleton type 0x39 count: same index)
- attachments: world_enemy.cpp:1706,1710-1717,1735-1742 (and AttachDraw*/AnimAttach17 helpers in other families), 1812 (0x449610), 1841 (0x4C4D10)
- all motion-id literals (see section 2), e.g. world_front_tut.cpp:404-436, world_modes_boss.cpp:362-363, world_modes_rank.cpp:402-406, world_actors.cpp:540 (`exe.S16(0x00570BF0)`: a data word, unmatched, other family).

## 7. Open / unknown
- Motion state table 0x9A37E4 (RAM) -> Tod 0xA0D540/0xA0D544 (stride to be confirmed).
- Ids 337 (gold) and 866 (player4): tick length changed hugely, mapping by position only (low confidence).
- Tod-only motions: meaning unknown (playerend 257-281 etc. likely new typing-game animations).
- Tod function addresses of AnimDraw/AnimBlendTrack/AnimTick0 not individually identified (only region); world_actors.cpp:540 `0x00570BF0` and other callers' tables not covered.
- Whether the `ExtraMotion` (typingReference) mechanism becomes unnecessary: all those ids exist natively in Tod tables.
