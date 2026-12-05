# Typing of the Dead parity plan (pi3 vs. the original)

Status: plan, 2026-11-04; status block below refreshed 2026-11-13 from the commit history, with the s57-s66 additions and the open list re-checked on 2026-11-16. Branch `linux-port`.
The older "Status ..." sections further down are **history**: their "Open" / "Next" lists are mostly done, see the table here.

## Status 2026-11-13 (state of the whole project) — read this first

`linux-port` is pushed to `dasrapboard/linux-port` (last pushed 6a63e23, 2026-11-16; 4ac7715 and the three commits before it are local); all session branches except `tod-parity-s54` (debug CAMFORCE only, deliberately unmerged) are merged into it
(the old `tod-parity-s5` branch, an older copy of the session scripts, was deleted; `codex/typing-test-build` is the maintainer's old experimental branch, deliberately not merged).
All merged session branches and the worktrees s18..s22 were deleted on 2026-11-10 (local and `dasrapboard`); only `linux-port` and `main` remain (plus the unmerged `codex/typing-test-build`).
Recipe for parallel sessions: `docs/tod-parity/PARALLEL-SESSIONS.md`.

### Goal check

| Goal (section 0) | State |
|---|---|
| 1. Arcade parity | Rows 1, 2, 3, 6-9, 11-17 of `TOD-DIFFERENCES.md` fixed (row 3, the shaded box, was the stage-light leak fixed in s16; the grade popup had the same leak, fixed in s21); row 4 (the woman's single-letter pre-prompt) fixed in s57, **row 5 (10-in-30 s) verified working in s58**, row 10 (bigger heads) closed in s59: random roll, tables match the exe. Row 6 (extra life from the crate woman) and the civilians' other items were fixed in s20; the monkey now dies after its third word. Item sequence per spot (#4/#5/#10) and the guessed item icons still uncompared |
| 2. Original menu | Title card (TYPE OR DIE, street zombies, title sounds), 3D menu drum, Mode Select / Chapter Select, Boss select, Rankings / Options / Password screens, Original mode, intro (modes 11/10), how-to-play (mode 9) and idle-loop demo (mode 5) are in (`--tod-front`, default in the `tod` target). Details: `docs/tod-parity/menu/ORIGINAL-MENU-FLOW.md`. Still open there: library backdrop polish, the original ranking list pages, real Password Entry (fully decoded, hand-off: `docs/tod-parity/password/PASSWORDS.md`) |
| 3. Dedicated TOD build | Target `tod` exists (d7b2d83), no online code. **TODO (user): remove the leftover lobby / github / Online-tab strings** now that the original menu has replaced the port's menus (section 6) |
| 6b. Languages | **Done: all 31 todi18n languages load** (`lang/*.bank` + `.lang` + glyph atlases, importer `tools/import_typing_language.py`, Options -> Language row). Notes and open items: `docs/TOD-LANGUAGES.md` |

### What happened since 2026-11-05 (by area)

- **Boss mode** (rows 14-16): select carousel with the original's 12 slots and the agent (Tod_e 0x408DD0), timer digits, BOSS MODE RESULT
  page with per-boss top-10 times (`.typing.bosstimes`), Emperor uses TOD's stage 5 scene 19. Grades persist and rise after a kill.
- **Tutorial / Training mode** (`docs/tod-parity/tutorial/README.md`): lessons **1-5** implemented. Lesson select (filmstrip, unlock rule), laptop
  scene with the instructor, key practice, Shift/Enter pages, result/retry; lesson 2 timed drills and the Final Test (zombies with letter
  tiles, RANK popups, corpses and blood pools, curtain wipe); lesson 3 customised key training; lesson 4 lecture + question + unlock
  cinematic; lesson 5 free-words training on the arcade engine. German keyboard labels (positional input). Direct start: `--tutorial N`.
  Not compared on screen: lesson 2 entries 2-4 (tables match the exe, runs complete), lesson 4 case material, lesson voices; Final Test
  gaps are listed at the end of the tutorial README.
- **Two players**: join prompt (row 1, part 1), three-line word boxes, a word belongs to whoever types its first letter, P2 pointers /
  gauge, PLEASE WAIT while a player joins in a cut scene, Options > Devices > 2 Player Keyboards setup. Tested with xdotool only, not with two real keyboards.
- **Fixes found by user review**: thrown-weapon speed from the rank table (s13), life-gauge z-fight (s15), dark word posters in the library
  (s16, full-intensity poster light), invisible library window / renumbered model ids (s14, audit in `tod-parity/MODEL-ID-AUDIT.md`),
  stage 1 monkey (three words, hands, box rules) (s17), Accuracy 1 mistyped-zombie walk-out (d0acff8).
- **Chapter 3 boat rescue (s78, 2026-11-20, local commits c917de2 / 981a0e5, not merged)**: scene stall (NPC exact-tick block), agents' scripts after a player-count branch and the boat zombies' jump list were unconverted
  by the importer; needs a patched bank (`tools/typing_bank_stage_patch.py`, `~/tod-work/bank-ext/tut-ch3fix.bank`). Notes, measurements and open items: `tod-parity/CH3-BOAT-SCENE.md`.
- **Upstream**: merged releases 1.9 - 2.1 (e15464a): Naomi graphics default, fetch the banks by hand on Linux, use `--graphics-mode pc` for parity.

- **2026-11-09/10 (s18-s22)**: record names in any script (s18), Boss select unlock levels + staff-roll entries and the timer-speed check (s19; the
  credits renderer is deliberately not ported, findings in `tod-parity/boss/STAFF-ROLL.md`), civilians' items + monkey death + `HOTD2_WARP` /
  `HOTD2_AUTOTYPE` test switches (s20), RANK popup light (s21), Drill result book leaves and record chart points, `--drill` shortcut (s22).

- **2026-11-12/13 (s51-s52, direct commits)**: Special Keys drill 1 / 3 (drill scenes 1 and 23) axe throwers follow Todus.exe 0x00448340 (typing behaviour 33):
  a throw claims the player's target slot for a hit-count countdown (0x004ABA10: 60/55/50/45/40/30 frames, 120 in scene 23), the next thrower waits for it,
  the last throw ends in the record's own behaviour (stand and hold, P byte 3 = 18) instead of walking off, the camera waits for the whole row
  (`PendingAxes` counts behaviour 33), the hold motion is read from the second parameter block (0x00446730, was NaN) and drills 1, 7 and 23 use the 75-way
  letter / number / symbol prompt mix (0x004B2353), so exercise 9 gets symbols too. **Not yet verified against the original on screen** (7c0a0e8, 733ec70,
  293e094, 2055936). Menu drum labels drawn without mipmaps, so the edge-on neighbours no longer turn into black bands (s52, 3d3b52f). Dictionary import hardened
  against hostile files (json_mini hash set + value cap, bounded problem messages, 8233305) and an unusable user dictionary is kept as `.bad` with the reason shown
  on the language strip (078a6ca).

- **2026-11-11/12 (s26-s50): Configuration Mode** (menu drum entry, `--config`): word-list editor for all languages in the Tutorial's laptop scene, JSON import / export,
  user override files, symbol picker for ja/zh/yue/wuu, run-time shaping of edited Indic/Arabic/Korean words, edited-word checks for Drill, Arcade
  (6 chapters) and Boss (10 fights) in warp mode, every language lists all 497 banks (English fallback editable, translation percentages), per-language
  editor keyboard, native Delete/Reset keys, Home/End/Page keys, keycap icons, fit fixes, Pi (pi3) and Windows 10 (MSVC x86) verification, white-speck fix for the Pi.
  Overview and test list: `docs/tod-parity/config-mode/README.md`; log: `SPIKES.md`.

- **Arcade chapter 4 boss chase (s62, 2026-11-15):** the chainsaw boss stood pinned at x=230 (the phase-0 cage wall) while the strength camera
  carried the player away. Ported from `Todus.exe`, not guessed: `tools/bossdiff.py` pairs the boss functions of both executables; Todus's task
  (0x48C380) has no `Relocate` (HOTD2 0x4928D0), no `WallThreshold` (0x492350) and no arena-wall block (the four `Wall` calls at 0x491A56..0x491AED),
  only `WallClear` (0x48CB20). In TOD mode (`typingReferenceActive`) the port now skips those three. The original's flags agree (0x40 stays set
  all fight). Boss state/phase/flag sequence now matches a measured run of the original. Full pairing + remaining diffs: `tod-parity/BOSS4-DIFF.md`.

- **2026-11-15/16 (s57-s66, drill tooling)**: s63 Drill result weakness caps in the language's own letters + placeholder banks for 15 glyph languages
  (`tools/make_placeholder_banks.py`, plan item 2 partly done); TOD build ignores the mouse and hides the system cursor (c4e0b96); s66 Arcade result report /
  ranking book leaves riffle like the Drill's (`typing_book_leaves.h`, 6a63e23; opening of the report and closing of the ranking book not compared with the
  original); Special Keys 1 axe loop is stopped when a drill ends (badd472); `ctl.py autotype --human`; drill driver `tools/pi/drill_session.py` /
  `drill_chain.py` (OCR of the grade table, stop rules, unlock chain from a clean save). **Segfault hunt**: the user's crash on pi3 (Speed 3 after SK1-3,
  Reflex 1-3, Speed 1-2) did not reproduce in an overnight loop of 188 Speed 3 drills (no core file); cause unknown, keep `ulimit -c unlimited` in `run.sh`.

