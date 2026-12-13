# Drill + popups fidelity (p3w-drill, 2026-12-04)

Original run: private Wine prefix (`~/p3w-orig`, warp build `Todus.exe`, 60 fps `ffmpeg x11grab` recordings), compared with the port.
Addresses are Tod_e.exe.

## 1. Drill name popup (`world_typing_drill_name.cpp`)
* `0x498250(name, param_2, alpha)` picks its art from `[0x834008]`: `& 0x60 == 0` and `& 1` = edit variant (0xBC8, `0xBBD + 0xE*(flags&2)`,
  `0xBBC` if flags&8 else `0xBBE`, ordinal `0xBB2 + param_2`); `& 0x20` / `& 0x40` = the "Is this name OK?" slip (0xBCA / 0xBC5, 0xBCD, 0xBC9,
  0xBCC at y = 243 / 270 from param_2).
* Writers of `[0x834008]`: `0x47E114` = 0xB (final report), `0x491AA1` = 0xD (chapter ranking), `0x40889D` / `0x4A789B` = 0x20, `0x4A7AD8` = 0x40,
  `0x4980DF` = 0x20 around the report's confirm (restored after). Initial value 0.
* The Drill's callers (`0x4088CB` in the init/update pair `0x408630/0x4087D0`, `0x4A78C9` / `0x4A7B24` in the 0x4A77C0 task) call it only for
  states != 1 with flags 0x20 (confirm). State 1 (typing the name) is drawn **inline on the book page** by `0x408AA0` ("NAME ENTRY" box, cursor sprite 0x288,
  rank rows), not by the popup. Original and port screenshots agree (book with "NAME ENTRY" + typed letter, then the "Is this name OK?" slip with NO circled).
* So the popup's edit branch (0xBBC / 0xBBD / 0xBCB) in the Drill code was dead (never drawn); removed. Report variant (0xB: 0xBCB + 0xBBC + ordinal 0xBB2+rank,
  0xD: 0xBBD) lives in `world_typing_report.cpp DrawName` (77708c8) and is unchanged.

## 2. "RANK A" exit animation (`world_typing_hud.cpp` FeedbackHud)
* Original draw task code `0x40ABBC..0x40ACB2` + `0x4AC960`: age counter `[task+0x44]` 0..0x5A, `remaining = 0x5A - age`; if `remaining < 15`:
  `sx = remaining * [0x4DA6C4]` (0.0666667), `sy = 15 / (remaining + [0x4DA500](0.01)) + [0x4DA4F0](1.0)`; alpha `1.5 - age * [0x4DA6CC](0.0111111)`;
  backdrop 0x1B80 (player 0) / 0x1B82 (other), then 0x1CC3 + 0x1CC4+grade. All constants read from Tod_e: identical to the port's numbers.
* Visual check: 60 fps recording of the original Drill 1 (RANK A rises, last frames collapse sideways into a thin vertical streak with glass shards) vs port
  `shotseq`: same shape. No change.

## 3./4. Axe drill (Drill 10, Special Keys 1)
* Word boxes: present in the port (`$`, `D`, `1` over the axes, autotype plays through); the original also shows boxes when autotype is off
  (single letters 8 V : M X ...). d90da7b holds.
* Open differences vs the original (screens `~/p3w-orig/cmp10.png`, `cmp10b.png`, not fixed):
  1. Weapon variety (FIXED 2026-12-06: world_enemy.cpp EnemyInitPose scatters the held model over 0x221F..0x2223 / 0x2217..0x221B in the drill; SpawnThrownWeapon already maps held i -> thrown 0x271+i like Tod_e 0x449130, so a prop looks the same in hand and in the air; the original's own pick is still unknown, so the scatter is a private LCG, not the game RNG). Original findings: the original's thrower zombies (kind 0x13) hold a random weapon per hand (memory scan of the running original: node 5 model
     0x221F..0x2223, node 8 0x2214..0x221B, i.e. five models per hand), flying objects are hatchet / hammer / can / ladle-like props.
     The port always creates 0x221F / 0x2217 (the static skeleton value `0x4F698C` / `0x4F6938`), every thrown prop is model 0x271.
     No writer of 0x221F+n was found statically (no immediate / lea stores of 0x221F..0x2223 / 0x2217..0x221B; the rand call sites with `% 5` in
     0x44xxxx are sound / motion picks), so the original's source of the variety is unknown.
  2. Body texture: original zombies have green knee patches and a cleaner face, the port's have red knees and bloody faces (same node models, so a
     texture set / damage-texture choice, not geometry).
* Resting pose: arms hang in the original (sampled at several frames) vs wider/raised in the port at the same animation moment; motion phase differs (both
  idle loops), not conclusively different.

## 5. Drill 6 (Coin Keeper) coin size
* Not verified: the original's Reflex 3 is locked behind Reflex 1/2 passes (unlock order SK1-3, Reflex 1-3 ...), and no unlock cheat was found in the time available.
* Checked statically 2026-12-07 (Ghidra, `Tod_e.exe`): the coin is an event-record vehicle (model 0x10F0, record scale 5.0 = `p0C 40A00000`, read from the game's own data) and motion function `0x432130` (case 0) sets radius `0x124 = 3.0`, exactly as the port's `Motion9`; nothing in the PC motion changes size. Size is therefore data-driven and identical by construction; only a live side-by-side was never done.

## 6. All 13 drills to the result page (port, autotype)
`--drill N`, ENTER, `ctl.py autotype` until the result book; then ENTER (inline NAME ENTRY page), `type ab`, ENTER ("Is this name OK?" slip with the letters), all viewed.
Drills 1,2,3,5,7,8,13 end by themselves under autotype. 4 (barrels), 6 (coin), 9 (perfect), 10-12 (special keys) never fail under a perfect autotype, so they were driven with
25 s of autotype then junk keys / idle until the drill ended (barrels 28, coin 0m37s36, 9 times, 20 axes, 38 frogs, 6 zombies). All 13 result pages, name entries and
confirm slips render correctly. Observations (not bugs proven vs the original): Final Exam page shows "Number of words 102 / Completely typed words 110";
Special Key 2 "24 / 38" (single-key targets are counted in the typed total only). Coin drill with a perfect autotype: after ~60 s the view is a flat tan
screen with only the word box (the coin keeps accelerating, `drillSpeed += drillStep` forever from PC 0x4329FF; not compared with the original).
Arcade chapter-1 ranking popup ("NAME ENTRY / AC MODE / CHAPTER RANKING 1ST") re-checked on screen after the change: unchanged.
