# Working on TOD parity in a parallel worktree

Several Claude sessions work on this repo at the same time (main checkout, `-instructor`, `-kbd`, ...). They share one
machine, one X server, one set of build artefacts and one Wine install. This page is the recipe for starting another
session without disturbing the others, and the one hard rule: **never signal a process you did not start.**

## What is shared, what is private

| Resource | Shared? | Rule |
|---|---|---|
| `~/tod-work/wine` (Wine binaries) | shared, read-only | use, never modify |
| `~/tod-work/prefix`, `~/tod-work/install` | owned by the first session (`:7`) | **copy**, never run from them |
| `~/tod-work/port`, ctl socket `hotd2.ctl`, `~/build/hotd2-linux-full` | owned by the first session (`:8`) | do not touch |
| `~/dl/hotd2re-1.9-data`, `~/tod-work/bank-ext/tut.bank`, `~/tod-work/scan/focus.py`, `~/tod-work/xvenv` | shared, read-only | use |
| Xephyr displays | one per owner | `:7 :8` first session, `:17 :19 :27` kbd/other, `:37 :38` session s5 |
| worktree, build dir, scratch dir, ctl socket, wine prefix | **private per session** | see below |

Before choosing numbers run `ls /tmp/.X11-unix; git worktree list; ls ~/build` and pick unused ones.

## Session s5 (this one)

| | |
|---|---|
| worktree / branch | `~/projects/hotd2-re-s5` / `tod-parity-s5` (from `linux-port` e51985a) |
| build dir | `~/build/hotd2-s5` (Release, GLES2, SDL3) |
| scratch | `~/s5-work` (screens, logs, `ctl.sock`, private `wprefix` + `winstall` copies) |
| displays | `:37` original (Wine), `:38` port |
| ownership tag | env `TOD_SESSION=s5` on every process the session starts |

All of it is parameterised in `tools/pi/local/session/env.sh`. **A new parallel session** copies the worktree recipe
below with its own tag `sN`, own displays and dirs, and writes them to `tools/pi/local/session/env.local.sh` (git-ignored,
sourced by `env.sh`; `env.sh` itself stays untouched and committed). Example (s21, displays `:217 :218`; check
`ls /tmp/.X11-unix` and the other sessions' notes first, s18 already holds `:157 :158`):
```sh
echo 'export S=s21 SD_ORIG=:217 SD_PORT=:218 SW=$HOME/s21-work SB=$HOME/build/hotd2-s21 SR=$HOME/projects/hotd2-re-s21' \
  > tools/pi/local/session/env.local.sh
```

### Create the worktree

```sh
cd ~/projects/hotd2-re
git worktree add -b tod-parity-sN ~/projects/hotd2-re-sN linux-port      # or any base commit
cmake -S ~/projects/hotd2-re-sN -B ~/build/hotd2-sN -DCMAKE_BUILD_TYPE=Release \
      -DHOTD2_ALLOW_64BIT=ON -DHOTD2_GLES2=ON -DHOTD2_SDL3=ON -DHOTD2_SDL_GPU=ON
cmake --build ~/build/hotd2-sN --target play -j20
```
Scratch dir needs a profile or the port blocks on a dark first-run screen: `game` and `scenes` are found relative to the
cwd, so `ln -s ~/dl/hotd2re-1.9-data/hotd2re/{game,scenes} ~/sN-work/` and
`cp ~/tod-work/port/hotd2re_* ~/sN-work/` (settings, save, profile). (The scripts below `cd` to `$SW`.)

### Run (scripts in `tools/pi/local/session/`)

```sh
S=s5; cd ~/projects/hotd2-re-$S/tools/pi/local/session
./start_port.sh --tutorial 2       # Xephyr :38 (window title "s5 port :38") + port, ctl socket ~/s5-work/ctl.sock, SDL focus given
./start_original.sh                # Xephyr :37 (window title "s5 original :37") + Wine Todus on a private prefix copy, dismisses the D3D dialog
./status.sh                        # our pids, then everybody else's (read-only)
./stop.sh                          # stops ONLY processes tagged TOD_SESSION=s5
```
- Drive the port: `python3 -I tools/pi/ctl.py --sock ~/s5-work/ctl.sock state | shot FILE | press ... | type ...`
- Drive the original (XTEST, 0.25 s hold; short presses are ignored): `~/tod-work/xvenv/bin/python -I tools/pi/local/session/key.py :37 Return Down Down Return`
  (Arcade -> Original -> Tutorial = Down Down Return, then Return for lesson 1.) Screenshot: `import -display :37 -window root FILE`.
- Port start-up uses the CLI jump (`--tutorial N`), not menu presses; keep `--tod-front`.
- Front-end shortcuts skip the logos, intro, title and main menu: `--drill` opens the Drill selection, `--drill N` starts exercise N at once
  (its info page, Enter starts it; all exercises are unlocked for the session, nothing is saved as unlocked): 1-3 Typing Speed, 4-6 Reflex,
  7-9 Accuracy, 10-12 Special Keys, 13 Final Exam. `--config` opens Configuration Mode's menu.
  `--arcade` skips the Mode Select (Story) and opens the Chapter Select (a profile without progress goes straight into chapter 1, as in the
  normal flow); `--arcade N` (1-6) starts that chapter at once, locked or not. `--boss` opens the boss select, `--boss N` (1-10, carousel order,
  1 = Judgment, 10 = boss rush) fights that entry at once, locked or not (difficulty 0). The scratch dir's `lang` must point at the repo's `lang/`.
- Muting: Wine's sound goes through PipeWire; mute our Todus stream in `wpctl status` by its id (do not mute by name,
  other sessions have a `Todus.exe` too). Port is silent unless `--audio`.