### Open, in this order

1. Arcade rows 4, 5, 10 are closed (s57, s58, s59); what remains is the per-spot item comparison. Chapter 4 boss: two unreachable phases (`BOSS4-DIFF.md`). The st4 truck modes were finished in s61 and actor 0x48F050 never spawns in TOD (s67), both closed in `CAMERA-IDS.md`. Pickup cards/icons now read from Todus.exe (s67, `TOD-DIFFERENCES.md`); the Gold Frog's +400pts card text matches the exe (the pickup awards 0, table 0x5B5EC0). Boss mode re-run for the camera fixes in s67: all ten bosses reach the report (chapter 4 boss with human typing, see `CAMERA-IDS.md`).
   **New: reproduce / explain the Pi segfault in Drill** (see the s66 block above) and re-run the whole-drill chain on pi3 with the current build.
2. **Drill / quiz / result screens for the glyph languages** (s63: weakness caps and placeholder banks done; HOME/NUMBER/SYMBOL/ZERO_KEYS prompts still English) and the English built-ins (SYMBOL_KEYS / NUMBER_KEYS / HOME_KEYS); packaging of
   `lang/` (~16 MB); bank gaps (ZE01L199, ZE07* dropped for German). Non-Latin record names are done (s18, `TOD-LANGUAGES.md`); the Drill result book opening/closing and record chart were matched to the original in s22.
