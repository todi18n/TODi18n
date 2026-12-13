# Family `stage-scripts`: stage/section/script tables and spawn tables (Hod2.exe -> Tod_e.exe)

Scope: `StageSections::Load`, `World::Impl::LoadStageTable/NoteSectionPolFiles`, `ProcessRequest`, `OnDemandPolFile`, `InlineRecords`, `World::Load`, `SpawnScripted`, `SpawnScene1`, `SpawnSt1b`, `st5::SpawnCar`, `SpawnBird0`, `TaskBat`.
Machine-readable list: `stage-scripts.json` (52 rows); pol/tex file renumbering by name: `stage-scripts-filemaps.json`.
Method: port reader code gives the layout; Hod2.exe/Tod_e.exe bytes compared with pointer relocation and model-id shifts allowed; Tod users confirmed with Ghidra xrefs. "proved" = byte/semantic equality shown (or model ids equal via model->file *name*), "likely" = structural/byte match without a code xref.

## 0. Global facts used everywhere in this family

- File index tables are 1-based in both exes. Pol names: Hod2 `0x4D0EF4 + 4*f` (326 files), Tod `0x4EFB78 + 4*f` (355 files, 29 Tod-only: boss5c..h, tod_*). Tex names: Hod2 `0x4D1410 + 4*f` (443), Tod `0x4F0108 + 4*f` (548). Renumber **by name**: the whole map is in `stage-scripts-filemaps.json` (pol shifts 0/+6/+27/+29, tex order not kept; 5 tex absent in Tod: scr_dc_common, scr_dc_taiken, scr_setumei, scr_setumei_e, scr_dc_option).
- Model ids: Hod2 -> Tod shift +180 for most stage models (also +178, +179, +73, +61, +60, +49, +40, 0). Never add a constant; map via model->file name (see MODEL-ID-AUDIT.md) or read the Tod table the id came from.
- Scalar float/double constants (`F32(exe, 0x0055D2B4)`, `0x004C4380`, ...): Tod has no shared constant pool at a stable delta (neighbour windows differ). Replace by literals. The values of all 111 distinct literals used in this family are derivable from Hod2 (script `/tmp/map.py` output was: 1.0, 0.5, 8.0, 10.0 ...); the only ones with an address worth keeping are `0x569010/14/18` (deg->angle 182.0444, 0.926, 9.29) and `0x568FF8` (7.35), see JSON `deg_to_angle`.

## 1. Stage section tables (`StageSections::Load`, stage.cpp:7)

| Hod2 | Tod_e | meaning |
|---|---|---|
| `0x00576A2C + 4*stage` (12) | `0x005922FC + 4*mode` (14) | ptr to section table: per section 12 s16 object indices, `-1` terminated, stride 0x18 (no count; the port heuristic "two empty sections" is unchanged) |
| `0x00576A5C + 4*stage` (12) | `0x00592334 + 4*mode` (14) | ptr to object table: `{s16 model, s16 drawMode}`, 4 B/entry, no count (use max object index of the section lists) |
| `0x00576A8C/0x00576ABC` (alt, game type 1) | none | Hod2 `0x009CA08C == 1` alternative object tables. Tod `Stage_SelectTables` is `0x00403310` and has no such branch; callers `0x004032C0`, `0x00408DD0`, `0x004945C7` pass the mode (`DAT_00A0C3E8`). Drop the `alt` parameter. |
| none | `0x0059236C` / `0x00591000` | Tod only: when game type `DAT_00A37038 == 3` (boss) `0x004032C0` installs a fixed section list `[1,2,3,34,46]` with stage 1's object table instead of calling `0x00403310`. |

