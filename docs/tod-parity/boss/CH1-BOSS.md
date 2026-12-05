# Chapter 1 boss (Judgment on his mount, then Zeal): word-box timeline of the original

Measured 2026-11-27 on the running `Todus.exe` (laptop Wine, Boss mode "Judgment", warp 1) by memory polling every game frame
(`/proc/PID/mem`, no debugger). Boss mode and Arcade chapter 1 use the same boss tasks; the port's Arcade run was compared too.

## Objects (original, Todus.exe)

| object | how found | fields used |
|---|---|---|
| mount ("Kuarl") | heap task whose first dword is `0x48A0A0` (update fn; code in `FUN_0048a370`) | `+0x1316` sub, `+0x34` flags, `+0x11C` hp (90), `+0x1398` = rider |
| rider (Judgment, then Zeal) | `mount+0x1398` | `+0x1316` sub, `+0x34` flags, `+0x194` typing flags, `+0x11C` hp, `+0x1364` blows landed |
| prompt (word box) | tasks `0xA39600..0xA39638`, prompt = `[task+0x24]`, owner = `[prompt+0x20]`, length byte `prompt+0x98` | the owner is **always the rider** |

The prompt's visibility gate is `FUN_004B2C80` (read-only decompile): owner `+0x194 & 0x400000`, `& 0x8000`, **`& 0x400`** clear, hp
`+0x11C != 0`, owner `+0x34 & 0x8100` clear and `+0x34 & 1` set, `[0xA377C8] != 1`. The mount never has a box (its `+0x194` is 0).
While the gate fails the prompt object is gone (length 0); a new word is picked when the gate opens again.

## Judgment (rider hp 300 -> 90), idle player, one attack cycle (frames from `boss1_idle`)

| frame | event | rider sub | box |
|---|---|---|---|
| 4765 | mount sub 1 (walk-in) | 1 | `+0x194` bit 0x400 cleared one frame later (4766): **box shown** |
| 5182 | mount sub 2 (attack starts) | 1 -> 5 (step back, 21 frames) -> 7 (charge, 93 frames) | shown |
| 5297 | charge ends | **10** (wait for the blow); bit 0x400 **set** | **gone** (41 frames before the blow) |
| 5338 | blow lands (lives -1, rider `+0x1364` = 1) | 10 | gone |
| 5407 | mount sub 3 (retreat); next frame rider sub 1 (no jump-back sub in the original) | 1 | gone (bit 0x400 still set) |
| 5548 / 5668 | mount sub 4 (wait) / 5 | 1 | gone |
| 5669 | mount sub 1 again | 1 | bit cleared 5670: shown again, **new word** |

A word kill (autotype): rider hp -40, rider sub 2 (101 frames, flags `0x40000181`), 3 (21), 4 (until the mount is back in sub 1, mount goes
6 -> 3 -> 4 -> 5 -> 1); bit 0x400 set at the kill, cleared one frame after mount sub 1. Kill -> next box = 329 frames (port 328).

So the box exists exactly in rider subs 1, 5, 7 **while the mount is in sub 1 or 2**. The port used to keep it in sub 10 until 8 ticks before the
blow (a guess); it now hides it from the first frame of sub 10.

## Zeal (rider hp 90 -> -30, three kills of 40)

The mount lies down (mount sub 0, flags `0x8083`). Rider subs: 0, 1, 2 (rise), 3, **8** (181 frames, the 3-2-1 counter), **4** (flight, box),
**6** (attack, 63 frames), **8** (181), 4 ... After a word kill: 10 (62), 11 (62), 13 (12), 8 (181), 4.

* Box: only in sub 4. Gate: rider flags `0x181` (bit 0x100) in subs 2, 3, 6, 8, 10, 11, 13 hide it; sub 4 has `0x81`.
* The hit on the player lands on the first frame of sub 6, the box goes on the same frame, comes back with sub 4 = 63 + 181 = 244 frames later.
* Idle cycle: sub 4 lasts 286-313 frames (the flight path), so one cycle is 530-560 frames.
* **Counter digits** (original screenshots every ~43 frames after a kill): no digit during the hit reaction (10, 11, 13 = 136 frames); "3" appears
  when sub 8 starts, then 2, 1 (60 frames each); the "0" comes with sub 4 and the box. So kill -> next flight = 136 + 181 = **317 frames**.
  The port counted the 180 frames from the kill itself (179 frames to the next box); it now counts them from the end of the reaction (317).

## What changed in the port (`src/game/world_st1b_boss.cpp`)

* `TypingBoss1`: Judgment's box in sub 10 removed (was: visible until `blow tick - 8`), everything else was already equal to the table above.
* Zeal: the "counter from the hit" shortcut (`BossState::zealWaiting`) removed; sub 7 counts its 180 frames from the end of the hit reaction.

Verified in the port (`--boss 1`, idle and autotype, per-frame log): box on 318-948 and 1357-1889 with the sub 10 entries at 949 and 1890;
Zeal kill -> next box 317 frames, wait 181. Not verified: Zeal's attack timing against the original beyond the counts above; Arcade chapter 1
was only run to the first two knight attacks (same numbers as Boss mode).

Pollers used: `ch1_boss_poll.py` (per-frame mount/rider/prompt log) and `ch1_boss_summ.py` (prints a line on each change); the Zeal runs poked the rider hp to 90 at the start of the fight (clear bit 0x400 by hand when skipping the knight) or let autotype (`0xA43004` = 1) kill.