3. Model-id audit leftovers: fountain, "Need to hurry." first frames, ~40 unreviewed single-model skips beyond chapters 1-3.
4. Menu: original ranking list pages, Password Entry, library backdrop; Boss select STAFF ROLL entries (Return only plays the 'no' sound, needs the credits renderer); remove the online leftovers in the `tod` build (mostly done in s55, see section 6; the `game` library texts remain).
5. Tutorial polish: Final Test differences (fall-in motion, wave wipes, overlapping popups), case material in lesson 4, voices.
6. Real-hardware checks: pi3 run of the whole first scene with the current build (acceptance of section 0.4 was met on 2026-11-04, not repeated since),
   two real keyboards, real Arabic / Cyrillic layouts (only xdotool was used).
7. ~~A configurator (user, 2026-11-09)~~ done as Configuration Mode (own design, not the Tenome EX mod's approach); its open items are listed in `tod-parity/config-mode/README.md`.
8. ~~Special Keys drills: mistyped zombie walk-off~~ fixed (confirmed by the user 2026-11-13; earlier scene-11-only fix 1fcae04, thrower pacing / target-slot / hold fixes 7c0a0e8..2055936).
   Side-by-side check of drill scenes 1, 7, 23 and exercise 9 symbols against the original is no longer tracked as open.
9. Configuration Mode leftovers (full list in `tod-parity/config-mode/README.md`, "Open"): next-key highlight, AltGr levels, icons for Esc / D / R, strip percentage only for the
   chosen language, Pi 1 never run, real keyboards / IME / Arcade+Boss on Windows and Pi not driven, zh Emperor survey box overflow, native-speaker checks of
   the hand-written pools and the Delete / Reset words.
10. ~~Menu drum: heavier glyph outline on the labels (s52 open item)~~ fixed (confirmed by the user 2026-11-13; mip bands were 3d3b52f).

Not touched since 2026-11-10 (as of 2026-11-16; rows 4 / 5 / 10 were closed since): the per-spot item comparison, the model-id audit leftovers (s61 left the model-id class skips at fn 467E50 etc.),
the ranking pages / Password Entry / library backdrop, the credits renderer, the Final Test and lesson 4 differences, the online leftovers in the `tod` build
(s55 removed the strings from the `tod` binary; only the shared `game` library texts remain, unreachable), and the real-hardware checks.

Working rules that still apply: nested Xephyr displays, never xdotool focus stealing on the user's session, `rm` with absolute paths only,
`pkill -x`, ask before pushing (the user has said "commit + push directly" for the tutorial work, 2026-11-06).

## Status 2026-11-05 (session 5, original menu) — read this first

Title screen and menu carousel of the original are in the port (`--tod-front`, default in the `tod` target): see "Implemented in the
port" in `docs/tod-parity/menu/ORIGINAL-MENU-FLOW.md` (commit 7471668, local). Open: intro, attract / how-to-play and the demo bot
(need TOD's lesson / adv event tables imported, section "Not done yet" there), the original select screens, and the Night Shift look of
Drill / Rankings / Options.

## Status 2026-11-05 (end of session 4)

Setup is unchanged from session 3 (nested Xephyr displays: original on `:7`, port on `:8`, everything under `~/tod-work`; never
use xdotool / focus stealing; `pkill -x play`, never `pkill -f`). **User rule: only run `rm`/`rm -rf` with absolute paths.**
Everything up to c34d849 is **pushed** to `dasrapboard/linux-port` (2026-11-05). Ask before pushing new work.

New tooling this session:
- **Chapter 4 boss, remaining diffs (s63, 2026-11-15):** `St4` walked with the wrong motion (TOD numbers 0x6B..0x7C two higher: Todus 0x6D = port 0x6B), the typed-hit flinch always chose state 20 (0x14/0x15 by the feet), the head model never followed the damage, the death spot was set at tick 0x46 instead of the state's start, state 6 / 17 / 20 differences. All measured against the original (Arcade + Boss mode, warp 8) and ported; findings, the measurements and what is unreachable (phase 0x11 / path 0xDC) in `docs/tod-parity/BOSS4-DIFF.md`.
- `tools/pi/local/launch_original.sh` starts the original on `:7`, clicks away the game's own D3D device dialog
  ("... Software Emulation will be used", hard-coded in `Todus.exe`, no setting removes it; `dismiss_dialog.py` finds it by its blue
  title bar and clicks Yes with XTEST) and mutes it. Use it instead of the old 20 s sleep + Return.
- `tools/pi/local_arcade_capture.py --start` used to leave the 10 s Chapter Select unanswered: `in_play()` counted the Chapter
  Select's white paper banner as the in-play text. Fixed (box right of the banner). New `--fast-from SECONDS` = a screenshot every
  0.5 s from then on (`f<tenths>.png`).
- `play game --renderer gles2 --width 640 --height 480 --typing --boss` starts **Boss mode** (game type 3, boss select scene 0x10)
  in the port; Return = START. The port's typing home menu has no Boss mode entry yet (belongs to the original-menu work, section 5).
  Original Boss mode: main menu, 5th entry below Arcade, Return, Return on Judgment.
- Scratch tools in `~/tod-work/scan`: `dump_range` (sprites by id range -> PPM), `dump_sprites`; all sprites dumped to `scan/rng5`.

Done and committed (rows in `TOD-DIFFERENCES.md`):
- **#12** life icons + health/PERFECT bars hidden while `canShoot == 0` (`world_typing_hud.cpp`). Only the first cut scene was checked.
- **#7** Zeal's counter: stencil digit `tod_time` sprites 2974..2983 (32x64) drawn x1.55 at (320,182) during the 180-frame wait
  before every flight (`BossBeh2` sub 7: 3,2,1, one per second, fading within its second) and a fading 0 at take-off (sub 3). Glyph, size
  and sequence match; the fade curve and the 0 were NOT measured against the original frame by frame.
- **#8** no word box for Zeal until its first flight (`BossState::zealFlown`, `TypingBoss1`); before, the knight's last word handed
  the same boss actor to behaviour 2 and a half-typed box stayed up while the knight fell. Checked in Boss mode only.
- First pickup at the arch scene (original): Meat 3, Pendant 4 of 9 usable runs; with the earlier 5 runs the first pickup is random
  (Meat / Tranquilizer / Pendant). Port: item 19 in one run. The #4/#5/#10 item rows still need the per-spot item sequence compared.

Open, in this order:
1. **#15** Boss mode timer: original draws a white outlined timer `0m09s53` at the bottom centre, the port only the "M" / "S" labels.
2. **#16** Boss mode end: original "BOSS MODE RESULT" book page (ranking, `0m54s01`, name entry, top-10 times); the port shows the
   HOTD2 result report with "GAME OVER / No Clear" after a boss kill.
3. **#14** Boss mode select: original has the agent character, bubble "You can fight any boss in this mode. How quickly can you
   defeat them?", no LEVEL row; the port shows the HOTD2 select. Only Judgment was played in both; other bosses untested.
4. Rows #6 extra life, #1 join prompt, #3/#9/#11 and the guessed item icons (side-by-side captures with the driver).
5. Original menu, dedicated build, languages (sections 5-6b).

Recipes: original Boss mode run = `launch_original.sh`, then main menu Down x5 + Return + Return (keys via `tools/pi/xkeys.py`,
hold 0.1 s), then `local_arcade_capture.py OUT 150 --start --fast-from 0`. Port Boss mode run = start with `--typing --boss`, give it
focus (`tools/pi/local/focus.py :8`), `ctl.py press enter 3`, then `autotype` or a polling script (prompts + `shot` every 0.5 s).
Debugging trick that found #8: print `Describe()` results per cached target (serial, hp, behaviour, sub, token) with an env var.

## Status 2026-11-05 (end of session 3) — read this first

**Where the work happens now: the laptop, not refbox/pi3** (both were unreachable, "No route to host"). Both games run locally
on *nested X displays* (Xephyr) so the user's keyboard and focus are never touched; do NOT use xdotool / `windowactivate`
(the user objected to both). Details and uninstall steps: `tools/pi/local/README-local-setup.md` (copy of `~/tod-work/README-UNINSTALL.md`).

| What | Where |
|---|---|
| Original under portable Wine 11.20 (no apt) | `~/tod-work/{wine,prefix,install,cd}`; display `:7` (Xephyr 1024x768 `-glamor`), start Xephyr from a shell whose own `DISPLAY` is the host one |
| Port (x86, GLES2) | `~/build/hotd2-linux-full/src/port/play game --renderer gles2 --width 640 --height 480 --typing`, cwd `~/tod-work/port` (symlinks to `~/dl/hotd2re-1.9-data/hotd2re/game` and `scenes`), display `:8`, `HOTD2_CTL=$PWD/hotd2.ctl`; rebuild with `cmake --build ~/build/hotd2-linux-full --target play -j20` |
| Keys into a nested display | `tools/pi/xkeys.py :7 Return` via the venv `~/tod-work/xvenv` (python-xlib, XTEST); the port needs X focus first: `tools/pi/local/focus.py :8` |
| Original driver | `~/tod-work/xvenv/bin/python -I tools/pi/local_arcade_capture.py OUT SECS [--start] [--stop-after-pickup]` (reads word boxes from `/proc/PID/mem` through todi18n's `curword.Game`, types one character per loop, auto-presses Return on the skip hint, `--start` presses Return until the in-play "PRESS ENTER KEY / CREDIT(S)" text shows) |
| Audio | muted: Wine audio driver set to none; `wpctl set-mute` for a running stream |
| Sprite finder | `tools/pi/local/dump_sprites.cpp` (see `TOD-DIFFERENCES.md`, "Finding original sprites") |
| First-pickup experiment | `tools/pi/local/first_pickup_runs.sh N` -> `~/tod-work/firstK/` |

Gotchas learned this session: `pkill -f` / `pgrep -f` with a pattern that also occurs in your own command line kills your shell
(exit 144), use `pkill -x play`; a bot that types a pickup letter while a word is locked causes a MISS (the driver now finishes
the locked word and tolerates it vanishing for a frame); `!` etc. need Shift, `xkeys.py` looks the shift state up in the keymap.

Done this session: cut-scene skipping like the original (commit 6186395: Enter skips, original sprite 0x20F as the hint,
typed "skip" removed, tests updated); differences 12 (HUD bars hidden in cut scenes) and 13 (skipping) written down.
Finding: the first pickup at the arch scene in the original is Meat or Tranquilizer (3:2 in 5 runs), not always Meat.

**Next, in this order:**
1. Row 12: hide the health bar, PERFECT bar and 1P life icons while a cut scene plays (`world_typing_hud.cpp`, the same
   `CanTypeCutsceneSkip()`-style condition; check the bottom-right "PRESS ENTER KEY" stays). Find the bar sprites with the
   sprite finder if their look also differs.
2. Pickup item: read `state.item` in the port at the arch pickup (autotype `--stop-when "s['pickup']>0"`, the first attempt
   stopped on a timeout before any pickup), compare with the original's 3:2 Meat/Tranquilizer; run ~10 more original runs for the split.
3. Boss rows #7 (countdown before the bat flies) and #8 (no word box after the big boss dies); #6 extra life; #1 join prompt.
4. Open rows #3/#9/#11 and the guessed item icons need side-by-side captures: use `local_arcade_capture.py` on the original.
5. Then the original TOD menu, the dedicated build, languages (sections 5-6b below).
Unpushed work before this session: none; this session's commits are pushed (see `git log`).

## Status 2026-11-05 (end of session 2) — (previous)

Done: `state` has stage/section/pickup/item/resShown/chapter; `autotype` has --log/--shots/--stop-after-sections/--shot-every and
takes screenshots on a pickup trigger; first scene and whole chapter 1 run unattended on pi3 (result screen = `resShown`);
refbox comparison done for the six reported differences plus ten more (all in `TOD-DIFFERENCES.md`, 11 rows); dictionary compared
(port = UK edition, refbox = US); fixes: **#2** (extra 4th box: enemies without a word post get no box) and the **item
pickup card** with turning 3D icon (commits 3b37592, 2e33b64, last pushed commit still b9720e9: nothing was pushed).
Open rows: #1 join prompt, #3 shaded box (zombie after "How could anyone do this?"), #4/#5/#10 compare the item sequence
per spot, #6 extra life, #7 boss countdown, #8 no box after the big boss, #9 PERFECT bar flicker, #11 door texture (after
"James, take this"); results screen lacks Life Bonus + NAME ENTRY card; guessed item icons (see the table at the end of
`TOD-DIFFERENCES.md`); `state.tick` always 0 (wrong field).
Procedures: refbox start = menu Return, then Return after each of the two select screens (they must have appeared; 3 s
apart works), then `tools/pi/refbox_arcade_capture.py` (copy to `~/tod-work/` on refbox, runs next to curword/vkbd; ini
language=en for English words, restore `de` afterwards). pi3: restart `play`, wait for `hotd2.ctl`, then
`python3 ctl.py autotype --cps 12 --stop-when "s['resShown']" --log X.jsonl --shots DIR`.
Decisions: language choice with all todi18n languages comes after the original menu (section 6b); English base = US
dictionary.

## 0. Goal

1. Bring the native TOD (Typing of the Dead) behaviour of this port to parity with the original game, starting with
   **Arcade mode**.
2. Give the TOD part the **original's menu** (title, mode select Network / Arcade / Original / Tutorial / Drill / Boss /
   Rankings / Options / Password), not the port's night-shift menu.
3. Offer a **dedicated TOD build** without House of the Dead 2 and without the HOTD2 menu.
4. Acceptance for the tooling stage: an unattended run that **types through the whole first scene of Arcade mode on
   pi3** (Raspberry Pi 3 B+, aarch64, monitor + keyboard + headphones attached).

Order: tooling (done, section 1) -> first-scene run and state completeness (2) -> comparison with the original on refbox
(3) -> fixes, Arcade first (4) -> original menu (5) -> dedicated build (6).

## 1. Done: test control socket and `ctl.py`

Commit 7804429. `play` listens on a Unix socket when `HOTD2_CTL=<path>` is set (POSIX only, windowed runs only;
`src/port/tools/ctl_server.h`, handler in `tools/play.cpp` just before the main loop). One request line, one reply line:

| Request | Effect |
|---|---|
| `state` | JSON: `frame`, `mode` (game mode), `sub`, `paused`, `nsPage`, `typing`, `report`, `drill`, `results`, `prompts[]` (`text`, `progress`, `selected`, `boss`, `waiting`, `x`, `y`), `stats`, `question`, `shot` |
| `type TEXT` | appends to the player-1 typing queue (the queue real key presses fill) |
| `press NAME [frames]` | menu key (up down left right enter escape space backspace) held for a few frames via the `keyScript` path |
| `shot PATH` | the next presented frame as shown on screen is written as PNG (GLES2 backend only: `RequestFrameCapture` / `TakeFrameCapture` in `GpuDevice`) |

Client: `tools/pi/ctl.py` (stdlib Python, runs on the machine that runs the game): `state`, `press`, `type`, `shot`,
`autotype [--cps N] [--seconds S] [--stop-when EXPR]` (types the selected prompt, else the first one that is not
waiting; skips the spaces the game skips by itself).

Deploy and run recipe (details in `tools/pi/README.md`, `docs/RASPBERRY-PI-1-PORT.md`):

```
# laptop: cross build (never compile on a Pi), strip, copy
cmake --build ~/build/hotd2-pi3 --target play -j20
~/dl/bootlin-aarch64-2026.08/x/bin/aarch64-buildroot-linux-gnu-strip -o /tmp/play-pi3 ~/build/hotd2-pi3/src/port/play
scp /tmp/play-pi3 pi3:h2bench/play; scp tools/pi/ctl.py pi3:h2bench/
# pi3: detached, uses the monitor
cd ~/h2bench && HOTD2_CTL=$PWD/hotd2.ctl HOTD2_LOBBY=127.0.0.1:9 setsid nohup ./play game --audio \
  --renderer gles2 --width 640 --height 480 --typing > play.log 2>&1 < /dev/null &
python3 ctl.py state | python3 ctl.py shot /tmp/s.png     # then scp the PNG back and look at it
```

Gotchas learned: `--audio` is mandatory for sound; `hotd2re_settings.ini` must say `render=1` (the default 2 renders
1280x960 internally); only one `play` can hold the display (a second one fails with "No available video device");
`SDL_VIDEODRIVER=offscreen` runs a second instance for audio/perf checks without the monitor.

Verified 2026-11-04: `autotype --cps 8` completed 9 words / 24 characters with 0 errors and the game advanced from the
street into the next area.

## 2. Next: first-scene run and complete state

- `--typing` currently starts directly in stage 1 of the HOTD2 port with typing on. Confirm that this is what TOD
  Arcade mode shows (gameType 0 = arcade in `WorldConfig`), and find how the original TOD front end reaches it.
- Add the **stage / chapter / scene (section) index** to `state` (candidates: the HUD `titleChapter`, the event-section
  tables in `world.cpp`; grep `section` / `chapter` in `src/game`). Without it "first scene finished" cannot be detected.
- A scene-change condition for `autotype --stop-when`, then one clean scripted run: start, wait for the first prompt,
  type until the scene index changes, stop. Record: frame numbers, prompts typed, errors, lives lost, screenshots at the
  start / middle / end. Typing speed: start at 8 cps; lives were lost once when the first prompts waited too long, so
  the script should begin typing as soon as a prompt exists.
- Keep `press` for menus; it reuses `keyScript`, so it only acts when the loop reads `g_keys` (windowed runs).

## 3. Compare with the original on refbox

refbox (`ssh refbox`, usually reachable; if the name is flaky use the IPv6 workaround in the todi18n notes) runs the original
TOD under Wine, with the tooling in the todi18n repo (`wine/todgo.py`, `curword.py`, `vkbd.py`, `key.sh`;
`~/tod-work/todi18n/` is a stale rsync copy, `~/tod-work/install` the working game). Plan:

1. Choose reference moments in Arcade scene 1 (first prompt visible, mid-scene, scene end, results screen).
2. On refbox: drive with `todgo.py` / `curword.py --all`-style typing, capture screenshots (`import -window`, never without a
   window id) and the sequence of words (curword reads the slots at 0x8364e4).
3. On pi3: same moments through `ctl.py` (`state` + `shot`).
4. Write the differences into `docs/TOD-DIFFERENCES.md` (screenshot pairs, word lists, HUD, sounds, pacing, score,
   ranks, results screen). Mute the original through the ini first (menusound..music = 0) when only pictures are needed.
5. User rules from the todi18n work that apply here: tell the user before scripted navigation starts a game mode (they
   watch the screen); restart the game without asking; never type blind into the user's own Windows desktop.

## 4. Fix the differences (Arcade first)

Work down the difference list in order of visibility; each fix gets a before/after pair from `ctl.py shot` and, where
logic is involved, a check against the original's word sequence. Do not touch the Vulkan / Windows paths without
building them (only GLES2 and the Linux build are exercised on pi3).

## 5. Original TOD menu

**Status 2026-11-09: implemented** (see the status block at the top and `docs/tod-parity/menu/ORIGINAL-MENU-FLOW.md`); the text below is the original plan.

The port's front end for typing is the night-shift menu (`world_nightshift.cpp`, `play/night_shift_menu.cpp`,
`kModernEntry` in `world_front.cpp`). The original menu is the game's own mode select (`menuCursor`: 0 arcade, 1
original, 2 training, 3 boss, 4 ranking ...; labels `tex\hod2title00..11`). Questions to settle first: which of the
original's front-end screens the port already reproduces for HOTD2 (`notes/agents/frontend.md`), and what has to be
different for TOD (entries, background, music, sounds). Reference: refbox's screenshots and recordings of the original menu.

