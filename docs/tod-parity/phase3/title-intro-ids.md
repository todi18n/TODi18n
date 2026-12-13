# Title / intro / how-to-play ids (p3u-title)

Three Phase 3 leftovers that left the title street, the intro scenery and the how-to-play backdrop black. Disassembly: `objdump -D -b binary -mi386 --adjust-vma=0x400000` over `Tod_e.exe` (.text file offset = RVA).

| what | was | now | proof (Tod_e) |
|---|---|---|---|
| title camera path (`TaskTodTitleCamera`) | `0x2D` (cp_title.bin, a view far from the street models) | **`0x12`** (a path inside cp_demo.bin, ids 0..0x21) | `0x496E3B push 0x12` before the camera evaluator `0x40E650`, in the title task (tick counter `0xA10210`, `cmp eax,0x1E0` at `0x496E5E`); the evaluated position (-1040, 84.2, -553.8) is the street in front of the title actor at x -1070 |
| how-to-play camera (`TaskTutCamera`) | `0x1E` (Hod2 number of cp_tuto) | **`0x2E`** (cp_tuto, Tod id) | `0x4ABE61 push 0x2E` before `0x40E650` |
| section tables of the story modes (`LoadStageTable`: `sections.Load(exe, eventMode)`) | port event mode (10 / 11 read tables 10 / 11 = other, unused rows) | **`TodEventMode(eventMode)`** (6 -> 7, 9 -> 11, 10 -> 12, 11 -> 13) | tables `0x5922FC` / `0x592334` are indexed by `DAT_00A0C3E8` (see `exe_image.h`); `StageSections::Load` already documented "Tod_e stage mode" |

Not changed, same class, unproved: `world_gameover.cpp` camera `0x1F` (cp_gmovr is Tod id `0x2F`; no `push 0x2F` + `call 0x40E650` pair found, so the call site is not located).

## TYPE OR DIE! card (title from tick 0)
The card actor (`TodTitleActorCreate`) set `rot[1] = 0x8000`. Tod_e `0x496EB0..0x496F57` sets kind 7 (`[anim+0x60]`), motion 0x3EA (`+0x20`), node 1 model 0x1CFA (`+0x108`), the position (-1070.25, 13.52, -521.56) and **no yaw**. Motion 0x3EA (hod1.bin, 1379 ticks) has root rotation (-0x8000, 0, -0x8000) = a half turn about Y at frame 0, so with the extra 0x8000 yaw the card showed its other side (zoomed, no letters, different texture region). The old build did not apply the clip's rotations, which is why the yaw hack looked right there. Yaw is now 0. Model/motion ids 0x1CFA / 0x3EA / 0x439 were already Tod ids (Tod_e `0x496A45`, `0x496EDF`); the title sounds (0x836A9 -> sound/SE/TYPOD_Y/typing2.wav, 0x17A9 / 0x117A9 -> SE/COMMON2/zombie_002_16 / _003_16.wav, 0x20000131 -> voice/org/Title_TOD.wav) resolve to existing files.
"PRESS ENTER KEY" at ticks 4..31 of a from-0 title is the original's blink (`0x410CD2`: counter 0xA0FB84 >= 4 and blink bit 0x20 clear, table `0x4DB030[mode]`), not a defect.

`world_gameover.cpp` camera 0x1F -> 0x2F (cp_gmovr; id list in Tod_e `0x4DAC40` file 5, Hod2 + 16 like cp_tuto); the call site itself was not located in Tod_e.

## Story modes' VM index (intro never ended)
`EventRunner::Start` was given the port event mode (10 adv, 11 adv2) as the index into the raw `comevtbl.bin` pointer table, which is indexed by the Tod VM mode (12 adv, 13 adv2; 11 = ending, already special-cased). Mode 11 happened to run (its entry/scene tables line up closely enough that the first op was read 4 bytes off, `next_variant` instead of `stage_reset`); mode 10 found no script at scene 0 and the VM idled forever (black, no Stage_End). Both now start with `TodEventMode(mode)` (12 / 13). Result, idle no-flag run: adv2 (13) ~4900 ticks -> adv (12) ~3700 ticks -> title card -> street title -> how-to-play -> demo -> intro again, 13,800 frames per cycle, no black frame in 50 shots up to frame 90,000. The intro lasts ~8,800 ticks (~145 s at 60 Hz); `ORIGINAL-MENU-FLOW.md` measured ~150 s on the original.
