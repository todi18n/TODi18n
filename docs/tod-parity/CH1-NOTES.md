# Chapter 1 (Arcade, stage mode 0) — parity check against the original (s79, 2026-11-20)

Port: `tod --arcade 1` with the patched bank (`~/tod-work/bank-ext/tut.bank` == shipped `typing_reference.bank` == `typing_reference.ext.bank` for stage 0;
`typing_reference.intro.bank` is NOT patched). Original: warp-patched Todus.exe on a private prefix (`autotype=1`, `warp=1`), same chapter.

## Result: no remaining difference found, nothing to fix in the engine or the bank

- **Importer gap in chapter 1.** s78's patch changed 42 bytes of stage 0 (two `0xA 1 ... end ... 0xA -2` agent scripts at part-2 offsets
  0x1EB0..0x1FD8 and 0x6A88..0x6D18: path / camera / motion ids 851 -> 810, 921/922 -> 880/881, 0x41 -> 0x4041 ...). These are the Harry / Amy / G
  cutscene agents. A scan of the patched bank for `end` followed by another `0xA` command finds only the two `-2` markers in stage 0, both converted.
  The three remaining `0xA 0` after an `end` (and one `0xA 4347`) in stage mode 1 (chapter 2) are NOT continued by `npc_script` — for s80 to check
  (may be data, not a script).
- **Scenes compared** (2 s screenshots of the original and the port, whole chapter): intro cars/Zeal, street zombies, library (window zombies, G on the
  floor, "Harry and Amy are coming to back us up", "Hurry, GO!"), garden (man "I don't wanna die"), gate woman, well man, ruins (G in the grey suit /
  Amy / man with glasses), bloodstains, alley 10-in-30 mission, manhole crawler, bridge zombies + barrel, woman on the crates ("Thank you. Please take
  this."), burning street, Zeal + Judgment intro, boss, ending cutscene (Amy, Harry, G, "Let's meet at Sunset Bridge"), result book. Same scene order,
  same camera work, same agents (3 people in every dialogue). Differences seen were random per run in BOTH games: zombie weapon (red hammer or axe),
  item cards (Tranquilizer / Balloon Head Meat / Life+1 / Zombie Suit), zombie words.
- **Stall hunt** (`--arcade 1`, ctl `autotype --human`, seeds 11..31, 2.5-8 cps; detector = same (section, tick, script pc, live, prompts, words, camera)
  for 50 s while running): seeds 22/23/25 (5, 6, 5 cps) played the whole chapter to the result book; 2.5 / 4 / 8 cps runs lost all lives
  at the Judgment boss (the game, not a stall). No stall. A quiet period of ~75-95 s in section 9 with a live enemy and no prompt is the boss
  walking in / attacking (the original has the same lull).
- **Notes the engine raised in a whole chapter** (`HOTD2_NOTE_FRAMES=1`): only `item drop slot 16 ... not ported` for the breakable props at
  (-26,1,-350) scene 1 and the barrels (model 2641) in scene 6 — the typing pickup card is shown anyway, no visible loss; and the missing
  `pol/bg_adv19.bin` save-data note at frame 0. The note now carries the prop model / position / scene.
- Behaviours in chapter 1 (`HOTD2_ENEMYLOG=1`): kinds 7/8/0x13, behaviours 1 13 15 18 26 33 34 35 37 39; all implemented (no "not ported" note), the
  kind 0x13 variant 7 behaviour 33 throwers (bridge zombies) run through the hand-over without hanging.

## Recipe
```sh
cd ~/projects/hotd2-re-sNN/tools/pi/local/session && . ./env.sh
./start_port_tod.sh --arcade 1            # needs the patched bank (default tut.bank)
python3 -I ../../../ctl.py --sock $HOTD2_CTL autotype --human --cps 5 --typo-rate 0.03 --seed 3 --seconds 900 --stop-when "s['results']"
# the original: ./start_original.sh, Return x9 at 2.5 s starts chapter 1 on a fresh profile (todi18n.ini autotype=1, warp=1)
```
`HOTD2_NOTE_FRAMES=1 HOTD2_ENEMYLOG=1 HOTD2_CIVLOG=1` before `start_port_tod.sh` log notes / enemies / civilian ops into `$SW/play.log`.
Note: in `--arcade 1` the chapter select is forced, so after the result book chapter 1 starts again (not a bug).