## 6. Dedicated TOD build

**Confirmed requirement (user, 2026-11-05):** a dedicated build for TOD, in addition to the parity fixes.

**Decisions (user, 2026-11-05):**
- A **separate executable / CMake target** for TOD (not a runtime profile of `play`).
- **Everything online that the port added is removed from the TOD build** (user, 2026-11-05, clarified: the *original's*
  own name entry stays exactly as it is; what goes is the "crap" the port added around it). In scope:
  - the start-up **username prompt** (`tools/play.cpp` ~1990 / ~2084, `play/username_prompt.{h,cpp}`) and the
    **run-name prompt** for score publishing (`play/run_name_prompt.{h,cpp}`);
  - **score submission and shared leaderboards** (`play/score_submission_queue.*`, `play/local_leaderboard.*` where it
    is only a front for the shared table, `net/leaderboard.cpp`, the H2RK uploads, `SetPortTypingLeaderboard` /
    `SetPortSharedLeaderboard`, the pending-scores file);
  - the **lobby / netplay / home-lobby** code (`net/netplay.cpp`, `HOTD2_LOBBY`, `--host` / `--join`, the in-game lobby
    page, desync handling) and the **update check** (`play/update_prompt.*`, `src/port/update`);
  - the port's own **Online options tab** and "Network" leftovers in the port menus.
  Keep: the original's name entry (high score / drill name) and its local rankings. The original TOD menu's own "Network" entry
  **stays** (user, 2026-11-05), as an inert item: it must not open any lobby or contact a server in the TOD build.
  Method: compile-time exclusion in the TOD target (the sources simply are not linked), so nothing can phone home.

