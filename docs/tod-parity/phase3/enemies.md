# Family `enemies`: enemy / boss / civilian / barrel / collision tables, Hod2.exe -> Tod_e.exe

Scope: EnemyTables::Load, EnemyInitPose, EnemyCollectShots, BarrelCorners, civilian create + tables, enemy parameter/hitbox tables, coli readers, boss and actor tables in world_st*_boss/actors/enemy/komono/bats/birds/vehicle, world_routes (barrel), world_scene1, world_npc, world_thrown, world_player literals.
Machine-readable: `enemies.json` (24 hand-analysed tables first, then 896 `lit_0x...` catalog entries). Appendix below = the same catalog.

## Method (how every row was checked)
1. Built a function matcher (`scratch/enemies/fm.py`, `match.py`, capstone, VA operands masked): 2282 Hod2 / 2685 Tod_e code segments, 348 exact + ~1200 fuzzy pairs; lockstep alignment of paired functions yields `Hod2 data VA operand -> Tod_e data VA operand` votes (`vamap2.json`).
2. Every mapped VA was verified by comparing Hod2 bytes with Tod bytes at the candidate (pointer words wildcarded, `eq=` = number of equal bytes, cap 256). Unmapped VAs were searched by pointer-wildcarded byte windows, then by a constant-delta search over s16/s32 arrays (model/motion id shifts), then by neighbour delta.
3. Hand analysis with Ghidra (read-only) for Enemy_Create, Apply_Shot, coli loader, xrefs.

Statuses in the catalog: `matched` (code match AND bytes equal), `shifted(delta)` (same layout, values differ by a constant: model/motion ids renumbered), `code-match,content-differs` (code-matched, content differs: ids/pointers; layout assumed equal, verify), `code-match-weak` (fuzzy function pairing + 4 equal bytes), `inferred-*` (neighbour delta), `unknown`.

## Global facts
* Tod_e reads the SAME tables, so the rewrite reads Tod values directly: every model id / motion id found in Tod tables is already Tod-native (no TodModel translation is needed for them). Observed shifts of Hod2 -> Tod ids inside these tables: node/wound model ids +837 (kinds 0..), +845 (most), +918/+973 (some kinds); boss motion tables +43 (0x5703c4 -> 0x513d04) and +57 (0x570be2 -> 0x58aada); Enemy_Create motion 0x3bc/0x41e -> 0x3f5/0x457 (+57). Never copy Hod2 ids.
* Enemy kind (skeleton type) numbering is NOT renumbered: nodeSlots s16[kind] is identical for kinds 0..79.
* Rdata deltas are not constant (Tod tables grow); every VA must be taken from the table below, never `Hod2 + delta`.
* Tod objects: kind is at obj+0x1F8 (Hod2 0x1F4), behaviour at +0x1310 (Hod2 0x130C): irrelevant for the port's own structs, relevant only if code is compared.

## Hand-analysed tables
| name | Hod2 VA | Tod_e VA | shape | notes / confidence |
|---|---|---|---|---|
| behaviour handlers | 0x592AE8 | 0x59CE00 | 54 x u32 code ptrs | proved: 41/59 entries pair with same index by code matching, rest sizes match; Tod null handler 0x4BD820 at [0] and [49]; check `behaviour[23]`: Hod2 0x457B50 -> Tod 0x446170 |
| hooks | 0x592BC0 | 0x59CED8 | 5 x u32 | proved (contiguous after behaviour); Tod 0x445240,0x4452D0,0x4454A0,0x445570,0x445620 |
| hpBonus[difficulty] | 0x5776B0 | **absent** | s16 stride 4 x5 | Tod Enemy_Create (0x4415D0) has no EnemyInitialHp; hp is the record value. Drop `EnemyInitialHp`/hpBonus (proved by reading the function) |
| initialRank[difficulty] | 0x5679F4 | 0x4F137C | 5 x u8 (-3,-1,1,4,8) | proved byte-identical; read by Tod FUN_00409DA0 (xref) |
| kindRadius | 0x4C4D28 | 0x4E2438 | 0x48 x f32 | proved identical (also read by Tod Enemy_Create: `[kind*4+0x4E2438]`) |
| partBit | 0x4C4D18 | 0x4E2428 | 16 x u8 | proved identical; 0x4C4D1C/0x4C4D20 are partBit[4]/[8] |
| nodeSlots[kind] | 0x4E0724 | 0x4FE590 | s16 x kinds | proved identical (80 kinds checked) |
| per-kind skeleton def ptrs | 0x4E0430 | 0x4FE298 | 64 x u32 | code-matched (+0x18 sub-field); contents belong to skeleton-skin family |
| nodeTable (wound/swap models) | 0x4C7160 | 0x4E4888 | 64 x ptr -> s16[(slots+1)*6+1] | layout proved by Tod Apply_Shot FUN_00436300 (`ptr[kind][stage + slot*6]`, `[+1]` = "next"); ids shifted (see above), small flag values 0/1/2 equal. 6484 entries compared: 0 layout mismatches |
| baseDamage ptrs | 0x4C8350 | **absent** | | Tod Apply_Shot has no damage table (typing kill path). Proved by decompilation |
| rankMod ptrs | 0x4D0D84 | **absent** | | no EnemyRankDamageMod in Tod |
| node hit rows | 0x4D032C | 0x4EC828 | 64 x ptr -> rows stride 0x14 {u32 model, f32 x,y,z, f32 radius}, row = nodeIndex-1 | proved on kinds 0,1,7: floats identical, model ids Tod-native (+837/+837/+918) |
| attach ptrs | 0x52ED08 | 0x555E58 | 64 x ptr | port reads and discards it; drop the read |
| EnemyCollectShots | (code 0x4092F0) | code 0x4361C0 (fuzzy 0.89); ApplyShot 0x436300 | | reads nodeTable + partBit only (Tod) |
| Enemy_Create | 0x452DA0 | 0x4415D0 | | Tod version: motion 0x3F5 (0x457 if variant 4), no hp bonus, no SetupKind/ride switch, radius from 0x4E2438, rotOrder/flags as Hod2. Enemy_Update 0x4533F0 -> 0x441CB0 |
| civilian scripts | 0x5702A8 | 0x512F30 | 67 / 68 x ptr | indices 0..66 map 1:1 (script sizes agree up to +4 bytes); Tod has an extra index 67. Script bytes differ (Tod ops/ids); `typingReference.CivilianScript` already bypasses it. Item/life records 0x50DCA0.. already in tod_civ_items.h |
| civ hp % by rank | 0x56B0E4 | 0x50DC00 | s16 x>=8 | proved eq 16 bytes |
| civ face table | 0x56B950 | 0x50E45C | stride 8 x6 | proved eq 48 bytes |
| civ part defs | 0x4EC748 | 0x5132C8 (weak) | 0x24 ptrs -> {node, model} | code-match only, content ids differ; verify |
| BarrelCorners (st1b) | 0x5948A8 (0x37), 0x594788 (0x30) | 0x5B12B0, 0x5B1190 | s16 xyz stride 6 | proved byte-identical; consts 0x55D2B0->0x4DA5B0, 0x569038->0x4F448C, 0x56903C->0x4DB110 equal |
| BarrelCorners (routes) | 0x5937F8 (96) | 0x5B0218 | s16 xyz | proved identical; Tod fn 0x457D40; scalars 0x56904C/50/58/5C -> 0x4F449C/A0/A8/AC, 0x5690E4->0x4F452C |
| coli file names | 0x4D1CAC (idx6..13) | 0x4F0B50 | 9 x char* | Tod: coli0..coli6, coli2 (dup, idx 7), coliT (idx 8). Loader Hod2 0x48A310 -> Tod 0x47CD50 |
| coli buffers | 0x98F200 / 0x990A00 | 0x9F9BE0 / 0x9FB3E0 | BSS | from Tod loader (0x9E1BE0+0x18000, +0x1800). Mesh pointers in event data are Tod VAs (cross-family: evt) |

## Boss / actor tables
All stage boss readers (TaskBoss2/4/5/22, Boss2Task, HydraTask, actor 0x31/0x22/0x25, komono, bats, birds, vehicles, scene1/npc) read: (a) float/double constants in .rdata (mostly `matched`, byte-equal, VA moved), (b) s16/s32 motion-id and model-id tables in .data (`shifted`, constant delta per table: see catalog), (c) pointer/jump tables (0x5643xx.., 0x5645xx..: ids renumbered, `code-match,content-differs`). The 0x5703xx / 0x570Bxx / 0x570Fxx .data boss parameter tables were found by constant-delta search (+43 and +57). Layout is unchanged where verified; **ids must come from Tod**. Whether a given HOTD2 boss function is reached in TOD is decided by the stage-scripts / callers.json families; this spec only gives addresses.

## Open / unknown
* 128 of 896 catalog VAs unresolved (85 rdata, 38 data, 5 bss), mostly single boss/bat/water constants in world_st1b_boss (59), world_modes_train/boss (35), world_st6_boss (13), world_st2_actor31 (11), world_scene1 (10). Fuzzy function pairing did not align those functions (Tod boss code rewritten); resolve with Ghidra xrefs on the neighbouring mapped constants.
* `code-match,content-differs` (50) and `code-match-weak` (52) rows need a per-table content check once the consuming Tod function is identified.
* civilian script bytecode differences (+4 bytes in some scripts, 1 extra script) are not decoded; stage-scripts family owns opcode semantics.
* ptr tables 0x592CBC/0x592DC0/0x592F18 (per-kind motion/jump lists): layout equal, 43/64, 5/64, 0/64 first-32-byte matches because of motion-id renumbering; shift deltas not extracted.
* out2 raw logs were not present, so reader ranges come from callers.json min/max and port source literals only; tables reached purely through pointers from other tables (not via a literal) are covered only if their root is listed.
* 0x597BCC (lesson difficulty), kind-specific `world_modes_train` tables belong to the training/modes owner.
* Source line numbers in `src_va_code.json` referred to hotd2-re; the catalog lists the current todi18n-new file:line (first 3 sites).

## Source sites that must change (todi18n-new/src/game)
enemy.cpp:29-45 (EnemyTables::Load: new VAs; drop hpBonus, baseDamage, rankMod), world_enemy.cpp (EnemyInitPose 0x52ED08/0x4E0724/0x4D032C, EnemyCreate hp bonus + radius table), world_enemy_ai.cpp, world_enemy_beh.cpp, world_civilian.cpp (CivCreate 0x5702A8, 0x4EC748, 0x56B0E4, 0x56B950), world_routes.cpp:1574 and world_st1b.cpp:366 (BarrelCorners tables), world_collision.cpp:62 + 40-48 (file names, buffers), world_modes_train.cpp / world_modes_boss.cpp / world.cpp (0x5679F4 rank init), world_st*_boss/actors/enemy/komono/bats/birds/vehicle, world_scene1.cpp, world_npc.cpp, world_actors.cpp, world_thrown.cpp. Exact lines per VA: appendix.