Proved (section lists byte-equal as number lists; object `(model,mode)` pairs equal by model->file name for every object index referenced):
Hod2 stage -> Tod mode: 0..5 -> 0..5 (st1..st6, section lists identical); Hod2 7 (copy of 0) -> Tod 9 (copy of 0, same ptrs as mode 0); Hod2 9 (ending) -> Tod 11; Hod2 10 (adv) -> Tod 12; Hod2 11 (adv2) -> Tod 13.
Not equal / TOD-only: Hod2 6 (trn, 14 sections) vs Tod 6 (tra, 8 sections), Tod 7 (trn, 23), Tod 8 (les, 7), Tod 10 (2 sections, object `6315`); Hod2 8 is a stub (2 sections, one object). Tod 11 (ending) shares stage 5's object table (12 entries) but its section lists reference objects 12..17, which read past the table in Tod: models `-1/0`, so entries with `model <= 0` must be skipped (Hod2 had 6 extra real entries there).
Object model shifts per stage (all names equal): st1 +180 (one +73, one +178), st2 +180/+60/+40/+79/+708 mix, st3 +180/+49/+60, st4/st5 +180, ending +180, adv2 +179, adv +0/+60.
Source changes: `stage.cpp:7-32` (reader), `world.cpp:1869` (`sections.Load(exe, eventMode, gameType == 1)`), `scene.cpp:227`, `play.cpp:2054`. Port event-mode ids 9/10/11 (ending/adv/adv2, e.g. `world_ending.cpp:913`, `world_front.cpp`) must become Tod modes 11/12/13 when they index these tables; mode 7 (Hod2 copy of 0) is 9 in Tod.
Confidence: proved.

## 2. Evt table selection (`LoadStageTable`, world.cpp:1835)