**Status 2026-11-05:** target `tod` exists (root `CMakeLists.txt` end + `src/port/CMakeLists.txt`): same `play.cpp` with
`HOTD2_TOD_BUILD`, linked against `port_play_tod` + inert stubs (`src/port/tod/net_stub.cpp`, `update_stub.cpp`) instead of
`port_net` / `port_update`; the username / update prompts and score queue are inert headers (`src/port/tod/shadow`); lobby
pages, lobby server address, update check, data download and score upload are `#ifndef HOTD2_TOD_BUILD` in `play.cpp`.
Still present as strings (they live in shared libs / the port's own menus and go with the menu work, section 5): the world's
Network/lobby texts in `game`, the pause menu's "Return to Lobby", the `lobby=` settings key, `OpenReleasePage` in
`platform_sdl.cpp`. **TODO (user, 2026-11-05): remove these leftovers once the original TOD menu replaces the port's menus.**

**Update 2026-11-13 (s55):** the `tod` binary no longer carries the netplay messages / `netplay` code (`netplay` is an inert
`NoNetplay` in the TOD build, the `--host/--join/--code/--peer/--lobby/--port` options are `#ifndef HOTD2_TOD_BUILD`), the release URL
(`Platform::OpenReleasePage` moved to `platform/platform_release.cpp`, linked into `play` only), nor the pause menu's lobby wording and
`lobby=` key (`port_play_tod` now defines `HOTD2_TOD_BUILD`). Checked with `strings tod`. **Still in the binary** because they live in
the shared `game` library: Night Shift menu texts (ONLINE / ONLINE LEADERBOARD / ONLINE LOBBIES), mode 15's original "MULTIPLAYER LOBBY"
screen with its port hooks, `NetworkDesync` HUD text, `LOBBY SERVICE UNAVAILABLE`. All unreachable at run time; removing them needs a
second `game` library variant (or a runtime-free split), which is a bigger job.

## 6b. Languages (user, 2026-11-05)

End goal: the TOD build lets the user **choose the language in-game, supporting all the languages of the patched
original** (todi18n: de tr ar ru fr es zh ja hi bn pa vi yue ar-dialects mr wuu te ko ta ur fa ha jv ka yo pt pt-BR es-MX ro ...).
Prerequisite is the **original menu** (section 5), which hosts the Options -> Language row, so the order is: Arcade fixes ->
original menu -> language support. English base = the **US edition's dictionary** (what refbox runs; the port's current
data is the UK edition, see `TOD-DIFFERENCES.md` "Dictionary"), so the importer has to be pointed at the US `word/`
files and the bank numbering checked. Per-language fonts/glyph cells, word pools and input rules come from the todi18n
repo (`lang/*.toml`, `dict/*`), which is the format reference.

## 7. Open questions for the user

- ~~Which Arcade moments matter most?~~ Answered 2026-11-05: see `TOD-DIFFERENCES.md` (two-player prompt, box count, box
  colour, single-letter specials, the 10-in-30-seconds part, the extra-life rescue).
- ~~Dedicated build: separate executable?~~ Answered: separate target (section 6).
- pi3 power supply: `get_throttled` showed under-voltage with monitor + keyboard attached; a better PSU makes the
  performance numbers trustworthy.
