# VS CPU contest runs H1-H3 (s101, 2026-11-23)

Chapter 1, human = autotype on both sides (original `autotype=1` via `poke A43004`, warp 4; port `ctl autotype --cps 25`), opponents 2-4
(AMY = H1, DAVID = H2, HARRY = H3). The original ran on the LAPTOP in a private prefix (`~/s101-run`, Xephyr :659; refbox's `~/s92v-refbox` belongs to
other sessions). Tools in `refbox-tools/`: `poll_s101.py` (target transitions of slot 0/1 at `0x83603C/40`, prints `CPULOCK rel=<frames> ...` and a SUMMARY;
prefix path inside is the laptop one), `run_s101.sh`, `poke_s101.py`. Unlock without a password: `poke A3C95F 07 07 07 07 07` (flag 0x40 at `0xA3C948`).
Laptop recipe notes: window focus must be given (`xdotool windowfocus <TOD window>`) or Return is ignored; typing the password through xdotool
drops letters, poking is more reliable; menu drum order: ... Boss mode, VS CPU mode, Rankings.

## Original (poller, polling misses a lock that completes inside one frame, so counts are lower bounds)
| opponent | run | human locks | CPU locks | shared | CPU alone | score human / CPU | frames |
|---|---|---|---|---|---|---|---|
| AMY | 1-4 | 48 50 48 50 | 2 4 5 3 | 2 3 2 1 | 0 1 3 2 | 5092/2450 5099/2477 5255/2532 5069/2480 | ~15400 |
| DAVID | 1-3 | 45 48 45 | 7 9 9 | 0 5 1 | 7 4 8 | 4590/1798 4958/1790 5057/2085 | ~15600 |
| HARRY | 1-3 | 50 48 50 | 7 7 4 | 6 7 3 | 1 0 1 | 5096/2482 5115/1450 4661/2510 | ~15300 |
AMY's CPU locks sit at rel 8540 / 8742 / 8844 (the chapter boss, scene kind 4), nowhere before.

## Port (`tod` build at bb8b936, trace `HOTD2_VSCPU_TRACE=1`; `selects` counts every `vscpu select` line, i.e. also re-selects)
| opponent | selects | shared | CPU score | human score |
|---|---|---|---|---|
| AMY | 9, 7 | 1, 5 | 0, 0 | 2683, 2655 |
| DAVID | 16, 10 | 16, 10 | 0, 0 | 2639, 2634 |
| HARRY | 20, 21 | 18, 19 | 0, 0 | 2650, 2658 |
AMY: first select f8577 (the boss, same place as the original); before that the port CPU does nothing, like the original.

## Findings
1. **H1 (AMY): same shape** - the CPU only engages at the boss, in both builds.
2. **Port CPU never scores against an autotyping human** (`cpu=0`, 0 kills, every run) while the original's CPU ends with 1450-2530 points (about half the human's). In the port almost every CPU lock is a SHARED one (the human already holds the word, the human finishes first); the original has a mixed picture (DAVID mostly CPU-alone, HARRY mostly shared). The human totals also differ by ~1.9x (original ~5000, port ~2650): both facts point at scoring (chapter-end bonus? boss rows?) or at timing of the CPU's first key, NOT at the contest rule itself. Next step: poll the original's `0x879CEC/EE` live and per word to see where the CPU's points come from; check whether the original CPU gets lock + first key BEFORE the autotyping human (the original locks the same frame a word spawns).
3. The steal/yield branches themselves were not isolated: 'shared' counts include plain double locks. A decisive test needs a human that types slowly (autotype off, scripted keys), so a CPU steal can run to completion.

## Update 2026-11-24 (user)
Finding 2 ("port CPU never scores against an autotyping human") is **dismissed**: the user played VS CPU themselves and saw the port's CPU type, steal and kill words. VS CPU has no result screen, so the score gap cannot be judged in play; treat the autotype/score-poll mismatch as a harness artefact, not a port bug.