## Appendix: catalog (Hod2 VA | Tod_e VA | status | region | first sites)
| Hod2 | Tod | status | region | sites |
|---|---|---|---|---|
| 0x4c436c | 0x4da49c | matched | rdata | world_front.cpp:386, world_gameover.cpp:115, world_st1b_held.cpp:555 |
| 0x4c4370 | 0x4da510 | matched | rdata | world_modes_boss.cpp:189, world_front_tut.cpp:362, world_modes_train.cpp:192 |
| 0x4c4378 | 0x4da520 | matched | rdata | world_routes.cpp:255, world_routes.cpp:390, world_routes.cpp:428 |
| 0x4c4380 | 0x4da4f0 | matched | rdata | world_st2_actor31.cpp:1217, world_st2_actor31.cpp:1237, world_modes_train.cpp:194 |
| 0x4c4384 | - | unknown | rdata | world_modes_train.cpp:1006 |
| 0x4c4398 | 0x4da558 | matched | rdata | world_routes.cpp:1038, world_st2_actor31.cpp:546, world_st2_actor31.cpp:646 |
| 0x4c43a0 | 0x4da534 | matched | rdata | world_front_tut.cpp:284, world_st3_fish.cpp:383, world_st2_bats.cpp:476 |
| 0x4c43a4 | 0x4da5d4 | matched | rdata | world_routes_fish.cpp:397, world_modes_story.cpp:74, world_modes_options.cpp:250 |
| 0x4c43a8 | 0x4da894 | matched | rdata | world_routes.cpp:553, world_routes.cpp:554, world_routes.cpp:1010 |
| 0x4c43ac | 0x4da508 | matched | rdata | world_routes.cpp:882, world_routes.cpp:1355, world_st6_actor31.inl:249 |
| 0x4c43b0 | 0x4da898 | matched | rdata | world_routes.cpp:1405, world_st4_boss.cpp:1349, world_st4_boss.cpp:1355 |
| 0x4c49c0 | 0x4da4c4 | matched | rdata | world_routes.cpp:882, world_st1b_boss.cpp:158, world_st2_actor31.cpp:2610 |
| 0x4c49c4 | 0x4daf38 | matched | rdata | world_st2_actor31.cpp:246, world_st2_actor31.cpp:471, world_st2_actor31.cpp:1098 |
| 0x4c49c8 | 0x4daf3c | matched | rdata | world_actors.cpp:528, world_st3_vehicle.cpp:220, world_st3_vehicle.cpp:258 |
| 0x4c49cc | 0x4da4f0 | code-match,content-differs | rdata | world_st2_actor31.cpp:661, world_st3_vehicle.cpp:220, world_st3_vehicle.cpp:258 |
| 0x4c4c48 | 0x4db0f8 | matched | rdata | world_st6_boss.cpp:192 |
| 0x4c4c58 | 0x4da55c | matched | rdata | world_routes_fish.cpp:334, world_st1b_boss.cpp:2289, world_modes_train.cpp:1307 |
| 0x4c4c5c | 0x4da590 | matched | rdata | world_st3_boss.cpp:669, world_st6_boss.cpp:191, world_enemy.cpp:519 |
| 0x4c4c60 | 0x4da594 | matched | rdata | world_st3_boss.cpp:669, world_st6_boss.cpp:191 |
| 0x4c4c64 | 0x4da5b8 | matched | rdata | world_st6_actor31.inl:160, world_st6_actor31.inl:250, world_front_tut.cpp:317 |
| 0x4c4c78 | 0x4da504 | matched | rdata | world_st3_boss.cpp:1967, world_st4_held.cpp:234, world_st4_held.cpp:235 |
| 0x4c4c7c | - | unknown | rdata | world_st2_bats.cpp:526 |
| 0x4c4c88 | 0x4da4e0 | matched | rdata | world_routes.cpp:551, world_routes.cpp:558, world_routes.cpp:561 |
| 0x4c4c8c | 0x4db124 | matched | rdata | world_modes_story.cpp:74, world_st4_boss.cpp:1308, world_modes_weapons.cpp:60 |
| 0x4c4c90 | 0x4db128 | matched | rdata | world_st3_vehicle.cpp:541 |
| 0x4c4c98 | 0x4db130 | matched | rdata | world_st6.cpp:248, world_st4_birds.cpp:109, world_st4_birds.cpp:110 |
| 0x4c4ca0 | 0x4db138 | matched | rdata | world_routes_fish.cpp:374, world_modes_options.cpp:431, world_modes_orig.cpp:596 |
| 0x4c4ca4 | 0x4db13c | matched | rdata | world_st2_bats.cpp:693, world_actors.cpp:1041, world_actors.cpp:1045 |
| 0x4c4ca8 | 0x4db140 | matched | rdata | world_st1b.cpp:865, world_st3_actors.cpp:370, world_st3_actors.cpp:475 |
| 0x4c4cb0 | 0x4db148 | matched | rdata | world_routes_fish.cpp:132, world_routes_fish.cpp:186, world_st2_actor31.cpp:1563 |
| 0x4c4cb4 | 0x4db14c | code-match-weak | rdata | world_actors.cpp:1075 |
| 0x4c4cb8 | 0x4da568 | matched | rdata | world_routes.cpp:883, world.cpp:1642, world_st2_actor31.cpp:648 |
| 0x4c4cbc | 0x4db150 | matched | rdata | world_st2_water.cpp:170, world_actors.cpp:795, world_st3_enemy.cpp:72 |
| 0x4c4cc0 | 0x4da500 | matched | rdata | world_routes.cpp:1404, world_routes.cpp:1826, world_routes_fish.cpp:181 |
| 0x4c4cc4 | 0x4db154 | shifted(delta +0, 2-byte values) | rdata | world_st4_birds.cpp:146, world_st3_enemy.cpp:61 |
| 0x4c4cc8 | 0x4db158 | matched | rdata | world_routes.cpp:1582, world_routes.cpp:1670, world_routes.cpp:1849 |
| 0x4c4cd0 | 0x4dbc80 | matched | rdata | event_runner.cpp:1084, world_enemy_ai.cpp:71 |
| 0x4c4d00 | 0x4e21d0 | matched | rdata | world_st3_vehicle.cpp:220, world_st3_vehicle.cpp:258, world_civilian.cpp:1017 |
| 0x4c4d04 | 0x4dbe4c | matched | rdata | world_front_tut.cpp:446, world_st2_actor31.cpp:977, world_st3_fish.cpp:274 |
| 0x4c4d08 | 0x4da4ec | matched | rdata | world_st6_actor31.inl:249, world_st2_actor31.cpp:880, world_modes_train.cpp:1187 |
| 0x4c4d0c | 0x4dbe80 | matched | rdata | world_st1b.cpp:1470, world_st2_enemy.cpp:373, world_enemy_beh.cpp:81 |
| 0x4c4d10 | 0x4da4a8 | matched | rdata | world_st4_boss.cpp:1660, world_npc.cpp:663, world_st6.cpp:557 |
| 0x4c4d18 | 0x4e2428 | matched | rdata | world_st6_actor31.inl:39, world_st2_actor31.cpp:772, world_st2_actor31.cpp:2655 |
| 0x4c4d1c | 0x4e242c | matched | rdata | world_enemy.cpp:648, world_enemy_ai.cpp:151 |
| 0x4c4d20 | 0x4e2430 | matched | rdata | world_enemy.cpp:648, world_enemy_ai.cpp:153 |
| 0x4c4d28 | 0x4e2438 | matched | rdata | world_routes.cpp:696, world_st1b_boss.cpp:1300, world_st1b_boss.cpp:2466 |
| 0x4c4e48 | 0x4e2558 | matched | rdata | world_st3_boss.cpp:2316 |
| 0x4c7160 | 0x4e4888 | matched | rdata | world_npc.cpp:469, world_actors.cpp:661, world_st5_enemy.cpp:398 |
| 0x4c8350 | - | unknown | rdata | enemy.cpp:43 |
| 0x4c84a8 | 0x4e49e0 | matched | rdata | world_st2_actor31.cpp:2062, world_enemy.cpp:579 |
| 0x4d032c | 0x4ec828 | matched | rdata | world_st6_actor31.inl:31, world_st6_boss.cpp:271, world_enemy.cpp:239 |
| 0x4d0384 | 0x4ec880 | shifted(delta +116016, 4-byte values) | rdata | world_st2_actor31.cpp:764 |
| 0x4d0d84 | - | unknown | rdata | enemy.cpp:44 |
| 0x4d0ef4 | 0x4efb78 | matched | rdata | world.cpp:156, world.cpp:495 |
| 0x4d1c7c | 0x4f0b0c | matched | rdata | world.cpp:1844 |
| 0x4d1d10 | 0x4e21d4 | code-match-weak | rdata | world_st3_vehicle.cpp:220, world_st3_vehicle.cpp:258, world_civilian.cpp:1017 |
| 0x4d1d20 | 0x4db478 | matched | rdata | world_routes.cpp:840, world_routes.cpp:1097, world_st3_birds.cpp:223 |
| 0x4d1d24 | 0x4db32c | matched | rdata | world_routes.cpp:1010, world_routes.cpp:1099, world_routes.cpp:1940 |
| 0x4d5390 | 0x4f4370 | matched | rdata | props.cpp:82 |
| 0x4d5404 | 0x4f43e8 | matched | rdata | props.cpp:78 |
| 0x4d5440 | 0x4f4424 | matched | rdata | props.cpp:80 |
| 0x4d5464 | 0x4da500 | matched | rdata | world_routes.cpp:1105, world_routes.cpp:1405, world_routes.cpp:1670 |
| 0x4e0430 | 0x4fe298 | matched | rdata | world_st4_boss.cpp:1637, world_st4_enemy.cpp:388, anim.cpp:10 |
| 0x4e0724 | 0x4fe590 | matched | rdata | world_st4_boss.cpp:1624, world_typing_drill_visuals.cpp:114, world_tutorial.cpp:1426 |
| 0x4e07d0 | 0x4fe640 | matched | rdata | world_internal.h:852, anim.cpp:15 |
| 0x4e08ee | 0x4fe762 | matched | rdata | world_st5_boss.cpp:1036 |
| 0x4e09d0 | 0x4fe87a | matched | rdata | world_enemy_ai.cpp:391 |
| 0x4e0ff4 | 0x4feed6 | matched | rdata | world_actors.cpp:542 |
| 0x4e17a9 | 0x4e17a9 | code-match,content-differs | rdata | world_st4_boss.cpp:286, world_st6_boss.cpp:2109, world_typing_drill_game.cpp:241 |
| 0x4e1d48 | 0x4ffc80 | code-match-weak | rdata | world_st1b_bats.cpp:284 |
| 0x4e1db1 | 0x4ffce9 | matched | rdata | world_st1b_bats.cpp:310 |
| 0x4e1f08 | 0x4ffe40 | matched | rdata | world_st1b_bats.cpp:300 |
| 0x4e1f39 | 0x4ffe71 | matched | rdata | world_st1b_bats.cpp:300 |
| 0x4e1f4c | 0x4ffe84 | matched | rdata | world_st1b_bats.cpp:300 |
| 0x4e1f88 | 0x4ffec0 | inferred-by-neighbour-delta | rdata | world_st1b_bats.cpp:199 |
| 0x4e1fb0 | 0x4ffee8 | matched | rdata | world_st1b_bats.cpp:258 |
| 0x4e1fb4 | 0x4ffeec | matched | rdata | world_st1b_bats.cpp:258 |
| 0x4e1fb8 | 0x4ffef0 | matched | rdata | world_st1b_bats.cpp:256 |
| 0x4e1fbc | 0x4ffef4 | code-match-weak | rdata | world_st1b_bats.cpp:429 |
| 0x4e1fc0 | 0x4ffef8 | code-match-weak | rdata | world_st1b_bats.cpp:453 |
| 0x4e1fc4 | 0x4db350 | matched | rdata | world_st1b_bats.cpp:453, world_st6_boss.cpp:1084 |
| 0x4e1fc8 | 0x4ffefc | matched | rdata | world_st1b_bats.cpp:447 |
| 0x4e1fcc | 0x4fff00 | matched | rdata | world_st1b_bats.cpp:446 |
| 0x4e1fd0 | 0x4fff04 | shifted(delta +0, 2-byte values) | rdata | world_st1b_bats.cpp:446 |
| 0x4e1fd4 | 0x4fff08 | code-match-weak | rdata | world_st1b_bats.cpp:446 |
| 0x4e1fd8 | 0x4fff0c | code-match-weak | rdata | world_st1b_bats.cpp:361 |
| 0x4e1fdc | 0x4da518 | matched | rdata | world_st2_water.cpp:67, world_st2_water.cpp:77, world_st3_boss.cpp:1897 |
| 0x4e1fe0 | 0x4e2058 | matched | rdata | world_st1b_bats.cpp:791, world_st5_enemy.cpp:286 |
| 0x4e1fe4 | 0x4e23b4 | matched | rdata | world_st2_bats.cpp:845, world_actors.cpp:728 |
| 0x4e21f4 | 0x50014c | matched | rdata | world.cpp:876 |
| 0x4e2224 | 0x500184 | matched | rdata | world.cpp:882 |
| 0x4e223c | 0x5001c0 | matched | rdata | world.cpp:880 |
| 0x4e228c | 0x500234 | matched | rdata | world.cpp:879 |
| 0x4e2c40 | 0x500ca8 | matched | rdata | world.cpp:534, world.cpp:543 |
| 0x4e30e0 | 0x4da4e8 | matched | rdata | world_routes_fish.cpp:181, world_st1b_boss.cpp:627, world_st3_fish.cpp:485 |
| 0x4e30e4 | 0x4f45e8 | matched | rdata | world_st3_actors.cpp:572 |
| 0x4e30e8 | 0x4dbe44 | matched | rdata | world_enemy_beh.cpp:328 |
| 0x4e30f0 | 0x4da6c0 | matched | rdata | world_routes_fish.cpp:443, world_st4_boss.cpp:1663, world_st1b_boss.cpp:692 |
| 0x4e30f4 | 0x503668 | matched | rdata | world.cpp:1201 |
| 0x4e30f8 | 0x4da554 | matched | rdata | world_routes.cpp:1397, world.cpp:1201, world_npc.cpp:718 |
| 0x4e30fc | 0x50366c | matched | rdata | world.cpp:1201 |
| 0x4e3100 | 0x4db484 | matched | rdata | world_routes.cpp:944, world_st3_fish.cpp:284, world_st3_fish.cpp:312 |
| 0x4e3108 | 0x4db970 | matched | rdata | world_routes_fish.cpp:305, world_routes_fish.cpp:376, world_routes_fish.cpp:429 |
| 0x4e794c | 0x508688 | matched | rdata | world.cpp:160, world.cpp:458, world.cpp:496 |
| 0x4e803c | 0x508f20 | code-match,content-differs | rdata | world.cpp:159, world.cpp:459, world.cpp:497 |
| 0x4e83b4 | 0x509370 | matched | rdata | world.cpp:389, world.cpp:442, world.cpp:494 |
| 0x4ec748 | 0x5132c8 | code-match-weak | rdata | world_st1b_boss.cpp:2114, world_st1b_boss.cpp:2158, world_st1b_boss.cpp:2332 |
| 0x4ec8a4 | - | unknown | rdata | world_player.cpp:740 |
| 0x4ec8b4 | 0x513434 | code-match,content-differs | rdata | world_player.cpp:1239 |
| 0x4ec8bc | 0x51343c | matched | rdata | world_modes_weapons.cpp:217, world_player.cpp:1087 |
| 0x4ec8c4 | 0x513444 | code-match-weak | rdata | world_player.cpp:925 |
| 0x4ec8cc | 0x4da4f0 | matched | rdata | world_front_tut.cpp:364, world_player.cpp:372, world_tod_front.cpp:521 |
| 0x4ec8d8 | 0x51348c | code-match,content-differs | rdata | world_player.cpp:825 |
| 0x4ec8f0 | 0x5134a4 | matched | rdata | world_player.cpp:852 |
| 0x4ec91c | 0x5134d0 | inferred-weak(neighbour delta, 4B equal) | rdata | world_player.cpp:859 |
| 0x4ec928 | 0x5134e0 | matched | rdata | world_modes_orig.cpp:349, world_modes_orig.cpp:588, world_modes_weapons.cpp:117 |
| 0x4ec92c | 0x5134e4 | matched | rdata | world_modes_orig.cpp:350, world_modes_orig.cpp:589, world_modes_weapons.cpp:118 |
| 0x4ec930 | 0x5134e8 | matched | rdata | world_modes_orig.cpp:370, world_modes_orig.cpp:420 |
| 0x4ec933 | 0x5134eb | matched | rdata | world_modes_orig.cpp:361 |
| 0x4ec934 | 0x5134ec | matched | rdata | world_modes_orig.cpp:360 |
| 0x4ec962 | 0x51351a | matched | rdata | world_modes_orig.cpp:367 |
| 0x4ec963 | 0x51351b | matched | rdata | world_modes_orig.cpp:366 |
| 0x4ec964 | 0x51351c | matched | rdata | world_modes_orig.cpp:365 |
| 0x4ec980 | 0x513538 | matched | rdata | world_modes_orig.cpp:421 |
| 0x4ec988 | 0x513540 | matched | rdata | world_modes_orig.cpp:374, world_modes_orig.cpp:417 |
| 0x4ec98a | 0x513542 | matched | rdata | world_modes_orig.cpp:375 |
| 0x4ec992 | 0x51354a | matched | rdata | world_modes_orig.cpp:379 |
| 0x4ec99a | 0x513552 | inferred-weak(neighbour delta, 4B equal) | rdata | world_modes_orig.cpp:388 |
| 0x4ec9e0 | 0x513598 | shifted(delta +138, 2-byte values) | rdata | world_player.cpp:765, world_npc.cpp:433 |
| 0x4ecad8 | 0x5135d8 | matched | rdata | world_player.cpp:1152 |
| 0x4ecadc | 0x5135dc | matched | rdata | world_player.cpp:1153 |
| 0x4ecb30 | 0x513630 | matched | rdata | world_player.cpp:1150 |
| 0x4ecb54 | 0x513654 | matched | rdata | world_player.cpp:937 |
| 0x4ecb70 | 0x4da680 | matched | rdata | world_modes_boss.cpp:191, world_st3_birds.cpp:190, world_st3_birds.cpp:275 |
| 0x4ecb7c | 0x4db454 | matched | rdata | world_st2_actor31.cpp:543, world_st3_birds.cpp:414, world_st2c_boss.cpp:1288 |
| 0x4ecb84 | 0x4f4478 | matched | rdata | world_st6.cpp:400, world_st6.cpp:454, world_modes_rank.cpp:93 |
| 0x4ed1d0 | 0x513cd0 | matched | rdata | shooting.h:61 |
| 0x4ed1e0 | 0x5143d0 | matched | rdata | world_st2_actor31.cpp:2237, world_enemy.cpp:1710 |
| 0x4ed348 | 0x514538 | matched | rdata | world_enemy.cpp:1713 |
| 0x4ed4b0 | 0x5146a0 | matched | rdata | world_enemy.cpp:1714 |
| 0x4ed618 | 0x514808 | matched | rdata | world_st5_actors.cpp:586, world_enemy.cpp:1716 |
| 0x4ed780 | 0x514970 | shifted(delta +0, 2-byte values) | rdata | world_enemy.cpp:1715 |
| 0x4ed8e8 | 0x514ad8 | shifted(delta +0, 2-byte values) | rdata | world_enemy.cpp:1717 |
| 0x4eda50 | 0x514c40 | code-match,content-differs | rdata | world_st5_actors.cpp:602 |
| 0x4eda52 | 0x514c42 | code-match,content-differs | rdata | world_st5_actors.cpp:603 |
| 0x52ed08 | 0x555e58 | matched | rdata | world_typing_drill_visuals.cpp:92, world_tutorial.cpp:1379, skin.cpp:52 |
| 0x5308d0 | - | unknown | rdata | world_modes_rank.cpp:161, world_modes_rank.cpp:178, world_modes_rank.cpp:188 |
| 0x5308d4 | 0x4fef10 | matched | rdata | world_modes_rank.cpp:317, world_modes_rank.cpp:317, world_st5_boss.cpp:478 |
| 0x5308d8 | 0x4da678 | matched | rdata | world_modes_boss.cpp:203, world_modes_train.cpp:207, world_modes_rank.cpp:246 |
| 0x5308dc | 0x4da67c | matched | rdata | world_st4_boss.cpp:681, world_modes_boss.cpp:203, world_modes_train.cpp:207 |
| 0x5308e8 | 0x4dbe18 | code-match,content-differs | rdata | world_st3_boss.cpp:701, world_modes_rank.cpp:137 |
| 0x55cad8 | 0x4da4a0 | matched | rdata | world_st3_boss.cpp:1516, world_st6_boss.cpp:1989, world_st2c_boss.cpp:1213 |
| 0x55cadc | 0x4da4a4 | matched | rdata | world_st3_boss.cpp:529 |
| 0x55cae0 | 0x4da4b0 | matched | rdata | world_st3_boss.cpp:538 |
| 0x55cae8 | 0x4da4b8 | matched | rdata | world_st3_boss.cpp:537 |
| 0x55caf0 | 0x4da4c0 | matched | rdata | world_st3_boss.cpp:528, world_st3_boss.cpp:536 |
| 0x55caf8 | 0x4da4c8 | matched | rdata | world_st3_boss.cpp:354, world_st3_boss.cpp:441, world_st3_boss.cpp:1729 |
| 0x55cb00 | 0x4da4d0 | matched | rdata | world_st3_boss.cpp:352, world_st3_boss.cpp:439, world_st1b_held.cpp:817 |
| 0x55cb08 | 0x4da4d8 | code-match-weak | rdata | world_st3_boss.cpp:352, world_st3_boss.cpp:439 |
| 0x55cb10 | 0x4da4e4 | matched | rdata | world_routes.cpp:885, world_routes.cpp:2257, world_routes_fish.cpp:135 |
| 0x55cb14 | - | unknown | rdata | world_st3_boss.cpp:1178 |
| 0x55cb18 | - | unknown | rdata | world_st3_boss.cpp:1178 |
| 0x55cb1c | 0x4da50c | code-match-weak | rdata | world_st3_boss.cpp:1899 |
| 0x55cb20 | 0x4da528 | matched | rdata | world_routes.cpp:143, world_routes.cpp:255, world_st1b_held.cpp:144 |
| 0x55cb28 | 0x4da530 | matched | rdata | world_st2_bats.cpp:167, world_st3_boss.cpp:769, world_st5_boss.cpp:192 |
| 0x55cb2c | 0x4da538 | code-match-weak | rdata | world_st3_boss.cpp:701 |
| 0x55cb30 | 0x4da540 | matched | rdata | world_st3_boss.cpp:700 |
| 0x55cb34 | 0x4da544 | matched | rdata | world_st3_boss.cpp:700 |
| 0x55cb38 | 0x4da548 | matched | rdata | world_st3_boss.cpp:726, world_st3_boss.cpp:727 |
| 0x55cb3c | 0x4da54c | matched | rdata | world_st3_boss.cpp:725 |
| 0x55cb40 | 0x4da550 | matched | rdata | world_routes.cpp:2071, world_st2_bats.cpp:765, world_st3_boss.cpp:343 |
| 0x55cb44 | 0x4da564 | code-match-weak | rdata | world_st3_boss.cpp:2060 |
| 0x55cb48 | - | unknown | rdata | world_st3_boss.cpp:2054 |
| 0x55cb4c | - | unknown | rdata | world_routes.cpp:946, world_st3_boss.cpp:2054 |
| 0x55cb50 | 0x4da56c | matched | rdata | world_st3_boss.cpp:1700, world_modes_items.cpp:256 |
| 0x55cb54 | 0x4da570 | matched | rdata | world_st3_boss.cpp:1700 |
| 0x55cb58 | 0x4da574 | matched | rdata | world_st3_boss.cpp:1698 |
| 0x55cb5c | 0x4da578 | matched | rdata | world_st3_boss.cpp:1693 |
| 0x55cb60 | 0x4da57c | matched | rdata | world_st3_boss.cpp:1692, world_st3_boss.cpp:1693 |
| 0x55cb64 | 0x4da580 | matched | rdata | world_st3_boss.cpp:1692 |
| 0x55cb68 | 0x4da584 | matched | rdata | world_st3_boss.cpp:1687 |
| 0x55cb6c | 0x4da588 | matched | rdata | world_st3_boss.cpp:1686, world_st3_boss.cpp:1687 |
| 0x55cb70 | 0x4da58c | matched | rdata | world_st3_boss.cpp:1686 |
| 0x55cb78 | 0x4db0f8 | code-match,content-differs | rdata | world_st3_boss.cpp:670 |
| 0x55cb80 | 0x4da598 | matched | rdata | world_st4_boss.cpp:323, world_st1b_boss.cpp:635, world_st2_actor31.cpp:1577 |
| 0x55cb88 | 0x4da5a0 | matched | rdata | world_st3_boss.cpp:622 |
| 0x55cb90 | 0x4da5a8 | matched | rdata | world_st3_boss.cpp:621 |
| 0x55cb98 | 0x4da5b0 | matched | rdata | world_st1b_boss.cpp:615, world_st3_boss.cpp:620, world_st3_vehicle.cpp:457 |
| 0x55cb9c | 0x4da5b4 | code-match-weak | rdata | world_st1b_boss.cpp:614, world_st1b_boss.cpp:617, world_st3_boss.cpp:619 |
| 0x55cba0 | 0x4da5c0 | matched | rdata | world_st3_boss.cpp:227 |
| 0x55cba8 | 0x4da5c8 | matched | rdata | world_st3_boss.cpp:227 |
| 0x55cbb0 | 0x4da5d0 | matched | rdata | world_st3_boss.cpp:226 |
| 0x55cbb4 | 0x4da5d8 | matched | rdata | world_st3_boss.cpp:225 |
| 0x55cbb8 | 0x4da4e0 | matched | rdata | world_st1b_boss.cpp:212, world_st3_boss.cpp:203, world_st6_boss.cpp:1510 |
| 0x55cbbc | 0x4da5e0 | matched | rdata | world_modes_boss.cpp:393, world_modes_end.cpp:40 |
| 0x55cbbe | 0x4da5e2 | matched | rdata | world_modes_boss.cpp:516 |
| 0x55cbe4 | - | unknown | rdata | world_modes_boss.cpp:133 |
| 0x55cc0c | 0x4da640 | code-match,content-differs | rdata | world_modes_boss.cpp:199 |
| 0x55cc34 | 0x4da670 | code-match,content-differs | rdata | world_modes_boss.cpp:168, world_modes_boss.cpp:169, world_modes_boss.cpp:296 |
| 0x55cc38 | 0x4da674 | code-match,content-differs | rdata | world_modes_boss.cpp:169, world_modes_boss.cpp:297, world_modes_train.cpp:184 |
| 0x55cc3c | 0x4da688 | matched | rdata | world_modes_boss.cpp:176, world_modes_train.cpp:181 |
| 0x55cc40 | 0x4da68c | matched | rdata | world_modes_boss.cpp:166, world_modes_train.cpp:174 |
| 0x55cc44 | 0x4da690 | matched | rdata | world_modes_boss.cpp:166, world_modes_train.cpp:174, world_st3_fish.cpp:509 |
| 0x55cc48 | 0x4da694 | inferred-weak(neighbour delta, 4B equal) | rdata | world_modes_boss.cpp:131 |
| 0x55cc4c | 0x4da698 | matched | rdata | world_modes_boss.cpp:120, world_modes_boss.cpp:128 |
| 0x55cc50 | 0x4da6a0 | matched | rdata | world_modes_boss.cpp:116, world_modes_train.cpp:137 |
| 0x55cc54 | 0x4da6a4 | inferred-weak(neighbour delta, 4B equal) | rdata | world_modes_boss.cpp:99, world_modes_train.cpp:126 |
| 0x55cc58 | 0x4da6a8 | code-match-weak | rdata | world_modes_boss.cpp:97, world_modes_train.cpp:124, world_st2_komono.cpp:116 |
| 0x55ccd4 | 0x4db310 | matched | rdata | world_routes_fish.cpp:478, world_modes_story.cpp:74, world_st6_actor31.inl:103 |
| 0x55ccd6 | - | unknown | rdata | world_st6_boss.cpp:159 |
| 0x55cce0 | 0x4db164 | matched | rdata | world_st6_boss.cpp:102 |
| 0x55cd1c | - | unknown | rdata | world_st6_boss.cpp:293 |
| 0x55cf9a | - | unknown | rdata | world_st6_boss.cpp:580 |
| 0x55cfa0 | - | unknown | rdata | world_st6_boss.cpp:617 |
| 0x55cfc0 | - | unknown | rdata | world_st6_boss.cpp:306, world_st6_boss.cpp:813 |
| 0x55d060 | - | unknown | rdata | world_st6_boss.cpp:868 |
| 0x55d070 | - | unknown | rdata | world_st6_boss.cpp:928 |
| 0x55d120 | 0x4db2b8 | matched | rdata | world_st6_boss.cpp:734 |
| 0x55d160 | 0x4db2f8 | matched | rdata | world_st6_boss.cpp:369 |
| 0x55d168 | 0x4db300 | matched | rdata | world_st6_boss.cpp:360 |
| 0x55d170 | 0x4db308 | matched | rdata | world_st6_boss.cpp:338 |
| 0x55d178 | 0x4dbe1c | code-match,content-differs | rdata | world_st6_boss.cpp:925 |
| 0x55d180 | 0x4db318 | code-match-weak | rdata | world_st6_boss.cpp:906 |
| 0x55d188 | 0x4db330 | matched | rdata | world_actors.cpp:885, world_actors.cpp:897, world_st6_boss.cpp:992 |
| 0x55d190 | 0x4db338 | matched | rdata | world_st1b_boss.cpp:385, world_actors.cpp:885, world_st5_actors.cpp:259 |
| 0x55d198 | 0x4db340 | code-match-weak | rdata | world_st5_actors.cpp:237 |
| 0x55d19c | 0x4db344 | matched | rdata | world_st6_boss.cpp:260 |
| 0x55d1a0 | 0x4db108 | matched | rdata | world_st3_fish.cpp:123, world_st3_fish.cpp:397, world_st3_fish.cpp:544 |
| 0x55d1a4 | 0x4db348 | matched | rdata | world_st6_boss.cpp:1130 |
| 0x55d1a8 | 0x4db34c | matched | rdata | world_st6_boss.cpp:1084 |
| 0x55d1b0 | 0x4db358 | matched | rdata | world_st6_boss.cpp:1062 |
| 0x55d1b8 | 0x4db360 | inferred-by-neighbour-delta | rdata | world_st6_boss.cpp:1402 |
| 0x55d1d8 | 0x4db380 | inferred-by-neighbour-delta | rdata | world_st6_boss.cpp:1415 |
| 0x55d1f8 | 0x4db3a0 | inferred-by-neighbour-delta | rdata | world_st6_boss.cpp:1537 |
| 0x55d218 | 0x4db3c0 | matched | rdata | world_st6_boss.cpp:1364, world_st6_boss.cpp:1424, world_st6_boss.cpp:1555 |
| 0x55d220 | 0x4db3c8 | matched | rdata | world_st6_boss.cpp:1410, world_st6_boss.cpp:1532 |
| 0x55d228 | 0x4db3d0 | matched | rdata | world_st1b_bats.cpp:946, world_st6_boss.cpp:1234 |
| 0x55d22c | 0x4db3d4 | matched | rdata | world_st2_bats.cpp:396, world_st3_vehicle.cpp:494, world_st6_boss.cpp:1234 |
| 0x55d230 | 0x4db158 | matched | rdata | world_routes.cpp:1355, world_routes.cpp:1975, world_routes.cpp:1979 |
| 0x55d234 | 0x4db418 | matched | rdata | world_st6_boss.cpp:2298 |
| 0x55d238 | 0x4db41c | matched | rdata | world_st6_boss.cpp:81 |
| 0x55d248 | - | unknown | rdata | world_st6_boss.cpp:2373 |
| 0x55d268 | 0x4db42c | matched | rdata | world_st6_boss.cpp:2462 |
| 0x55d284 | - | unknown | rdata | world_st6_boss.cpp:2080 |
| 0x55d2a4 | 0x4db448 | matched | rdata | world_st6_boss.cpp:1965, world_st2c_boss.cpp:1180, world_st2c_boss.cpp:1574 |
| 0x55d2a8 | 0x4db44c | code-match-weak | rdata | world_st6_boss.cpp:2384 |
| 0x55d2ac | 0x4db450 | matched | rdata | world_st4_boss.cpp:697, world_st1b_boss.cpp:787, world_st1b_boss.cpp:1061 |
| 0x55d2b0 | 0x4da5b0 | matched | rdata | world_routes.cpp:1582, world_routes.cpp:1670, world_routes.cpp:1924 |
| 0x55d2b4 | 0x4da6bc | matched | rdata | world_routes.cpp:978, world_routes_fish.cpp:267, world_modes_story.cpp:163 |
| 0x55d2b8 | 0x4db458 | matched | rdata | world_st3_birds.cpp:184 |
| 0x55d2bc | 0x4db45c | matched | rdata | world_st3_birds.cpp:179 |
| 0x55d2c0 | 0x4db460 | matched | rdata | world_st3_birds.cpp:178, world_scene1.cpp:209, world_ending.cpp:717 |
| 0x55d2c4 | 0x4db464 | matched | rdata | world_routes.cpp:548, world_st3_birds.cpp:175, world_st3_birds.cpp:176 |
| 0x55d2c8 | 0x4db468 | matched | rdata | world_st3_birds.cpp:135, world_st2_bats.cpp:867, world_st2_komono.cpp:635 |
| 0x55d2cc | 0x4db46c | shifted(delta +0, 2-byte values) | rdata | world_st3_birds.cpp:195, world_st3_birds.cpp:297, world_modes_items.cpp:248 |
| 0x55d2d0 | 0x4db470 | code-match-weak | rdata | world_st3_birds.cpp:227 |
| 0x55d2d8 | 0x4db47c | matched | rdata | world_st6_actor31.inl:249, world_st2_actor31.cpp:873, world_st3_birds.cpp:212 |
| 0x55d2dc | 0x4db480 | matched | rdata | world_st3_birds.cpp:295, world_st1b_bats.cpp:1148 |
| 0x55d2e0 | 0x4db488 | matched | rdata | world_routes_fish.cpp:302 |
| 0x55d2e2 | 0x4db48a | matched | rdata | world_routes_fish.cpp:301 |
| 0x55d358 | 0x4db500 | matched | rdata | world_routes_fish.cpp:311 |
| 0x55d440 | 0x4db5e8 | matched | rdata | world_routes_fish.cpp:369 |
| 0x55d530 | 0x4db6d8 | matched | rdata | world_routes_fish.cpp:349, world_routes_fish.cpp:386 |
| 0x55d532 | 0x4db6da | matched | rdata | world_routes_fish.cpp:350 |
| 0x55d534 | 0x4db6dc | matched | rdata | world_routes_fish.cpp:352 |
| 0x55d698 | 0x4db840 | matched | rdata | world_routes_fish.cpp:540 |
| 0x55d6c0 | 0x4db868 | matched | rdata | world_routes_fish.cpp:540 |
| 0x55d6e8 | 0x4db890 | matched | rdata | world_routes_fish.cpp:271 |
| 0x55d6fc | 0x4db8a8 | matched | rdata | world_routes_fish.cpp:546 |
| 0x55d74c | 0x4db8f8 | matched | rdata | world_routes_fish.cpp:555 |
| 0x55d79c | 0x4db948 | code-match-weak | rdata | world_routes.cpp:1381, world_routes_fish.cpp:396, world_routes_fish.cpp:399 |
| 0x55d7a0 | 0x4db94c | code-match-weak | rdata | world_routes_fish.cpp:376 |
| 0x55d7a8 | 0x4db950 | code-match-weak | rdata | world_routes_fish.cpp:372 |
| 0x55d7b0 | 0x4db964 | code-match-weak | rdata | world_routes_fish.cpp:333, world_routes_fish.cpp:452 |
| 0x55d7b4 | 0x4db968 | code-match-weak | rdata | world_routes_fish.cpp:312, world_routes_fish.cpp:348, world_routes_fish.cpp:387 |
| 0x55d7b8 | 0x4db978 | matched | rdata | world_routes_fish.cpp:280 |
| 0x55d7c0 | 0x4db980 | matched | rdata | world_routes_fish.cpp:277, world_st1b_bats.cpp:610 |
| 0x55d7c4 | 0x4db984 | matched | rdata | world_routes_fish.cpp:269 |
| 0x55d7c8 | 0x4db988 | matched | rdata | world_routes_fish.cpp:268 |
| 0x55d7d0 | 0x4db990 | matched | rdata | world_routes_fish.cpp:172, world_modes_items.cpp:166, world_modes_items.cpp:391 |
| 0x55d7d8 | 0x4db998 | matched | rdata | world_routes_fish.cpp:168 |
| 0x55d7dc | 0x4db99c | matched | rdata | world_st2_actors.cpp:1150 |
| 0x55dcf4 | 0x4da598 | matched | rdata | world_st3_fish.cpp:141, world_gameover.cpp:127, world_enemy_beh.cpp:33 |
| 0x55dd18 | 0x4dbcb0 | matched | rdata | world_st1b.cpp:739 |
| 0x55dd48 | 0x4dbce0 | matched | rdata | world_enemy.cpp:183 |
| 0x55dd4c | - | unknown | rdata | world_st5_actors.cpp:441 |
| 0x55dd50 | 0x4dbce8 | shifted(delta +123, 2-byte values) | rdata | world_modes_boss.cpp:554 |
| 0x55dd5c | 0x4dbcf4 | inferred-weak(neighbour delta, 4B equal) | rdata | world_modes_boss.cpp:561 |
| 0x55df50 | - | unknown | rdata | world_st1b_boss.cpp:2220, world_st1b_boss.cpp:2336 |
| 0x55df68 | - | unknown | rdata | world_st1b_boss.cpp:2152, world_st1b_boss.cpp:2329 |
| 0x55dff8 | - | unknown | rdata | world_st1b_boss.cpp:2289 |
| 0x55e00c | - | unknown | rdata | world_st1b_boss.cpp:2297 |
| 0x55e024 | - | unknown | rdata | world_st1b_boss.cpp:2306 |
| 0x55e034 | - | unknown | rdata | world_st1b_boss.cpp:2300 |
| 0x55e044 | - | unknown | rdata | world_st1b_boss.cpp:2223 |
| 0x55e154 | - | unknown | rdata | world_st1b_boss.cpp:2307 |
| 0x55e158 | - | unknown | rdata | world_st1b_boss.cpp:2307 |
| 0x55e15c | - | unknown | rdata | world_st1b_boss.cpp:2193, world_st1b_boss.cpp:2208, world_st1b_boss.cpp:2307 |
| 0x55e160 | - | unknown | rdata | world_st1b_boss.cpp:2301 |
| 0x55e168 | - | unknown | rdata | world_st1b_boss.cpp:2301 |
| 0x55e16c | - | unknown | rdata | world_st1b_boss.cpp:2297 |
| 0x55e170 | - | unknown | rdata | world_st1b_boss.cpp:2297 |
| 0x55e174 | 0x4e2060 | code-match-weak | rdata | world_st1b_boss.cpp:2165, world_st1b_bats.cpp:782 |
| 0x55e180 | 0x4dbe20 | matched | rdata | world_st1b_boss.cpp:390 |
| 0x55e188 | - | unknown | rdata | world_st1b_boss.cpp:2193 |
| 0x55e18c | - | unknown | rdata | world_st1b_boss.cpp:2193 |
| 0x55e190 | - | unknown | rdata | world_st1b_boss.cpp:2193, world_st1b_boss.cpp:2210 |
| 0x55e194 | - | unknown | rdata | world_st1b_boss.cpp:2193, world_st1b_boss.cpp:2209 |
| 0x55e1a8 | 0x4dbe38 | matched | rdata | world_st1b_bats.cpp:789 |
| 0x55e1b4 | 0x4dbe40 | matched | rdata | world_st4_boss.cpp:414, world_st4_boss.cpp:414, world_st4_boss.cpp:421 |
| 0x55e1c0 | 0x4dbc4c | code-match-weak | rdata | world_st1b_boss.cpp:618, world_st1b_boss.cpp:619 |
| 0x55e1c4 | 0x4db968 | code-match-weak | rdata | world_st5_actors.cpp:129 |
| 0x55e1c8 | 0x4dbe50 | matched | rdata | world_st3_fish.cpp:363, world_st2_bats.cpp:475, world_st2_bats.cpp:804 |
| 0x55e1cc | 0x4dbe54 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st3_fish.cpp:414 |
| 0x55e1d0 | 0x4da6e0 | matched | rdata | world_st3_fish.cpp:384, world_st3_actors.cpp:557 |
| 0x55e1d4 | 0x4dbe58 | matched | rdata | world_routes.cpp:549, world_routes.cpp:550 |
| 0x55e1e8 | 0x4dbe70 | matched | rdata | world_routes.cpp:355 |
| 0x55e1ec | 0x4dbe74 | matched | rdata | world_routes.cpp:357 |
| 0x55e1f0 | 0x4dbe78 | matched | rdata | world_routes.cpp:293 |
| 0x55e1fc | 0x4dbc4c | matched | rdata | world_routes.cpp:455, world_ending.cpp:780, world_ending.cpp:830 |
| 0x55e200 | 0x4dbe88 | code-match-weak | rdata | world_st1b_bats.cpp:477, world_st1b_bats.cpp:1030 |
| 0x55e520 | 0x4dc1a8 | matched | rdata | world_st1b_bats.cpp:1069 |
| 0x55e534 | 0x4dc1bc | matched | rdata | world_st1b_bats.cpp:647 |
| 0x55e568 | 0x4dc1f0 | matched | rdata | world_st1b_bats.cpp:488 |
| 0x55e569 | 0x4dc1f1 | matched | rdata | world_st1b_bats.cpp:494 |
| 0x55e574 | 0x4dc1fc | matched | rdata | world_st1b_bats.cpp:486 |
| 0x55e575 | 0x4dc1fd | matched | rdata | world_st1b_bats.cpp:492 |
| 0x5643b8 | 0x4e2040 | matched | rdata | world_st1b_bats.cpp:819, world_st5_enemy.cpp:318 |
| 0x5643bc | 0x4e2044 | matched | rdata | world_st1b_bats.cpp:799 |
| 0x5643c0 | 0x4e2048 | matched | rdata | world_st2_bats.cpp:295, world_st1b_bats.cpp:796 |
| 0x5643c8 | 0x4e2050 | code-match-weak | rdata | world_st1b_bats.cpp:794 |
| 0x5643d0 | 0x4e205c | code-match-weak | rdata | world_st1b_bats.cpp:787, world_st4_actors.cpp:147, world_st4_actors.cpp:154 |
| 0x5643d8 | 0x4e2068 | matched | rdata | world_routes.cpp:1354, world_routes.cpp:1357, world_st1b_bats.cpp:767 |
| 0x5643e0 | 0x4e2070 | matched | rdata | world_routes.cpp:2071, world_st2_bats.cpp:318, world_st1b_held.cpp:323 |
| 0x5643e4 | 0x4e2074 | matched | rdata | world_st1b_bats.cpp:732 |
| 0x5643e8 | 0x4e2078 | matched | rdata | world_st1b_bats.cpp:670, world_st1b_bats.cpp:960 |
| 0x5643ec | 0x4e207c | shifted(delta +0, 2-byte values) | rdata | world_st1b_bats.cpp:667 |
| 0x5643f0 | 0x4e2080 | matched | rdata | world_st1b_bats.cpp:605, world_st1b_bats.cpp:644 |
| 0x5643f4 | 0x4e2084 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st1b_bats.cpp:536 |
| 0x5643f8 | 0x4db148 | matched | rdata | world_st2_bats.cpp:713, world_st1b_bats.cpp:592 |
| 0x5643fc | 0x4e2088 | matched | rdata | world_st5_enemy.cpp:324 |
| 0x564400 | 0x4e208c | shifted(delta +0, 2-byte values) | rdata | world_st5_enemy.cpp:314 |
| 0x564404 | 0x4e2090 | code-match-weak | rdata | world_routes.cpp:1408, world_st2_bats.cpp:350, world_st2_bats.cpp:518 |
| 0x564408 | 0x4e2094 | code-match-weak | rdata | world_st5_enemy.cpp:291 |
| 0x56440c | 0x4e20a0 | code-match-weak | rdata | world_st5_enemy.cpp:277 |
| 0x564410 | 0x4e20a8 | matched | rdata | world_st6.cpp:359, world_st5_enemy.cpp:248 |
| 0x564418 | 0x4e20b0 | code-match-weak | rdata | world_st5_enemy.cpp:248 |
| 0x564420 | 0x4da4fc | matched | rdata | world_st1b_boss.cpp:1693, world_st2_actor31.cpp:449, world_st2c_boss.cpp:1559 |
| 0x564442 | 0x4e20d2 | shifted(delta +0, 2-byte values) | rdata | world_scene1.cpp:921 |
| 0x564444 | 0x4e20d4 | shifted(delta +0, 2-byte values) | rdata | world_scene1.cpp:919 |
| 0x564450 | - | unknown | rdata | world_scene1.cpp:950 |
| 0x564454 | - | unknown | rdata | world_scene1.cpp:945 |
| 0x564458 | - | unknown | rdata | world_scene1.cpp:940 |
| 0x5644d8 | 0x4e2158 | matched | rdata | world_st1b_held.cpp:95, world_st4_held.cpp:36 |
| 0x5644e4 | 0x4e2164 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2_water.cpp:317 |
| 0x5644f4 | 0x4e2174 | matched | rdata | world_st2_water.cpp:267, world_st2c_boss.cpp:2069, world_st2c_boss.cpp:2071 |
| 0x5644f8 | 0x4dbc78 | matched | rdata | world_st2_bats.cpp:370, world_st2_bats.cpp:377, world_st2_bats.cpp:754 |
| 0x5644fc | 0x4e2178 | matched | rdata | world_modes_options.cpp:251, world_modes_options.cpp:253, world_st2_bats.cpp:421 |
| 0x564500 | 0x4e217c | matched | rdata | world_st4_vehicle.cpp:190 |
| 0x564504 | 0x4e2180 | matched | rdata | world_st4_vehicle.cpp:189 |
| 0x564508 | 0x4e2184 | matched | rdata | world_st4_vehicle.cpp:188 |
| 0x56450c | 0x4e2188 | shifted(delta +0, 2-byte values) | rdata | world_st4_vehicle.cpp:302 |
| 0x564510 | 0x4e218c | code-match-weak | rdata | world_st4_vehicle.cpp:301 |
| 0x564514 | 0x4e2190 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2_water.cpp:245, world_gameover.cpp:464 |
| 0x564518 | - | unknown | rdata | world_st2_water.cpp:218 |
| 0x56451c | 0x4e2194 | matched | rdata | world_st2_water.cpp:217 |
| 0x564520 | 0x4e2198 | matched | rdata | world_st1b_held.cpp:543, world_st1b_held.cpp:571, world_st1b_held.cpp:779 |
| 0x564528 | 0x4e21a0 | matched | rdata | world_st1b_held.cpp:561 |
| 0x564530 | 0x4e21a8 | matched | rdata | world_st1b_held.cpp:379 |
| 0x564534 | 0x4e21ac | matched | rdata | world_routes.cpp:1830, world_routes.cpp:2393, world_st1b_held.cpp:324 |
| 0x564538 | 0x4e21b0 | shifted(delta +0, 2-byte values) | rdata | world_st1b_held.cpp:345 |
| 0x56453c | 0x4e21b4 | code-match-weak | rdata | world_st1b_held.cpp:313 |
| 0x564540 | 0x4e21b8 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st3_vehicle.cpp:578 |
| 0x564544 | - | unknown | rdata | world_st3_vehicle.cpp:530, world_scene1.cpp:1144 |
| 0x564548 | - | unknown | rdata | world_st3_vehicle.cpp:438 |
| 0x564550 | 0x4e21d8 | matched | rdata | world_st2_bats.cpp:134 |
| 0x5646d0 | 0x4e2358 | matched | rdata | world_st2_bats.cpp:168, world_st2_bats.cpp:1051 |
| 0x5646d4 | 0x4e235c | shifted(delta +0, 2-byte values) | rdata | world_st2_bats.cpp:149 |
| 0x5646d8 | 0x4e2360 | code-match-weak | rdata | world_st2_bats.cpp:903 |
| 0x5646dc | 0x4e2364 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2_bats.cpp:211 |
| 0x5646e0 | 0x4da6ac | code-match-weak | rdata | world_st2_bats.cpp:228, world_st2_bats.cpp:400 |
| 0x5646e4 | 0x4e2368 | matched | rdata | world_st2_bats.cpp:270, world_st2_bats.cpp:354, world_st2_bats.cpp:394 |
| 0x5646e8 | 0x4e236c | matched | rdata | world_st2_bats.cpp:301, world_st5_boss.cpp:412 |
| 0x5646f8 | 0x4e2378 | matched | rdata | world_st2_bats.cpp:259, world_st2_bats.cpp:293 |
| 0x5646fc | 0x4e237c | matched | rdata | world_st2_bats.cpp:274 |
| 0x564700 | 0x4e2380 | matched | rdata | world_npc.cpp:644, world_st2_bats.cpp:260, world_st2_bats.cpp:405 |
| 0x564704 | 0x4e2384 | inferred-by-neighbour-delta | rdata | world_st2_bats.cpp:459 |
| 0x564708 | 0x4e21bc | matched | rdata | world_st2_actor31.cpp:2569, world_st2_bats.cpp:434, world_st2_bats.cpp:439 |
| 0x56470c | 0x4dbe74 | matched | rdata | world_st2_bats.cpp:403 |
| 0x564710 | 0x4e2390 | matched | rdata | world_st2_bats.cpp:510 |
| 0x564730 | 0x4e23b0 | matched | rdata | world_st2_bats.cpp:858 |
| 0x564734 | 0x4e23b8 | matched | rdata | world_st2_bats.cpp:841, world_st2_bats.cpp:841 |
| 0x564738 | 0x4e23bc | matched | rdata | world_st2_bats.cpp:838 |
| 0x56473c | 0x4e23c0 | matched | rdata | world_st2_bats.cpp:836, world_st2_bats.cpp:841 |
| 0x564740 | 0x4e23c4 | matched | rdata | world_st2_bats.cpp:835 |
| 0x564744 | 0x4e23c8 | matched | rdata | world_st2_bats.cpp:835 |
| 0x564748 | 0x4e23cc | matched | rdata | world_st2_bats.cpp:835 |
| 0x56474c | 0x4e23d0 | matched | rdata | world_st2_bats.cpp:814, world_actors.cpp:754 |
| 0x564750 | 0x4e23d4 | matched | rdata | world_st2_bats.cpp:804 |
| 0x564754 | 0x4e23d8 | matched | rdata | world_st2_bats.cpp:802 |
| 0x564758 | 0x4e23dc | matched | rdata | world_st2_bats.cpp:801 |
| 0x56475c | 0x4e23e0 | matched | rdata | world_st2_bats.cpp:793 |
| 0x564760 | 0x4e23e4 | matched | rdata | world_st2_bats.cpp:786 |
| 0x564764 | 0x4e23e8 | matched | rdata | world_st2_bats.cpp:769 |
| 0x564768 | 0x4e23ec | matched | rdata | world_st2_bats.cpp:828 |
| 0x564770 | 0x4e23f0 | matched | rdata | world_modes_items.cpp:387, world_st5_boss.cpp:491 |
| 0x564798 | 0x4e2418 | matched | rdata | world_st2_bats.cpp:756 |
| 0x56479c | 0x4e241c | matched | rdata | world_st2_bats.cpp:661, world_st2_bats.cpp:993 |
| 0x5647a0 | 0x4e2420 | matched | rdata | world_st2_bats.cpp:644 |
| 0x5647a4 | - | unknown | rdata | world_actors.cpp:1173 |
| 0x564918 | 0x4ecaf0 | code-match,content-differs | rdata | world_st2_actor31.cpp:1293 |
| 0x564948 | 0x4ecb20 | code-match,content-differs | rdata | world_st2_actor31.cpp:1293 |
| 0x5649a8 | 0x4ecb80 | matched | rdata | world_st2_actor31.cpp:1112 |
| 0x564a38 | 0x4ecc10 | code-match,content-differs | rdata | world_st2_actor31.cpp:1374 |
| 0x564a68 | 0x4ecc40 | code-match,content-differs | rdata | world_st2_actor31.cpp:1373 |
| 0x564a98 | 0x4ecc70 | code-match,content-differs | rdata | world_st2_actor31.cpp:1375 |
| 0x564ac8 | 0x4ecca0 | code-match,content-differs | rdata | world_st2_actor31.cpp:1115, world_st2_actor31.cpp:1117 |
| 0x564af8 | 0x4eccd0 | code-match,content-differs | rdata | world_st2_actor31.cpp:1111 |
| 0x564d08 | 0x4ecee0 | code-match,content-differs | rdata | world_st2_actor31.cpp:1114 |
| 0x565dd8 | 0x4edfb0 | matched | rdata | world_st2_actor31.cpp:2299, world_npc.cpp:177, world_st5_boss.cpp:1645 |
| 0x565de0 | 0x4edfb8 | matched | rdata | world_st2_actor31.cpp:1654 |
| 0x565de4 | 0x4edfbc | matched | rdata | world_st2_actor31.cpp:230, world_st2_actor31.cpp:234 |
| 0x565de8 | 0x4edfc0 | matched | rdata | world_st6_actor31.inl:250, world_st2_actor31.cpp:453, world_st2_actor31.cpp:530 |
| 0x565dec | 0x4edfc4 | matched | rdata | world_st2_actor31.cpp:965, world_st2_actor31.cpp:967, world_st2_actor31.cpp:1882 |
| 0x565df0 | 0x4edfc8 | matched | rdata | world_st2_actor31.cpp:461 |
| 0x565df4 | 0x4dbc44 | matched | rdata | world_st2_actor31.cpp:455 |
| 0x565df8 | 0x4edfcc | matched | rdata | world_st2_actor31.cpp:1513 |
| 0x565dfc | 0x4edfd0 | matched | rdata | world_enemy.cpp:1003, world_enemy.cpp:2000 |
| 0x565e00 | 0x4edfd4 | matched | rdata | world_st2_actor31.cpp:663 |
| 0x565e04 | 0x4edfd8 | shifted(delta +0, 2-byte values) | rdata | world_st2_actor31.cpp:664 |
| 0x565e08 | 0x4edfdc | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2_actor31.cpp:658 |
| 0x565e0c | 0x4edfe0 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2_actor31.cpp:661 |
| 0x565e18 | 0x4edfe4 | shifted(delta +0, 2-byte values) | rdata | world_st2_actor31.cpp:631 |
| 0x565e1c | 0x4edfe8 | matched | rdata | world_st6_actor31.inl:160, world_st4_enemy.cpp:70, world_st4_enemy.cpp:73 |
| 0x565e20 | 0x4edfec | matched | rdata | world_st6_actor31.inl:160, world_st2_actor31.cpp:196 |
| 0x565e28 | 0x4edff0 | code-match,content-differs | rdata | world_st2_actor31.cpp:1292, world_st2_actor31.cpp:1339 |
| 0x565e58 | 0x4ee020 | code-match,content-differs | rdata | world_st2_actor31.cpp:1340 |
| 0x565e88 | 0x4ee050 | code-match,content-differs | rdata | world_st2_actor31.cpp:1340 |
| 0x565eb8 | 0x4ee080 | code-match,content-differs | rdata | world_st2_actor31.cpp:1340 |
| 0x565ee8 | - | unknown | rdata | world_st2_actor31.cpp:2474 |
| 0x565eec | 0x4ee0b0 | code-match-weak | rdata | world_st1b_boss.cpp:1556, world_st2_actor31.cpp:2555, world_thrown.cpp:224 |
| 0x565ef0 | 0x4db328 | matched | rdata | world_st2_actor31.cpp:2410, world_thrown.cpp:88 |
| 0x565ef4 | 0x4ee0b8 | code-match,content-differs | rdata | world_st2_actors.cpp:49, world_st2_actors.cpp:317 |
| 0x565f0c | 0x4ee0d0 | matched | rdata | world_st2_actors.cpp:630 |
| 0x565f2c | 0x4ee0f0 | matched | rdata | world_st2_actors.cpp:443 |
| 0x565f46 | 0x4ee10a | matched | rdata | world_st2_actors.cpp:284 |
| 0x565f66 | 0x4ee12a | matched | rdata | world_st2_actors.cpp:285 |
| 0x565f96 | 0x4ee15a | inferred-by-neighbour-delta | rdata | world_st2_actors.cpp:337 |
| 0x565fa6 | 0x4ee16a | matched | rdata | world_st2_actors.cpp:525 |
| 0x565fc0 | 0x4ee180 | matched | rdata | world_st2_actors.cpp:385 |
| 0x566124 | 0x4ee2e4 | matched | rdata | world_enemy_ai.cpp:257 |
| 0x567898 | - | unknown | rdata | world_st4_enemy.cpp:257 |
| 0x567958 | - | unknown | rdata | world_st4_enemy.cpp:257 |
| 0x567988 | 0x4efb44 | code-match-weak | rdata | world_enemy_beh.cpp:523 |
| 0x56798c | 0x4da894 | matched | rdata | world_st2_enemy.cpp:455 |
| 0x567990 | 0x4efb60 | matched | rdata | world_st2c_boss.cpp:2273 |
| 0x5679f4 | 0x4f137c | code-match-weak | rdata | world_modes_boss.cpp:432, world_modes_boss.cpp:550, world_modes_orig.cpp:444 |
| 0x568ff8 | 0x4f444c | code-match-weak | rdata | world_st1b.cpp:1183, world_st1b.cpp:1199 |
| 0x569000 | 0x4f4450 | matched | rdata | world_routes.cpp:1978 |
| 0x569008 | 0x4f4458 | matched | rdata | world_routes.cpp:1976, world_routes.cpp:1978 |
| 0x56900c | 0x4f445c | matched | rdata | world_st2_actors.cpp:1490 |
| 0x569010 | 0x4f4460 | matched | rdata | world_actors.cpp:1283, world_scene1.cpp:1194 |
| 0x569014 | 0x4f4464 | matched | rdata | world_scene1.cpp:1225 |
| 0x569018 | 0x4f4468 | matched | rdata | world_st1b.cpp:1330, world_st2_actors.cpp:1211 |
| 0x56901c | 0x4f446c | matched | rdata | world_st6.cpp:589, world_st4_actors.cpp:155 |
| 0x569020 | 0x4f4470 | matched | rdata | world_st6.cpp:408 |
| 0x569024 | 0x4f4474 | matched | rdata | world_st6.cpp:404, world_st6.cpp:457 |
| 0x569028 | 0x4f447c | matched | rdata | world_st5_actors.cpp:520 |
| 0x56902c | 0x4f4480 | matched | rdata | world_st5_actors.cpp:520 |
| 0x569030 | 0x4f4484 | matched | rdata | world_st5_actors.cpp:520 |
| 0x569034 | 0x4f4488 | inferred-weak(neighbour delta, 4B equal) | rdata | world_routes.cpp:1894 |
| 0x569038 | 0x4f448c | matched | rdata | world_routes.cpp:1582, world_routes.cpp:1832 |
| 0x56903c | 0x4db110 | matched | rdata | world_routes.cpp:1618, world_routes.cpp:1924, world_routes.cpp:2113 |
| 0x569040 | 0x4f4490 | matched | rdata | world_routes.cpp:1827 |
| 0x569044 | 0x4f4494 | matched | rdata | world_routes.cpp:1646 |
| 0x569048 | 0x4f4498 | matched | rdata | world_routes.cpp:1637 |
| 0x56904c | 0x4f449c | matched | rdata | world_routes.cpp:1608 |
| 0x569050 | 0x4f44a0 | matched | rdata | world_routes.cpp:1608 |
| 0x569058 | 0x4f44a8 | matched | rdata | world_routes.cpp:1606 |
| 0x56905c | 0x4f44ac | matched | rdata | world_routes.cpp:1606 |
| 0x569070 | - | unknown | rdata | world_scene1.cpp:1096 |
| 0x569080 | 0x4f44c8 | matched | rdata | world_st2_komono.cpp:581 |
| 0x569088 | 0x4f44d0 | matched | rdata | world_st2_komono.cpp:618 |
| 0x56908c | 0x4f44d8 | matched | rdata | world_routes.cpp:953 |
| 0x569090 | 0x4f44dc | matched | rdata | world_st2_komono.cpp:176 |
| 0x569094 | 0x4f44e0 | shifted(delta +0, 2-byte values) | rdata | world_st2_komono.cpp:113 |
| 0x569098 | 0x4f44e4 | code-match-weak | rdata | world_routes.cpp:1373, world_st6.cpp:546, world_modes_items.cpp:909 |
| 0x5690b8 | 0x4f4500 | matched | rdata | world_routes.cpp:1515 |
| 0x5690dc | 0x4f4524 | matched | rdata | world_routes.cpp:978 |
| 0x5690e0 | 0x4f4528 | matched | rdata | world_st1b.cpp:401 |
| 0x5690e4 | 0x4f452c | matched | rdata | world_st1b.cpp:399 |
| 0x5690e8 | 0x4f4530 | matched | rdata | world_routes.cpp:1097 |
| 0x5690ec | 0x4f4534 | matched | rdata | world_st2_actors.cpp:1402 |
| 0x5690f0 | 0x4f4538 | matched | rdata | world_scene1.cpp:299 |
| 0x5690f4 | 0x4f453c | matched | rdata | world_scene1.cpp:289, world_scene1.cpp:291 |
| 0x5690f8 | 0x4f4540 | matched | rdata | world_scene1.cpp:283 |
| 0x569100 | 0x4f4548 | matched | rdata | world_st3_actors.cpp:364 |
| 0x569108 | 0x4f4550 | matched | rdata | world_st3_actors.cpp:207 |
| 0x569110 | 0x4f4558 | matched | rdata | world_st3_actors.cpp:208 |
| 0x569114 | 0x4f455c | matched | rdata | world_st6.cpp:546 |
| 0x569118 | 0x4f4560 | matched | rdata | world_st4_actors.cpp:147, world_st4_actors.cpp:153 |
| 0x569120 | 0x4f4568 | matched | rdata | world_st1b.cpp:313 |
| 0x569128 | 0x4f4570 | matched | rdata | world_st1b.cpp:314 |
| 0x569130 | 0x4f4578 | matched | rdata | world_front_tut.cpp:284, world_st6.cpp:460, world_st2c_boss.cpp:1527 |
| 0x569134 | 0x4f457c | shifted(delta +0, 2-byte values) | rdata | world_st5_actors.cpp:497 |
| 0x569138 | - | unknown | rdata | world_modes_train.cpp:1191 |
| 0x569168 | 0x4f45c0 | matched | rdata | world_st6.cpp:374 |
| 0x569180 | 0x4f45d8 | matched | rdata | world_routes.cpp:2257 |
| 0x56919c | 0x4f45ec | matched | rdata | world_st2c_boss.cpp:1036 |
| 0x5691a0 | 0x4f45f0 | shifted(delta +0, 2-byte values) | rdata | world_st2c_boss.cpp:1030, world_ending.cpp:519 |
| 0x5691a4 | 0x4f45f4 | matched | rdata | world_st2c_boss.cpp:1232, world_st2c_boss.cpp:1643, world_st2c_boss.cpp:1829 |
| 0x5691a8 | 0x4f45f8 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st2c_boss.cpp:1181 |
| 0x5691ac | - | unknown | rdata | world_st2c_boss.cpp:1293 |
| 0x5691b0 | - | unknown | rdata | world_st5_boss.cpp:1567 |
| 0x5691b4 | - | unknown | rdata | world_st5_boss.cpp:1293 |
| 0x5691b8 | 0x4feef8 | matched | rdata | world_st5_boss.cpp:584 |
| 0x5691bc | 0x4feefc | matched | rdata | world_st5_boss.cpp:471 |
| 0x5691c0 | 0x4fef00 | matched | rdata | world_st5_boss.cpp:451, world_st5_boss.cpp:471 |
| 0x5691c4 | 0x4f458c | matched | rdata | world_st4_boss.cpp:1138, world_st5_boss.cpp:481 |
| 0x5691c8 | 0x4fef04 | shifted(delta +0, 2-byte values) | rdata | world_st5_boss.cpp:480 |
| 0x5691cc | 0x4fef08 | code-match-weak | rdata | world_actors.cpp:532, world_st5_boss.cpp:480 |
| 0x5691d0 | - | unknown | rdata | world_st5_boss.cpp:480 |
| 0x569304 | 0x50110c | matched | rdata | world_scene1.cpp:582 |
| 0x569468 | 0x501270 | matched | rdata | world_scene1.cpp:793 |
| 0x56946c | 0x501274 | matched | rdata | world_scene1.cpp:582, world_scene1.cpp:596 |
| 0x569470 | 0x501278 | matched | rdata | world_scene1.cpp:595 |
| 0x569478 | 0x501280 | matched | rdata | world_scene1.cpp:589 |
| 0x569480 | 0x501288 | matched | rdata | world_npc.cpp:257 |
| 0x569488 | 0x501290 | matched | rdata | world_npc.cpp:271 |
| 0x56aff0 | - | unknown | rdata | world_modes_orig.cpp:80, world_modes_orig.cpp:81 |
| 0x56b014 | - | unknown | rdata | world_modes_orig.cpp:82 |
| 0x56b0c0 | - | unknown | rdata | world_modes_orig.cpp:140, world_modes_orig.cpp:167, world_modes_orig.cpp:179 |
| 0x56b0cc | - | unknown | rdata | world_modes_orig.cpp:144, world_modes_orig.cpp:187 |
| 0x56b0d8 | - | unknown | rdata | world_modes_orig.cpp:148 |
| 0x56b0e4 | 0x50dc00 | matched | rdata | world_civilian.cpp:164 |
| 0x56b0f4 | - | unknown | rdata | world_modes_items.cpp:592, world_st1b_civ.cpp:109 |
| 0x56b180 | 0x4da6ac | matched | rdata | world_st1b_boss.cpp:199, world_st1b_boss.cpp:206, world_scene1.cpp:1161 |
| 0x56b184 | 0x50dc94 | matched | rdata | world_scene1.cpp:1159 |
| 0x56b188 | 0x50dc98 | matched | rdata | world_scene1.cpp:1159 |
| 0x56b950 | 0x50e45c | matched | rdata | world_civilian.cpp:1059, world_civilian.cpp:1074 |
| 0x5702a8 | 0x512f30 | matched | rdata | world_civilian.cpp:90 |
| 0x5703b4 | 0x51348c | code-match,content-differs | rdata | world_st6.cpp:228 |
| 0x5703b8 | 0x513490 | matched | rdata | world_actors.cpp:285 |
| 0x5703c0 | 0x513d00 | shifted(delta +43, 2-byte values) | rdata | world_st1b_boss.cpp:955 |
| 0x5703c4 | 0x513d04 | shifted(delta +43, 2-byte values) | rdata | world_st1b_boss.cpp:843, world_st1b_boss.cpp:922, world_st1b_boss.cpp:964 |
| 0x5703cc | 0x513d0c | shifted(delta +43, 2-byte values) | rdata | world_st1b_boss.cpp:885, world_st1b_boss.cpp:949, world_st1b_boss.cpp:960 |
| 0x5703d0 | 0x513d10 | shifted(delta +43, 2-byte values) | rdata | world_st1b_boss.cpp:906, world_st1b_boss.cpp:1107, world_st1b_boss.cpp:1110 |
| 0x5703d4 | 0x513d14 | shifted(delta +43, 2-byte values) | rdata | world_st1b_boss.cpp:1154, world_st1b_boss.cpp:1250 |
| 0x5703d8 | - | unknown | rdata | world_st1b_boss.cpp:824, world_st1b_boss.cpp:927 |
| 0x5703dc | - | unknown | rdata | world_st1b_boss.cpp:927 |
| 0x5703e0 | - | unknown | rdata | world_st1b_boss.cpp:867, world_st1b_boss.cpp:1128, world_st1b_boss.cpp:1220 |
| 0x5703e2 | 0x513d22 | matched | rdata | world_st1b_boss.cpp:877, world_st1b_boss.cpp:1148, world_st1b_boss.cpp:1237 |
| 0x5703e4 | 0x513d24 | matched | rdata | world_st1b_boss.cpp:866, world_st1b_boss.cpp:1219 |
| 0x5703e8 | 0x513d28 | matched | rdata | world_st1b_boss.cpp:876, world_st1b_boss.cpp:1147, world_st1b_boss.cpp:1236 |
| 0x5703ea | 0x513d2a | code-match,content-differs | rdata | world_st1b_boss.cpp:880, world_st1b_boss.cpp:1149, world_st1b_boss.cpp:1239 |
| 0x570410 | 0x513d50 | shifted(delta +0, 2-byte values) | rdata | world_st1b_boss.cpp:923, world_st1b_boss.cpp:1111 |
| 0x570414 | 0x513d54 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st1b_boss.cpp:885, world_st1b_boss.cpp:1154, world_st1b_boss.cpp:1250 |
| 0x570418 | 0x513d58 | code-match-weak | rdata | world_st1b_boss.cpp:949, world_st1b_boss.cpp:960 |
| 0x57041c | - | unknown | rdata | world_st1b_boss.cpp:674 |
| 0x57045c | - | unknown | rdata | world_st1b_boss.cpp:1082 |
| 0x570470 | 0x513da0 | matched | rdata | world_st1b_boss.cpp:978 |
| 0x570474 | 0x513da4 | matched | rdata | world_st1b_boss.cpp:977 |
| 0x570478 | 0x513da8 | matched | rdata | world_st1b_boss.cpp:976 |
| 0x57047c | 0x513dac | matched | rdata | world_st1b_boss.cpp:982 |
| 0x570480 | 0x513db0 | matched | rdata | world_st1b_boss.cpp:981 |
| 0x570484 | 0x513db4 | shifted(delta +0, 2-byte values) | rdata | world_st1b_boss.cpp:980 |
| 0x570488 | 0x513db8 | code-match-weak | rdata | world_st1b_boss.cpp:905, world_actors.cpp:482 |
| 0x57048c | 0x513dbc | matched | rdata | world_st1b_boss.cpp:1023 |
| 0x570490 | 0x513dd8 | matched | rdata | world_st4_boss.cpp:107 |
| 0x5704d7 | 0x513e1f | matched | rdata | world_st4_boss.cpp:404 |
| 0x5704f8 | 0x513e40 | matched | rdata | world_st4_boss.cpp:738 |
| 0x570512 | 0x513e5a | inferred-by-neighbour-delta | rdata | world_st4_boss.cpp:1468 |
| 0x570514 | 0x513e5c | matched | rdata | world_st4_boss.cpp:1474 |
| 0x570516 | 0x513e5e | matched | rdata | world_st4_boss.cpp:1474 |
| 0x570538 | 0x513e80 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st4_boss.cpp:860 |
| 0x570636 | 0x513f7e | inferred-weak(neighbour delta, 4B equal) | rdata | world_st4_boss.cpp:758 |
| 0x570640 | 0x513f88 | matched | rdata | world_st4_boss.cpp:267 |
| 0x5709a0 | 0x5142e8 | shifted(delta +3211313, 4-byte values) | rdata | world_st4_boss.cpp:443, world_st4_boss.cpp:1799 |
| 0x5709b4 | 0x514300 | shifted(delta +0, 4-byte values) | rdata | world_st4_boss.cpp:982 |
| 0x570a44 | 0x514398 | shifted(delta +0, 2-byte values) | rdata | world_st4_boss.cpp:442, world_st4_boss.cpp:1798 |
| 0x570a48 | 0x51439c | matched | rdata | world_st4_boss.cpp:699, world_st4_boss.cpp:700, world_st4_boss.cpp:1312 |
| 0x570a4c | 0x5143a0 | matched | rdata | world_st4_boss.cpp:681 |
| 0x570a50 | 0x5143b0 | matched | rdata | world_st4_boss.cpp:1178 |
| 0x570a54 | 0x5143b4 | matched | rdata | world_st4_boss.cpp:1172 |
| 0x570a58 | 0x5143b8 | matched | rdata | world_st4_boss.cpp:1160 |
| 0x570a5c | 0x4dbc68 | matched | rdata | world_st4_boss.cpp:1153, world_actors.cpp:524 |
| 0x570a60 | 0x5143bc | matched | rdata | world_st4_boss.cpp:1296 |
| 0x570a64 | 0x5143c0 | matched | rdata | world_st4_boss.cpp:1296 |
| 0x570a68 | 0x5143c4 | matched | rdata | world_st4_boss.cpp:1364 |
| 0x570a6c | 0x5143c8 | matched | rdata | world_st4_boss.cpp:1364 |
| 0x570a70 | 0x5143cc | inferred-weak(neighbour delta, 4B equal) | rdata | world_st4_boss.cpp:1337 |
| 0x570a74 | - | unknown | rdata | world_st4_boss.cpp:1332 |
| 0x570a78 | 0x4ffec2 | shifted(delta +5055, 2-byte values) | rdata | world_modes_train.cpp:448 |
| 0x570a8c | - | unknown | rdata | world_modes_train.cpp:141, world_modes_train.cpp:284 |
| 0x570ab4 | - | unknown | rdata | world_modes_train.cpp:241, world_modes_train.cpp:568 |
| 0x570ac0 | - | unknown | rdata | world_modes_train.cpp:247, world_modes_train.cpp:579 |
| 0x570acc | - | unknown | rdata | world_modes_train.cpp:586 |
| 0x570ad8 | - | unknown | rdata | world_modes_train.cpp:252 |
| 0x570ae8 | - | unknown | rdata | world_modes_train.cpp:225 |
| 0x570b60 | - | unknown | rdata | world_modes_train.cpp:236 |
| 0x570bd8 | - | unknown | rdata | world_modes_train.cpp:670 |
| 0x570be0 | 0x58aad8 | shifted(delta +57, 2-byte values) | rdata | world_actors.cpp:492 |
| 0x570be2 | 0x58aada | shifted(delta +57, 2-byte values) | rdata | world_st1b_boss.cpp:1354, world_st1b_boss.cpp:1406, world_st1b_boss.cpp:2000 |
| 0x570be4 | 0x58aadc | shifted(delta +57, 2-byte values) | rdata | world_st1b_boss.cpp:1385, world_st1b_boss.cpp:1463, world_st1b_boss.cpp:2040 |
| 0x570be6 | 0x58aade | shifted(delta +57, 2-byte values) | rdata | world_st1b_boss.cpp:1771, world_st1b_boss.cpp:1806, world_st1b_boss.cpp:1813 |
| 0x570be8 | - | unknown | rdata | world_st1b_boss.cpp:1869 |
| 0x570bec | - | unknown | rdata | world_st1b_boss.cpp:1590, world_st1b_boss.cpp:1608 |
| 0x570bee | - | unknown | rdata | world_st1b_boss.cpp:1704, world_st1b_boss.cpp:1788, world_st1b_boss.cpp:1796 |
| 0x570bf0 | - | unknown | rdata | world_st1b_boss.cpp:1755, world_actors.cpp:535, world_actors.cpp:540 |
| 0x570bf4 | - | unknown | rdata | world_st1b_boss.cpp:1550, world_st1b_boss.cpp:1554 |
| 0x570bfc | 0x58aaf4 | code-match,content-differs | rdata | world_st1b_boss.cpp:218, world_st1b_boss.cpp:302 |
| 0x570c00 | 0x58aaf8 | shifted(delta +0, 2-byte values) | rdata | world_st1b_boss.cpp:340, world_actors.cpp:569 |
| 0x570c0c | 0x58ab08 | matched | rdata | world_st1b_boss.cpp:175, world_st1b_boss.cpp:194 |
| 0x570c10 | 0x58ab0c | matched | rdata | world_st1b_boss.cpp:194 |
| 0x570c78 | 0x58ab74 | matched | rdata | world_st1b_boss.cpp:1908 |
| 0x570d14 | 0x58ac10 | code-match,content-differs | rdata | world_st1b_boss.cpp:185 |
| 0x570d64 | 0x58ac60 | matched | rdata | world_st1b_boss.cpp:181 |
| 0x570d84 | 0x5e5594 | shifted(delta +0, 2-byte values) | rdata | world_st1b_boss.cpp:332, world_st1b_boss.cpp:1481 |
| 0x570e04 | 0x58ad00 | matched | rdata | world_st1b_boss.cpp:1658 |
| 0x570e24 | - | unknown | rdata | world_st1b_boss.cpp:1661 |
| 0x570ebc | - | unknown | rdata | world_st1b_boss.cpp:1549 |
| 0x570ec8 | - | unknown | rdata | world_st1b_boss.cpp:512, world_st1b_boss.cpp:2488 |
| 0x570f08 | 0x58ae00 | matched | rdata | world_actors.cpp:580 |
| 0x570f14 | 0x58ae0c | matched | rdata | world_actors.cpp:581 |
| 0x570f1c | 0x58ae14 | matched | rdata | world_actors.cpp:496 |
| 0x570f20 | 0x58ae18 | shifted(delta +0, 2-byte values) | rdata | world_actors.cpp:531 |
| 0x570f24 | 0x58ae1c | inferred-weak(neighbour delta, 4B equal) | rdata | world_st1b_boss.cpp:1411 |
| 0x570f28 | 0x58ae20 | inferred-weak(neighbour delta, 4B equal) | rdata | world_st1b_boss.cpp:1407 |
| 0x570f2c | - | unknown | rdata | world_st1b_boss.cpp:1406 |
| 0x570f30 | - | unknown | rdata | world_st1b_boss.cpp:1921, world_st1b_boss.cpp:1921 |
| 0x570f38 | 0x58ae28 | matched | rdata | world_st1b_boss.cpp:1902 |
| 0x570f40 | 0x58ae30 | matched | rdata | world_st1b_boss.cpp:1901 |
| 0x570f44 | 0x58ae34 | matched | rdata | world_st1b_boss.cpp:1878 |
| 0x570f48 | 0x58ae38 | matched | rdata | world_st1b_boss.cpp:1877 |
| 0x570f50 | 0x58ae40 | matched | rdata | world_st1b_boss.cpp:180 |
| 0x576d38 | 0x5931a0 | matched | data | world_st6.cpp:269, world_actors.cpp:248, world_st5_car.cpp:208 |
| 0x576df4 | 0x59329c | matched | data | world_st1b_boss.cpp:777, world_st1b_boss.cpp:1412 |
| 0x576df8 | 0x5932a0 | shifted(delta +0, 2-byte values) | data | world_st1b_boss.cpp:1373 |
| 0x577070 | 0x593520 | matched | data | world_st1b_boss.cpp:1044, world_st1b_boss.cpp:1975 |
| 0x5770b4 | 0x593568 | matched | data | world_st6_boss.cpp:388 |
| 0x5770bc | 0x593570 | matched | data | world_st6_boss.cpp:414 |
| 0x577238 | 0x593728 | matched | data | world_st1b_boss.cpp:1725 |
| 0x57727c | 0x59376c | matched | data | world_st3_vehicle.cpp:379 |
| 0x5772b4 | 0x5937a4 | matched | data | world_st3_vehicle.cpp:297, world_st3_vehicle.cpp:330 |
| 0x5772bc | 0x5937ac | matched | data | world_st3_vehicle.cpp:175, world_st3_vehicle.cpp:208 |
| 0x577310 | 0x593800 | matched | data | world_st4_vehicle.cpp:186 |
| 0x577314 | 0x593804 | matched | data | world_st4_vehicle.cpp:299 |
| 0x577340 | 0x593830 | matched | data | world_st6.cpp:85 |
| 0x577348 | 0x593838 | matched | data | world_st6_boss.cpp:366 |
| 0x57734c | 0x59383c | matched | data | world_st6_boss.cpp:394 |
| 0x577380 | 0x593870 | matched | data | world_st6_boss.cpp:2322 |
| 0x577674 | 0x59cc38 | matched | data | world_enemy.cpp:825, world_enemy.cpp:831 |
| 0x577688 | 0x59cc4c | matched | data | world_enemy.cpp:826 |
| 0x57768c | 0x59cc50 | matched | data | world_enemy.cpp:826 |
| 0x577690 | 0x59cc54 | matched | data | world_enemy.cpp:832 |
| 0x577694 | 0x59cc58 | matched | data | world_enemy.cpp:832 |
| 0x577698 | 0x59cc5c | matched | data | world_enemy.cpp:838 |
| 0x57769c | 0x59cc60 | matched | data | world_enemy.cpp:838 |
| 0x5776a0 | 0x59cc64 | matched | data | world_enemy.cpp:843 |
| 0x5776a8 | 0x59cc6c | matched | data | world_enemy.cpp:843 |
| 0x5776b0 | - | unknown | data | world_st2_actor31.cpp:2280, enemy.cpp:31 |
| 0x579928 | 0x5b3f94 | matched | data | world.cpp:1843 |
| 0x579968 | 0x5b4220 | code-match,content-differs | data | effects.cpp:74 |
| 0x579cd0 | 0x5b4598 | matched | data | world.cpp:941, world_player.cpp:34, world_gameover.cpp:227 |
| 0x579cd4 | 0x5b459c | matched | data | world_st1b_boss.cpp:2384 |
| 0x579de8 | 0x5b46b0 | matched | data | world_player.cpp:35 |
| 0x579e90 | 0x5b4760 | matched | data | event_runner.cpp:244, world_player.cpp:791 |
| 0x579ea8 | 0x5b4778 | matched | data | world_player.cpp:1249 |
| 0x579ed8 | 0x5b47a8 | matched | data | world_modes_orig.cpp:456, world_modes_orig.cpp:622, world_modes_weapons.cpp:25 |
| 0x579f50 | - | unknown | data | world_player.cpp:728 |
| 0x579f78 | 0x5b4848 | code-match-weak | data | world_front_tut.cpp:337, world_player.cpp:1287 |
| 0x579f7c | 0x5b484c | code-match,content-differs | data | world_front_tut.cpp:339, world_player.cpp:1155, world_player.cpp:1287 |
| 0x579fd8 | 0x5b48a8 | matched | data | world_player.cpp:939 |
| 0x57a280 | - | unknown | data | world.cpp:469 |
| 0x57a384 | 0x5bbf80 | code-match,content-differs | data | world.cpp:485 |
| 0x57a388 | - | unknown | data | world.cpp:485 |
| 0x588ea4 | 0x592384 | code-match,content-differs | data | world_st3_boss.cpp:283 |
| 0x588ec0 | 0x5923a0 | matched | data | world_st3_boss.cpp:283 |
| 0x588ee0 | 0x5923c0 | matched | data | world_st3_boss.cpp:925, world_st3_boss.cpp:926, world_st3_boss.cpp:961 |
| 0x588ef8 | 0x5923d8 | matched | data | world_st3_boss.cpp:929, world_st3_boss.cpp:930, world_st3_boss.cpp:965 |
| 0x588f10 | 0x5923f0 | matched | data | world_st3_boss.cpp:1513, world_st3_boss.cpp:1539 |
| 0x588f1c | 0x5923fc | matched | data | world_st3_boss.cpp:927, world_st3_boss.cpp:962, world_st3_boss.cpp:1524 |
| 0x588f2c | 0x59240c | matched | data | world_st3_boss.cpp:931, world_st3_boss.cpp:966, world_st3_boss.cpp:1528 |
| 0x588f3c | 0x59241c | inferred-by-neighbour-delta | data | world_st3_boss.cpp:1540 |
| 0x588f48 | 0x592428 | matched | data | world_st3_boss.cpp:963, world_st3_boss.cpp:967, world_st3_boss.cpp:1199 |
| 0x588f50 | 0x592430 | matched | data | world_st3_boss.cpp:958 |
| 0x588f54 | 0x592434 | code-match,content-differs | data | world_st3_boss.cpp:2325 |
| 0x588f84 | 0x592464 | code-match,content-differs | data | world_st3_boss.cpp:2330 |
| 0x588fbc | 0x59249c | code-match,content-differs | data | world_st3_boss.cpp:2326 |
| 0x588fec | 0x5924cc | code-match,content-differs | data | world_st3_boss.cpp:2331 |
| 0x589024 | 0x592504 | code-match,content-differs | data | world_st3_boss.cpp:2327 |
| 0x589050 | 0x592530 | code-match,content-differs | data | world_st3_boss.cpp:2332 |
| 0x58907c | - | unknown | data | world_st3_boss.cpp:2176 |
| 0x589090 | 0x592570 | matched | data | world_st3_boss.cpp:196, world_st3_boss.cpp:207 |
| 0x589094 | 0x592574 | matched | data | world_st3_boss.cpp:193 |
| 0x5890e0 | - | unknown | data | world_st3_boss.cpp:290, world_st3_boss.cpp:2454 |
| 0x589120 | - | unknown | data | world_st3_boss.cpp:570 |
| 0x589140 | 0x5926a0 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:350 |
| 0x589148 | 0x5926a8 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:355 |
| 0x589150 | 0x5926b0 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:311, world_modes_boss.cpp:322 |
| 0x589158 | 0x5926b8 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:311, world_modes_boss.cpp:322 |
| 0x589160 | 0x5926c0 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:380 |
| 0x589168 | 0x5926c8 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:380 |
| 0x589170 | 0x5926d0 | shifted(delta +0, 2-byte values) | data | world_modes_boss.cpp:410, world_modes_orig.cpp:563 |
| 0x5898c8 | - | unknown | data | world_st1b_boss.cpp:518, world_st6_boss.cpp:2492 |
| 0x58992c | - | unknown | data | world_st3_birds.cpp:346 |
| 0x589938 | - | unknown | data | world_st3_birds.cpp:347 |
| 0x589944 | 0x593a60 | matched | data | world_st4_birds.cpp:75 |
| 0x589a64 | 0x593b80 | code-match,content-differs | data | world_st2_actors.cpp:1125, world_st2_actors.cpp:1131, world_st2_actors.cpp:1132 |
| 0x589aa0 | 0x593bbc | matched | data | world_st2_actors.cpp:1128 |
| 0x589ae0 | 0x593d10 | code-match,content-differs | data | world_st1b.cpp:721 |
| 0x589ae8 | 0x593d18 | code-match,content-differs | data | world_st2_actors.cpp:928 |
| 0x589af0 | - | unknown | data | world_st1b.cpp:806 |
| 0x589be0 | - | unknown | data | world_st1b.cpp:807 |
| 0x589c88 | - | unknown | data | world_st1b.cpp:808 |
| 0x589da8 | 0x593fd8 | matched | data | world_actors.cpp:117, world_actors.cpp:118, hud.cpp:463 |
| 0x58b6b8 | 0x5958f8 | matched | data | world_actors.cpp:114, hud.cpp:463, hud.cpp:470 |
| 0x58bca6 | - | unknown | data | world_actors.cpp:132 |
| 0x5919a8 | 0x59bc70 | matched | data | world_actors.cpp:131, hud.cpp:464, hud.cpp:475 |
| 0x592630 | - | unknown | data | world.cpp:864 |
| 0x592688 | 0x59c960 | matched | data | world_st1b.cpp:1058, world_st1b.cpp:1119 |
| 0x59268c | 0x59c964 | matched | data | world_st1b.cpp:1058, world_st1b.cpp:1119 |
| 0x5926a8 | 0x59c980 | matched | data | world_st2_water.cpp:165, world_st2_water.cpp:359, world_st1b_held.cpp:910 |
| 0x5926d0 | 0x59c9a8 | matched | data | world_st4_vehicle.cpp:98 |
| 0x592744 | 0x59ca1c | matched | data | world_st4_vehicle.cpp:67, world_st4_vehicle.cpp:68 |
| 0x5928c8 | 0x59cba0 | matched | data | world_st2_bats.cpp:771 |
| 0x592940 | - | unknown | data | world_st2_bats.cpp:181 |
| 0x592960 | - | unknown | data | world_st2_actor31.cpp:2163, world_st2_actor31.cpp:2188 |
| 0x5929f0 | 0x59cd08 | matched | data | world_st2_actor31.cpp:825, world_st2_actor31.cpp:1000, world_st2_actor31.cpp:1127 |
| 0x5929f4 | 0x59cd0c | inferred-by-neighbour-delta | data | world_st2_actor31.cpp:616 |
| 0x592a00 | 0x59cd18 | inferred-by-neighbour-delta | data | world_st2_actor31.cpp:674, world_st2_actor31.cpp:788, world_st2_actor31.cpp:1725 |
| 0x592a10 | 0x59cd28 | matched | data | world_st2_actor31.cpp:369, world_st2_actor31.cpp:692, world_st2_actor31.cpp:2124 |
| 0x592a20 | 0x59cd38 | matched | data | world_st2_actor31.cpp:387, world_st2_actor31.cpp:1724, world_st2_actor31.cpp:1765 |
| 0x592a60 | 0x59cd78 | inferred-by-neighbour-delta | data | world_st2_actor31.cpp:559 |
| 0x592a70 | 0x59cd88 | matched | data | world_st2_actor31.cpp:2063 |
| 0x592a80 | 0x59cd98 | matched | data | world_st2_actor31.cpp:993, world_st2_actor31.cpp:1920 |
| 0x592ac0 | 0x59cdd8 | matched | data | world_st2_actor31.cpp:992, world_st2_actor31.cpp:1917 |
| 0x592ac8 | 0x59cde0 | matched | data | world_st2_actor31.cpp:989, world_st2_actor31.cpp:1916 |
| 0x592ad0 | 0x59cde8 | matched | data | world_st2_actor31.cpp:990, world_st2_actor31.cpp:1915 |
| 0x592ad8 | 0x59cdf0 | matched | data | world_st2_actor31.cpp:991, world_st2_actor31.cpp:1914 |
| 0x592ae8 | 0x59ce00 | matched | data | enemy.cpp:29 |
| 0x592bc0 | 0x59ced8 | matched | data | enemy.cpp:30 |
| 0x592cbc | 0x59cfd8 | matched | data | world_enemy_ai.cpp:62 |
| 0x592dc0 | 0x59d0e0 | shifted(delta +41756, 4-byte values) | data | world_st4_enemy.cpp:124, world_st5_enemy.cpp:83, world_enemy_ai.cpp:314 |
| 0x592f18 | 0x59d238 | shifted(delta +41760, 4-byte values) | data | world_st4_enemy.cpp:118, world_st2_enemy.cpp:168, world_st5_enemy.cpp:20 |
| 0x592fc8 | 0x59d2e8 | matched | data | world_enemy.cpp:578 |
| 0x593084 | 0x59d3a8 | code-match,content-differs | data | world_enemy_ai.cpp:459, world_enemy_ai.cpp:463 |
| 0x59309c | 0x59d3c0 | code-match,content-differs | data | world_enemy_ai.cpp:455 |
| 0x5930ac | 0x59d3d0 | matched | data | world_enemy_ai.cpp:482 |
| 0x5930b8 | 0x59d3dc | matched | data | world_enemy_ai.cpp:483 |
| 0x5930c4 | 0x59d3e8 | matched | data | world_enemy_ai.cpp:484 |
| 0x5930d0 | 0x59d3f4 | matched | data | world_enemy_ai.cpp:485 |
| 0x5930dc | 0x59d400 | matched | data | world_enemy_ai.cpp:486 |
| 0x5930e8 | 0x59d40c | matched | data | world_enemy_ai.cpp:487 |
| 0x5930f4 | 0x59d418 | matched | data | world_enemy_ai.cpp:488 |
| 0x593100 | 0x59d424 | shifted(delta +0, 2-byte values) | data | world_enemy_ai.cpp:489 |
| 0x593124 | 0x59d448 | inferred-weak(neighbour delta, 4B equal) | data | world_enemy_ai.cpp:490 |
| 0x593180 | - | unknown | data | world_st4_enemy.cpp:156 |
| 0x593358 | 0x5a20d8 | matched | data | world.cpp:1823 |
| 0x5937f8 | 0x5b0218 | matched | data | world_routes.cpp:1584, world_routes.cpp:1617, world_routes.cpp:1923 |
| 0x593a38 | 0x5b0458 | shifted(delta +180, 2-byte values) | data | world_routes.cpp:1653 |
| 0x593a58 | 0x5b0458 | shifted(delta +141, 2-byte values) | data | world_routes.cpp:1653 |
| 0x593a78 | 0x5b0498 | matched | data | world_routes.cpp:1672 |
| 0x593ad4 | 0x5b04f8 | matched | data | world_routes.cpp:1672 |
| 0x593cf0 | 0x5b0708 | matched | data | world_routes.cpp:1554 |
| 0x593d14 | 0x5b072c | matched | data | world_routes.cpp:1556 |
| 0x593d20 | 0x5b0738 | matched | data | world_routes.cpp:2647 |
| 0x593d38 | 0x5b0750 | matched | data | world_routes.cpp:2647, world_routes.cpp:2748 |
| 0x593da4 | 0x5b07bc | code-match,content-differs | data | world_st2_komono.cpp:749, world_st3_actors.cpp:655 |
| 0x593db8 | - | unknown | data | props.cpp:345, world_st3_actors.cpp:510 |
| 0x593dbc | - | unknown | data | world_st3_actors.cpp:350 |
| 0x593dc2 | - | unknown | data | world_st3_actors.cpp:526 |
| 0x593e40 | 0x5b0860 | matched | data | world_st2_actors.cpp:1340 |
| 0x593e70 | 0x5b0890 | matched | data | world_scene1.cpp:1198 |
| 0x593f48 | 0x5b0968 | matched | data | world_scene1.cpp:1198 |
| 0x594008 | 0x5b0a28 | matched | data | world_scene1.cpp:191, world_scene1.cpp:245 |
| 0x594038 | 0x5b0a58 | matched | data | world_actors.cpp:1281 |
| 0x594158 | 0x5b0b78 | matched | data | world_actors.cpp:1276 |
| 0x59415c | 0x5b0b7c | matched | data | world_actors.cpp:1277 |
| 0x5945d8 | 0x5b0fe8 | matched | data | world_actors.cpp:1223 |
| 0x594604 | 0x5b1018 | matched | data | world_actors.cpp:1235 |
| 0x594648 | 0x5b105c | inferred-by-neighbour-delta | data | world_actors.cpp:1237 |
| 0x594664 | 0x5b1078 | matched | data | world_actors.cpp:1249 |
| 0x594670 | 0x5b1084 | matched | data | world_actors.cpp:1253 |
| 0x594680 | 0x5b1094 | matched | data | world_actors.cpp:1250 |
| 0x59468c | 0x5b10a0 | matched | data | world_actors.cpp:1254 |
| 0x59469c | 0x5b10b0 | matched | data | world_actors.cpp:755 |
| 0x5946b8 | 0x5b10c8 | matched | data | world_st2_komono.cpp:736 |
| 0x5946e0 | 0x5b10ec | matched | data | world_st2_komono.cpp:736 |
| 0x5946f8 | 0x5b1100 | matched | data | world_scene1.cpp:1237 |
| 0x594788 | 0x5b1190 | matched | data | world_st1b.cpp:585, world_st1b.cpp:596, world_st1b.cpp:598 |
| 0x5948a8 | 0x5b12b0 | matched | data | world_st1b.cpp:457, world_st1b.cpp:469, world_st1b.cpp:472 |
| 0x5949f8 | 0x5b1400 | matched | data | props.cpp:537 |
| 0x594a50 | 0x5b1458 | shifted(delta +180, 2-byte values) | data | props.cpp:539 |
| 0x594a68 | 0x5b1470 | matched | data | world_routes.cpp:2093, world_routes.cpp:2112, world_routes.cpp:2816 |
| 0x594a6a | 0x5b1472 | matched | data | world_routes.cpp:2818 |
| 0x594ef0 | 0x5b18f8 | matched | data | world_st1b.cpp:1277 |
| 0x594f08 | 0x5b1910 | matched | data | world_st1b.cpp:1267 |
| 0x594f20 | 0x5b1928 | inferred-weak(neighbour delta, 4B equal) | data | world_st1b.cpp:1266 |
| 0x594f2a | 0x5b1930 | matched | data | world_st6.cpp:585 |
| 0x59504c | 0x5b1a50 | matched | data | world_st6.cpp:410 |
| 0x595058 | 0x5b1a60 | code-match-weak | data | world_scene1.cpp:1016, world_scene1.cpp:1119 |
| 0x595060 | 0x5b1a68 | code-match-weak | data | world_scene1.cpp:1113 |
| 0x5950c8 | - | unknown | data | world_st6.cpp:499 |
| 0x595158 | - | unknown | data | world_st6.cpp:499, world_st1b.cpp:1149, world_st2_actors.cpp:1085 |
| 0x5953d8 | - | unknown | data | world_st1b.cpp:1149, world_st2_actors.cpp:1085 |
| 0x595778 | - | unknown | data | world_modes_train.cpp:1167 |
| 0x595780 | - | unknown | data | world_modes_train.cpp:1321 |
| 0x59579c | - | unknown | data | world_st1b.cpp:1629 |
| 0x59579e | - | unknown | data | world_st1b.cpp:1631 |
| 0x595b00 | 0x5b25a8 | matched | data | world_st2_komono.cpp:483 |
| 0x5960b4 | 0x5b2b5c | matched | data | world_modes_items.cpp:664, world_modes_items.cpp:820, world_st4_actors.cpp:129 |
| 0x5960c8 | 0x5b2b70 | matched | data | props.cpp:231 |
| 0x5960cc | 0x5b2b74 | matched | data | world_routes.cpp:2375 |
| 0x5960e0 | 0x5b2b88 | matched | data | world_st5_car.cpp:87 |
| 0x5961f0 | 0x5b2c98 | shifted(delta +0, 2-byte values) | data | world_scene1.cpp:978 |
| 0x596204 | 0x5b2cac | shifted(delta +0, 2-byte values) | data | world_scene1.cpp:978 |
| 0x596408 | 0x5b2f88 | matched | data | world_st2c_boss.cpp:130, world_st2c_boss.cpp:446 |
| 0x596480 | - | unknown | data | world_st2c_boss.cpp:305 |
| 0x5965c0 | - | unknown | data | world_st2c_boss.cpp:579 |
| 0x5965c4 | - | unknown | data | world_st2c_boss.cpp:2350 |
| 0x596620 | 0x5b3280 | matched | data | world_st2c_boss.cpp:1319 |
| 0x596630 | 0x5b3290 | matched | data | world_st2c_boss.cpp:1319 |
| 0x596640 | 0x5b32a0 | matched | data | world_st2c_boss.cpp:1345 |
| 0x596670 | - | unknown | data | world_st2c_boss.cpp:138 |
| 0x596697 | - | unknown | data | world_st2c_boss.cpp:337 |
| 0x5966b8 | 0x5b32f8 | matched | data | world_st1b_boss.cpp:513, world_st2c_boss.cpp:880 |
| 0x5966f8 | 0x5b3338 | matched | data | world_st1b_boss.cpp:514, world_st2c_boss.cpp:945 |
| 0x596770 | 0x5b33fc | code-match,content-differs | data | world_st5_boss.cpp:102 |
| 0x596774 | 0x5b3400 | matched | data | world_st5_boss.cpp:97 |
| 0x5967a0 | 0x5b342c | matched | data | world_st5_boss.cpp:1134 |
| 0x5967d0 | 0x5b345c | inferred-by-neighbour-delta | data | world_st5_boss.cpp:1137 |
| 0x596818 | 0x5b34a4 | matched | data | world_st5_boss.cpp:1247 |
| 0x596848 | - | unknown | data | world_st5_boss.cpp:1217 |
| 0x596854 | - | unknown | data | world_st5_boss.cpp:1299 |
| 0x596958 | 0x5b35e8 | code-match,content-differs | data | world_st5_boss.cpp:583 |
| 0x5969a0 | 0x5b3630 | shifted(delta +0, 2-byte values) | data | world_st5_boss.cpp:613 |
| 0x5969a8 | - | unknown | data | world_st5_boss.cpp:1521 |
| 0x596ac0 | - | unknown | data | world_st1b_boss.cpp:517, world_st5_boss.cpp:1668 |
| 0x596b18 | 0x5b3cb0 | matched | data | world_npc.cpp:115 |
| 0x596c80 | 0x5b3e1c | matched | data | world_npc.cpp:574, world_npc.cpp:594 |
| 0x596c90 | 0x5b3e2c | matched | data | world_npc.cpp:576 |
| 0x59721c | 0x503a40 | matched | data | world_modes_orig.cpp:127, world_modes_orig.cpp:155 |
| 0x5972f8 | 0x5b4d20 | code-match,content-differs | data | world_st4_boss.cpp:1022, world_st1b_boss.cpp:515 |
| 0x597338 | 0x5b4d60 | code-match,content-differs | data | world_st4_boss.cpp:1022, world_st1b_boss.cpp:516 |
| 0x597b74 | 0x5926a0 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:86 |
| 0x597b7c | 0x5926a8 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:86 |
| 0x597b84 | 0x5926b0 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:86 |
| 0x597b8c | 0x5926b8 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:86 |
| 0x597b94 | 0x5926c0 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:87 |
| 0x597b9c | 0x5926c8 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:87 |
| 0x597ba4 | 0x5926d0 | shifted(delta +0, 2-byte values) | data | world_modes_train.cpp:87 |
| 0x597bcc | 0x5e4b28 | matched | data | world_modes_train.cpp:944 |
| 0x597bd4 | 0x5e4b30 | matched | data | world_modes_train.cpp:809 |
| 0x597bdc | - | unknown | data | world_modes_train.cpp:885 |
| 0x7dc6f4 | 0x5ec844 | matched | bss | world_st3_boss.cpp:153 |
| 0x7dc72c | 0x5ec880 | matched | bss | world_st3_boss.cpp:176 |
| 0x98f200 | - | unknown | bss | world_collision.cpp:62 |
| 0x990a00 | - | unknown | bss | world_collision.cpp:62 |
| 0x9a1a0c | 0xa0c3ec | matched | bss | event_runner.cpp:882, world_st5_actors.cpp:568 |
| 0x9a1a14 | 0xa0c3f4 | matched | bss | event_runner.cpp:874, world.cpp:1151, world.cpp:1152 |
| 0x9a21b4 | 0xa0c894 | matched | bss | event_runner.cpp:882, world_st5_actors.cpp:568 |
| 0x9a21ba | 0xa0c898 | matched | bss | world.cpp:2038 |
| 0x9a21bc | 0xa0c89c | matched | bss | event_runner.cpp:882, world_st5_actors.cpp:568 |
| 0x9a2226 | 0xa0c906 | matched | bss | world_civilian.cpp:544 |
| 0x9a2230 | 0xa0c90c | matched | bss | world_routes.cpp:928, event_runner.cpp:942, world_actors.cpp:149 |
| 0x9a2234 | 0xa0c910 | matched | bss | world_modes_train.cpp:110, world_modes_train.cpp:111, world_modes_train.cpp:828 |
| 0x9a2444 | 0xa0cb24 | matched | bss | event_runner.cpp:882, world_st5_actors.cpp:569 |
| 0x9a244a | 0xa0cb2a | matched | bss | world_modes_train.cpp:536, world_modes_train.cpp:637, world_modes_train.cpp:640 |
| 0x9a2bb4 | 0xa39f44 | matched | bss | event_runner.cpp:891, world.cpp:1143 |
| 0x9a2bbc | 0xa0d038 | matched | bss | event_runner.cpp:768, world_modes_train.cpp:450, world_modes_train.cpp:678 |
| 0x9a2be0 | 0xa0d060 | matched | bss | event_runner.cpp:862, event_runner.cpp:1084, world_enemy_ai.cpp:69 |
| 0x9a2c34 | 0xa0d0b4 | matched | bss | event_runner.cpp:921, world.cpp:1139 |
| 0x9a2c88 | 0xa0d100 | matched | bss | world_st4_boss.cpp:1052, world_st4_boss.cpp:1940 |
| 0x9a34d8 | 0xa0d250 | matched | bss | event_runner.cpp:878, world.cpp:1151, world.cpp:1152 |
| 0x9a5c34 | 0xa0fb74 | matched | bss | world_st5_enemy.cpp:131 |
| 0x9a5c48 | 0xa0fb88 | matched | bss | world_routes.cpp:58, world_routes.cpp:804, world_routes.cpp:1495 |
| 0x9a5c6c | - | unknown | bss | world.cpp:2039, world.cpp:2039 |
| 0x9a5d9c | - | unknown | bss | world.cpp:2039 |
| 0x9a5fe0 | 0xa100e0 | matched | bss | event_runner.cpp:882, world_st5_actors.cpp:560 |
| 0x9a6458 | 0xa10558 | matched | bss | world_st2_bats.cpp:102, world_enemy.cpp:918 |
| 0x9c71c0 | - | unknown | bss | world_st1b_boss.cpp:2358, world_st1b_boss.cpp:2370, world_front.cpp:857 |
| 0x9c71d4 | 0xa34e48 | code-match-weak | bss | event_runner.cpp:894, world.cpp:1147 |
| 0x9c8a74 | 0xa36c14 | matched | bss | event_runner.cpp:1083, world_internal.h:1232 |
| 0x9c8d4c | 0xa39f44 | matched | bss | event_runner.cpp:892, world.cpp:1144 |
| 0x9c8e40 | 0xa36fd0 | matched | bss | event_runner.cpp:798, event_runner.cpp:867, event_runner.cpp:869 |
| 0x9c8e44 | 0xa36fd4 | matched | bss | event_runner.cpp:799, world_enemy_ai.cpp:98 |
| 0x9c8e48 | 0xa36fd8 | matched | bss | event_runner.cpp:800, world_enemy_ai.cpp:98 |
| 0x9c8e50 | 0xa36fe4 | matched | bss | event_runner.cpp:923, world.cpp:1141 |
| 0x9c8e58 | 0xa36fec | matched | bss | event_runner.cpp:916, world.cpp:1138 |
| 0x9c8fc0 | 0xa371a0 | code-match-weak | bss | shooting.h:16 |
| 0x9c911e | 0xa37322 | matched | bss | world.cpp:860, world_st3_fish.cpp:162, world_st3_birds.cpp:72 |
| 0x9ca08c | 0xa39f40 | matched | bss | world.cpp:919, world_st3_actors.cpp:171, world_st3_actors.cpp:198 |
| 0x9ca090 | 0xa39f44 | matched | bss | event_runner.cpp:922, world.cpp:1140 |
| 0x9ca0ec | 0xa39f8c | code-match-weak | bss | world.cpp:2037 |
| 0x9ca0f4 | 0xa39f94 | matched | bss | event_runner.cpp:925, world.cpp:1142 |