## Session numbering and display scheme

Session `sNN` uses displays `:NN7` (original) and `:NN8` (port), worktree `~/projects/hotd2-re-sNN` on branch `tod-parity-sNN`, build `~/build/hotd2-sNN`, scratch
`~/sNN-work`, written to the git-ignored `tools/pi/local/session/env.local.sh`. The main checkout keeps **no** `env.local.sh` (without one `env.sh` falls back to the
s15 defaults); a stale one there overrides what other scripts export. After a branch is merged into `linux-port`, remove its worktree, branch, build dir and scratch dir.
Sessions s26 to s50 (Configuration Mode and its follow-ups) are listed in `config-mode/README.md` and `config-mode/SPIKES.md`.

## The no-kill rule

1. **Never** `pkill`, `killall`, `pgrep -f`+kill, `wineserver -k`, or `launch_original.sh` (it starts with
   `wineserver -k` and would kill the first session's game). `play`, `Xephyr`, `wineserver`, `Todus.exe` exist several
   times at once.
2. Every process this session starts goes through `tagged` (env `TOD_SESSION=s5`; Wine children inherit it; only the
   `tagged` wrapper sets it, so an interactive shell that sources `env.sh` is never matched). `stop.sh` kills exactly
   the processes whose `/proc/PID/environ` contains `TOD_SESSION=s5`, TERM first, KILL after 3 s.
3. Wine: a different `WINEPREFIX` means a different `wineserver`, which is why the original runs from a **copy**
   (`~/s5-work/wprefix`, `winstall`). Never point `WINEPREFIX` at another session's prefix.
4. Hand-killing something: first `readlink /proc/PID/exe`, `tr '\0' '\n' < /proc/PID/environ | grep -E 'TOD_SESSION|DISPLAY|WINEPREFIX'`,
   and check the display/prefix is yours. If it is not tagged `s5`, leave it.
5. Do not edit or rebuild in another session's worktree or build dir; do not delete their `/tmp` or `~/*-work` files
   (rm with absolute paths only).
6. Work stays on the branch `tod-parity-s5`. Merge into `linux-port` only when asked; pushing: ask first. Other
   worktrees are on other branches of the same repo, so `git worktree prune`/`remove` only for your own.

## Orientation for the parity work itself

Read `docs/TOD-PARITY-PLAN.md` ("end of session 4": Boss mode rows 14-16 next, then #6, #1, #3/#9/#11) and
`docs/tod-parity/`. Open threads from other worktrees: `-kbd` (keyboard 3D lighting, branch `tutorial-keyboard-3d`),
`-instructor` (`tutorial-instructor-zorder`); do not duplicate them.