- mode -> evt-name index: Hod2 `0x00579928 + 4*mode` (12 entries: 4..10,-1,-1,3,1,0) -> Tod `0x005B3F94 + 4*mode` (14 entries: 4..12,-1,-1,3,1,0). Reader in Tod: `0x0047CCA0` (reads `0x5B3F94[DAT_00A0C3E8]`, name from `0x4F0B0C`, path format `PTR_DAT_005B3FCC` = "evt\\%s").
- name array: Hod2 `0x004D1C7C` (= entry 9 of `0x004D1C58`) -> Tod `0x004F0B0C` (13 names: adv2,adv,com,end,st1..st6,tra,trn,les). Index of `st1evtbl.bin` = 4 in both, so `tableIndex` keeps its meaning; Tod modes 6/7/8 -> tra/trn/les are TOD-only.
- Subtitle texture per mode (`world.cpp:864`): Hod2 `0x00592630 + 4*mode` -> Tod `0x0059C900 + 4*mode` (14 entries: 485,490,491,492,493,494,490,0,0,0,0,489,0,486 = scr_jimaku*.bin tex numbers in Tod's numbering).
- Fixed-name fallback `st1evtbl.bin`, comevtbl.bin: files only (content differs, 0 identical evt files; the port already uses its prepared TOD dialect).
Confidence: proved (tables read by `0x0047CCA0`/`0x0059C900` users checked by value).

## 3. Event opcode table and actor/komono dispatch ("is the stage script format the same?")

Answer: yes. Same engine, same record format; only addresses, model ids, a few motion ids and a handful of TOD-only types/opcodes differ.

- Opcode handler table: Hod2 `0x005931D8` (96 entries, opcode index) -> Tod `0x0059D700` (117 entries). First 96 have identical shape (default `0x41EBB0` -> `0x4BD820` at 0,42,52,60,76; grouped duplicates 1-4,5-8; section ops 0x28 `0x401670`->`0x4034A0`, 0x29 `0x401630`->`0x403460`). Opcodes 0x60..0x74 are TOD-only (typing). proved (shape + Ghidra).
- Actor type table: Hod2 `0x00593358` (56 pairs, 8 B each) -> Tod `0x005A20D8` (61 pairs). Same type ids; Tod adds types 104,105,106,107,111; default fn `0x0041EBB0` -> `0x004BD820`; init fn `0x0040AC90` -> `0x0044DE80` (caller `0x004517E0`). Port reader: `world.cpp:1805-1809` (`World::Load`), also has `0x70` bound unchanged. Types used by the spawn functions: 0x12 `0x43F9D0`->`0x42CD50`, 0x20 `0x448ED0`->`0x437710`, 0x22 `0x49B0D0`->`0x4B2DB0`, 0x24 `0x482CE0`->`0x477A20`, 0x25 `0x4840D0`->`0x478DA0`, 0x26 `0x48E290`->`0x484620`, 0x28 `0x432610`->`0x420880`, 0x29 `0x432C80`->`0x420EE0`, 0x33 `0x432FF0`->`0x421250`, 0x40 `0x43BD30`->`0x4291F0`, 0x41 `0x461CD0`->`0x4543C0`, 0x44 `0x472B10`->`0x463BE0`, 0x52 `0x43F4C0`->`0x42CB10`, 0x60 `0x4342E0`->`0x422760`, 0x63 `0x435F20`->`0x4238A0`. Confidence: proved (table equality of type ids and of per-type function order; Ghidra spot checks of 0x20, 0x41).
- Komono (type 0x41) ctor table: Hod2 `0x00593580[kind]` (kinds 0..78) -> Tod `0x005AFE58[kind]` (generic ctor `0x461CF0` -> `0x4543E0`, default `0x41EBB0` -> `0x4BD820`). Identical for all kinds except kind 68 (Hod2 `0x463E50`, default in Tod). The generic ctor's per-kind task table, Hod2 `0x005936BC[kind]` (the tail of the same array), is `PTR_FUN_005AFF98[kind]` in Tod (Ghidra `0x4543E0`), 80 entries; identical except kind 77 (Hod2 `0x4717A0`, default in Tod). Tod also reads a per-kind word `0x005B00D8[kind]` (new).
  Per kind used here (Hod2 ctor/task -> Tod): 3 `0x462DF0`->`0x4556F0`; 7 task `0x466930`->`0x458F10`; 9 task `0x472830`->`0x4638E0`; 31 task `0x46A1C0`->`0x45C690`; 34 task `0x46A580`->`0x45CA50`; 38 ctor `0x463420`->`0x455E80`; 39 `0x463510`->`0x455F70`; 40 `0x4636A0`->`0x456100` (task `0x46C570`->`0x45E790`); 41 task `0x46CC50`->`0x45EE00`; 44 ctor `0x4639F0`->`0x456450`; 48 `0x463B20`->`0x456580`; 50 `0x463BA0`->`0x456600`; 51/53/54 tasks `0x46EB20/0x46EBD0/0x46EDC0` -> `0x460750/0x460800/0x4609C0`; 52 `0x463D20`->`0x456770`; 57 task `0x46F350`->`0x460F40`; 66 ctor `0x464500`->`0x456DC0` (lamps); 69 task `0x470500`->`0x4621F0`; 77 not in Tod.
  Port sites that hard-code Hod2 function VAs as task identifiers (`NewTask<...>(..., 0x0046C570)` etc.) are labels only, but any `if (a.fn == 0x00448210)` comparison or table read that returns a function VA (below) must use Tod VAs.

## 4. Per spawn function (reached by the TOD run matrix)

For each: same script format in Tod? where are its tables? Tables are layout-identical (stride, field order) unless noted; only model ids shift.

| function (port) | Hod2 trigger | Tod trigger | tables read (Hod2 -> Tod) | verdict |
|---|---|---|---|---|
| `SpawnScripted` types 0x60/0x63/0x26/0x22/0x20 and komono 3/40/41 | types `0x4342E0/0x435F20/0x48E290/0x49B0D0/0x448ED0`; komono kinds 3,40,41 | `0x422760/0x4238A0/0x484620/0x4B2DB0/0x437710`; kinds 3,40,41 | actor-20 radius `0x4C4D28+4*kind` (89 floats equal) -> `0x4E2438` (read by `0x437710`); actor-20 motions `0x5647A4` {1021,1023,1024,1025} -> `0x4EC980` {1078,1080,1081,1082}; komono40: counts `0x5945D8`->`0x5B0FE8`, k1 `0x594038`->`0x5B0A58` (12x0x18), k0 `0x594158`->`0x5B0B78` (16x8), ptr table `0x5945EC+4k`->`0x5B1000+4k`, models `0x594648`->`0x5B105C`, scale `0x594664/0x594670`->`0x5B1078/0x5B1084`, rot `0x594680/0x59468C`->`0x5B1094/0x5B10A0`; `0x569010`->`0x4F4460` | same format, proved (byte-equal apart from model ids and the motion ids +57) |
| `SpawnScene1` komono 38/39/44/7/9/69, types 0x24/0x25/0x33/0x44/0x52 | ctors above | `0x455E80/0x455F70/0x456450`, types `0x477A20/0x478DA0/0x421250/0x463BE0/0x42CB10` | k38 table `0x593E70` (9x0x18) -> `0x5B0890`; k39 `0x593F48` (8x0x18) -> `0x5B0968`; k44 `0x5946F8` (7x20) -> `0x5B1100` (all byte-equal; xrefs confirm ctors); npc part defs `0x004EC748[id]` (81 entries, `{node,model}`) -> `0x005132C8[id]` (81, node equal, model equal by file name) | same format, proved. Kind 69 stays a generic task (`0x4621F0`). |
| `SpawnSt1b` komono 66/34/57/50/52/77/31, types 0x12/0x28/0x29/0x40/0x44 | ctor 66 `0x464500`; ... | ctor 66 `0x456DC0`; kind 77 absent | lamps `0x595158` (0x14 x 0x20) -> `0x5B1C10`, `0x5953D8` (0x1D x 0x20) -> `0x5B1E90` (only model ids differ: +180/+61); komono50: scale `0x594EF0`->`0x5B18F8`, ptrs `0x594F08`->`0x5B1910` (6 x 0x1C records), counts `0x594F20`->`0x5B1928`; cb function table `0x5926A8` (10 code pointers; index = record P16(8)) -> `0x59C980` (`0x4BD820,0x42F8A0,0x4302E0,0x4303B0,0x430C70,0x430EA0,0x42D2F0,0x42D400,0x42D4C0,0x432130`); constants `0x568FF8`->`0x4F444C`, `0x569018`->`0x4F4468` | same format, proved. Kind 77 (Hod2 `0x4717A0`) has no TOD task: remove or guard. |
| `st5::SpawnCar` type 0x26 state 4 + komono 51/53/54 | `0x48E290`, tasks `0x46EB20/0x46EBD0/0x46EDC0` | `0x484620`, tasks `0x460750/0x460800/0x4609C0` | path-end table `0x576D38 + 4*path` -> `0x5931A0 + 4*path` with piecewise renumber: Hod2 0..17 same; 18.. +16 (Hod2 18->Tod 34); Hod2 0x17A..0x17D = Tod 0x19C..0x19F (+34), matches the existing `NativeCam` comment; wreck points `0x5960E0` (0x2D x 3 s16) -> `0x5B2B88` byte-equal (reader `0x466750`) | same format, proved; paths renumbered, positions for kinds identical. |
| `SpawnBird0` | via `world_st3_birds.cpp:463`, task `0x42E230`, body `0x42E060` | body `0x41A8E0` (reads `0x593A60`) | control points `0x589944` (12 rows x 4 x 3 s16, 288 B) -> `0x593A60` byte-equal | same format, proved. |
| `TaskBat` / `SpawnBat` | bat tasks `0x4464C0..` (state table `0x592944`) | state table `0x59CC1C`, state0 `0x4337D0` (reads `0x59CC18`) | wait bytes `0x592940[idx]` (0,1,2,3) -> `0x59CC18`; wall points `0x5928C8` (2x5x3 floats) -> `0x59CBA0`; spline paths `0x564550` (384 B) -> `0x4E21D8` byte-equal | same format, proved. All float literals read (about 70, e.g. `0x5646xx`, `0x564xxx`, `0x4C4Cxx`) have no stable Tod address: use literals (value list is whatever `F32` returns in Hod2). |

Port code that interprets Hod2 code pointers read from these tables (`0x5926A8` callbacks) or compares task functions to Hod2 VAs needs a Tod-VA mapping; those VAs above are the Tod equivalents.

## 5. Resource requests (`ProcessRequest`, `OnDemandPolFile`, `InlineRecords`, `NoteSectionPolFiles`, `ResetTexFiles`)

- model -> pol file (u16): Hod2 `0x004E83B4 + 2*model` -> Tod `0x00509370 + 2*model` (sites: world.cpp:211? (`OnDemandPolFile` 383), `ProcessRequest` 432, `InlineRecords` 497, `NoteSectionPolFiles` 1882, world_internal usage). Proved: all stage objects of 10 tables give equal file *names*.
- file -> id list: Hod2 `0x004E794C + 4*file` (u32 ptr to s16 list, 444 slots) -> Tod `0x00508688 + 4*file` (550 slots); counts Hod2 `0x004E803C + 2*file` (s16) -> Tod `0x00508F20 + 2*file`. Verified by common.bin (Tod 368 ids vs Hod2 373), all 313 other same-name files equal length with +shift id lists; 13 files differ in length (common 373/368, boss5b 362/121, boss5 376/133, komono_1 117/156, komono_4 1/224, znassb ..., listed by `stage-scripts-filemaps.json` names; typing-modified).
- file -> name (for `InlineRecords` file path): Hod2 `0x004D0EF4 + 4*file` -> Tod `0x004EFB78 + 4*file` (see section 0).
- `0x50/0x51` model ops and `0x52/0x53` pol ops carry model ids / pol file numbers from the event scripts; scripts in Tod already use Tod numbering. Literals in the port that name Hod2 numbers need renumbering via the filemaps: `kFiles` in `OnDemandPolFile` (world.cpp:379: 25 -> 25, 70 -> 76, 72 -> 78, 75 -> 81, 79 -> 85, 87 -> 93, 90 -> 96, 91 -> 97, 95 -> 101, 100 -> 106, 103 -> 109, 105 -> 111, 106 -> 112, 108 -> 114, 109 -> 115, 117 -> 123, 128 -> 134, 139 -> 145, 141 -> 147, 143 -> 149, 144 -> 150, 146 -> 152, 149 -> 155, 152 -> 158, 155 -> 161, 158 -> 164, 159 -> 165, 164 -> 170, 185 -> 191, 194 -> 200, 208 -> 214, 209 -> 215, 221 -> 227, 222 -> 228, 231 -> 258, 232 -> 259, 266 -> 293, 280 -> 307, 281 -> 308, 282 -> 309, 283 -> 310, 284 -> 311, 285 -> 312, 286 -> 313, 307 -> 334; 465 is not a Hod2 pol file (typing file, no map)). Other literal numbers: pol 0x26 -> 44, 0x3D -> 67, 0x41 -> 71, 0x4D -> 83, 0xBE/0xBF -> 196/197 (player1/2), 0xA6 -> 172, 0xB9 -> 191; tex 1 -> 1, 0x26 -> 44, 0x147 -> 356, 0x159 -> 410, 0x17B -> 487, 0x183 -> 495, 0x156 -> 371, 0x1B5 -> 406, 0x15F -> 416, 0x16F -> 430, 0x171 -> 432, 0x170 -> 431, 0x172 -> 433.
- Blood files `0x0057A384/88` (`ResetTexFiles`): Tod `0x005BBF80/84` = 547/548 (0x223/0x224). `texFiles.assign(0x1BD,0)` -> 549. likely (byte context).
- Resource type handler table (Hod2 `0x00588C20`, 12) -> Tod `0x005E45E8` (12, same shape; not read by the port). likely.
- Resource op numbers 0x50..0x5A, queue behaviour: not exe data; unchanged in Tod's resource code (handler table above has same arity).
- `CullFlipModel` list `0x0057A280` (6048,6049,6307,6309,-1; world.cpp:~459): NOT FOUND in Tod (searched +0..259 shifts). Open.

## 6. `World::Load` (world.cpp:1793) leftovers

- `kHalfFovVa 0x004ED1D0` (double 0.3587): Tod `0x00513CD0` byte match (likely; no code xref checked).
- Actor type table: section 3. `LoadSkyTable`, `hanging`, `breakable`, `enemyTables`, `cameraBank`, `ListMotionFiles`: other families.
- `StageSections` via `LoadStageTable`: section 1/2.

## 7. Open / unknown

1. `CullFlipModel` table (`0x57A280`) location in Tod unknown.
2. Hod2 `0x4C4D28` actor-20 table beyond entry 89 and the actor-0x45 radius index (`+0x45*4`) were not individually matched in Tod's types 104-107,111 (TOD-only types); the port does not handle those via this family.
3. Per-file model id list differences (13 files, e.g. boss5/boss5b/komono_1/komono_4) mean `ProcessRequest` slot marking differs from Hod2 for those pol files; the port already prefers `typingReference.PolModels` for TOD-prepared data, so these only matter on the non-prepared (exe) path.
4. Tod komono kinds >= 78 / Tod-only komono table `0x5B00D8` and actor types 104-107,111 not analysed (no Hod2 counterpart in the port).
5. `kFiles` entry 465 has no Hod2 or Tod name (typing file).
6. Stage tables for Tod modes 6/7/8/10 (tra/trn/les, 8/23/7/2 sections) belong to the typing modes; their section/object layout is the same record format but the port currently sources them from the prepared bank.
7. Scalar float constants: literals recommended, not addressed.

Coverage: of the 12 scope functions all exe table roots found in Tod (about 50 of ~58 roots, ~86%); the rest are the scalar constants (replace by literals) and `CullFlipModel`.
