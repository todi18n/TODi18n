# Importer layout vs. the RIP `Tod_e.exe` (2026-11-05)

`tools/import_typing_reference.py` (and `typing_actor_schemas.py`, `typing_model_bindings.py`, `typing_name_font.py`) hardcode
table addresses of the exe the bank was built from. The English RIP (`The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/Tod_e.exe`,
PE timestamp 0x3A1CF9B4, 23 Nov 2000, also the build the TOTD_Launcher repo targets) has the **same content** (file, sprite and
texture ids, event files, resource names all agree with the bank) but a different layout: every table is moved, by a delta that
grows with the address and is constant inside a cluster. Code addresses (e.g. the palette rules at 0x492B..) differ as well.

Ground truth for checks: the existing `typing_reference.bank` (`tools/layout-probe/bankparse.py` parses it completely).
Probe scripts: `tools/layout-probe/*.py` (scratch, need `/tmp/scripts/pe.py` = copy of `pe.py`; paths are hardcoded).

## Verified deltas (rip address = importer constant + delta)

| importer constant | what | delta | check |
|---|---|---|---|
| 0x4EFB78 / 0x4F0108 / 0x4F09A0 / 0x4F0A68 | pol / tex / motion / camera name tables | +0x3058 | scr_title = tex file 428 |
| 0x4DACA0 | camera count table (i16) | +0x3004 | 22 of 23 bank cameras |
| 0x508F20 | pol model count table (i16) | +0x4E2C | all 65 prepared pol files |
| 0x587B60 | texture count table (i16) | +0x4E14 | 254 of 256 prepared texture files |
| 0x5872C8 | texture descriptor pointer table | +0x4E18 | 254 of 256 (first 12 bytes of each descriptor) |
| 0x5BC050 / 0x5BFE20 | sprite file / texture-id tables | +0x5208 | 3956 of 3956 sprites vs the bank |
| 0x593FD8 .. 0x59BC70 | dialogue blobs (choices, dialogue, records, segments) | +0x5360 | byte-identical to the bank's blobs |
| 0x5927C8 | reward 12-byte records | +0x5368 | byte-identical (items 1, 4) |

More verified deltas (session 5, later):

| importer constant | what | delta | check |
|---|---|---|---|
| 0x4DBCF8 | subtitle glyph map | +0x2FFC | 15 of 16 chunks equal (one differs) |
| 0x4E4888 | wound model tables per kind | +0x3010 | 64 of 64 kinds vs Hod2 |
| 0x4F13C4 / 0x4F13CC | outline dx / dy | dx 0x4F441C, dy 0x4F4414 (order swapped!) | values (-1,-1,-1,0,0,1,1,1) / (-1,0,1,-1,1,-1,0,1) |
| 0x4FE298 | skeleton root pointers | +0x4ED8 | 86 of 86 vs Hod2 |
| 0x4FE590 | skeleton rotation-slot counts | +0x4ED4 | 86 of 86 |
| 0x555E58 | attachment blocks | +0x4E38 | 86 of 86 |
| 0x5B48E0 | palette descriptors | +0x51A0 | 59 of 59 palettes byte-equal to the bank |
| 0x5E45B0 | stage route pointer table | +0x5308 | 4 of 4 pointers equal the bank's route blobs |
| 0x5CA658 / 0x5C3DB8 | SE / voice tables (names are UPPERCASE with backslashes here) | +0x5200 | record 0 of both |
| 0x5C3CC0 | BGM pointer table | +0x51FC | entry 0 = ST2_AR |
| 0x5C3D68 | alternate BGM table | +0x5200 | |
| 0x5CE9C8 / 0x5CEA80 | loop / off sound id lists | +0x5208 | first ids equal the bank's loop flags |

**The bank was NOT built from this exe.** The 67 civilian programs (importer block 0x50E400..0x512F30, root table 0x512F30) have
different internal offsets in the bank than in the rip (and than in Todus.exe): no table in either exe has the bank's root offsets.
Static tables (sprites, dialogue, palettes, names) agree, scripts do not, so the importer's exe is another build - most likely the
patched July 2001 `Tod_e.exe` (the ContinualDissapointment patch repo says it tested the "US PC release, Tod_e.exe, dated
2001-07-23"). Test for the right file: the texture-name pointer table must hold `scr_title.bin` at 0x4F0108 + 428*4 = 0x4F07B8.

Located but not yet mapped to an importer constant: model id list pointer table (rip 0x50D574, index 0 is null), stage route
pointer table (pointers to the route blobs at 0x5E92B8.. ; table cell for mode 0 at 0x5E98B8), palette descriptors (12-byte
records, one pointing to palette 0 at 0x518A30, first at 0x5B9A84-ish).

## Not found / open
- 0x4DBCF8 subtitle glyph map: the bank's 256 bytes do not occur in the rip.
- 0x500C40 motion count table: not found as an i16 array indexed like the importer (maybe a different shape here).
- everything else in the importer's list (skeletons 0x4FE298.., motion ticks 0x4FE640, actor schemas 0x50E400..0x512F30,
  0x5142E8, 0x555E58, 0x592xxx/0x593158 tables, 0x5AFDD8, 0x5B3E1C.., 0x5B48E0, 0x5C3xxx/0x5CAxxx sound tables, 0x5E45B0) and the
  code-address palette rules (rip code at 0x492B20 is an unrelated function).
Method that works: bracket an unknown table between its neighbours' deltas (monotone, small steps), then validate candidates
against data the bank copied verbatim or derived from the table.

## Incremental importer (2026-11-05): `tools/import_typing_events.py`

Instead of re-deriving the whole bank from an exe the bank was not built from, `import_typing_events.py BANK SOURCE NATIVE OUT`
reads the shipped bank (`tools/typing_bank_io.py`, round-trips byte for byte), takes the model / motion maps and the extra
files from it, the name tables, route table and camera poses from the install's `Tod_e.exe` (`tools/typing_layouts.py` holds the
verified deltas, keyed by PE timestamp) and converts further event files with the importer's own conversion code. Run with the
venv python that has `pefile` (`~/tod-work/xvenv/bin/python -I`), source = a directory with `Tod_e.exe`, `evt/`, `coli/` (symlinks
are fine; `/tmp/imp/src`, `/tmp/imp/native` were used). Result of the first run: `~/tod-work/bank-ext/typing_reference.ext.bank`
(+38 KB, stages 6 tutorial, 8 lessons, 10 intro, 11 intro 2) and `report.json`; the game plays the unchanged arcade scene from it.

Findings of the first run:
- Op **0x69** (`typing_lesson`, Tod_e 0x420BD0) is 8 bytes when its first operand is non-zero (sets the current lesson id, global
  0xA39680) and 12 bytes when it is zero (second word = sub-command: 0 unload lesson sprites 0x1B7 / 0x1BF, 1 start the lesson
  task and load them, 2 set 0xA3966C, 3 toggle 0xA39580). With that every script of tra / les / adv / adv2 decodes.
- Not implemented in the runner: 0x69, 0x6A (wait_lesson), 0x72 (lesson_objects, a -1 terminated list; 142 uses) and 0x74
  (wait_result; 124 uses). Lessons use no other new op. adv / adv2 use only ordinary ops.
- New actor records: **0x6F** (7 in `lesevtbl`, the lesson object; params e.g. `[-1, 77, 31, 1, 28, 0, 20, 0, 21, 0, 48, 16]`) and 0x63;
  `traevtbl` uses 0x2B, 0x31, 0x40, 0x44, 0x53, 0x61 besides the usual ones; one civilian script index 67 beyond the 67 builtin ones.
- Missing resources: motion file 49 (`lesevtbl`), camera preset pose 0 differs from HOD2's (7 uses).

## Resolved (2026-11-05, evening): the right `Tod_e.exe`

`The-Typing-of-the-Dead_Fix_Win_EN/Update Fix/Tod_e.exe` (2,027,520 bytes, PE timestamp 0x3B5B8887 = 2001-07-23, the patched English release)
has exactly the layout the importer was written for: `scr_title.bin` at 0x4F07B8, sprite tables 3956/3956 and civilian roots 67/67 against the shipped
bank. With the data of the English RIP (`evt/ coli/ cam/ mot/ pol/ tex/ word/`, plus its `sound/` unpacked from `myth.pak` with `mythxpak.exe` into
`~/tod-work/en-sound/sound`) `tools/import_typing_reference.py` runs unchanged and reproduces **every section of the shipped bank except the audio
aliasing** (the HOD2 sound directory of the port is not the original one, so fewer payloads match; keep the shipped audio sections: splice with
`typing_bank_io`). New switch `--extra-stages MODES` imports further event programs: 11 (intro, adv2evtbl) converts without any issue; 6 (tutorial /
training), 8 (lessons) and 10 (story 1) still report unconverted actor records (0x6F lesson object, 0x50, civilian script 67) and the runtime lacks
ops 0x69 / 0x6A / 0x72 / 0x74. The earlier incremental importer (`import_typing_events.py`) is kept for use without the exe.
Scratch dirs: `/tmp/imp/src2` (symlinks: RIP data + the Update Fix exe + tex fix), `/tmp/imp/native` (HOD2 game dir with `Sound` symlink).
Bank with the intro stage: `~/tod-work/bank-ext/typing_reference.intro.bank`.

## Importer inputs from the US ISO instead of the RIP (2026-11-05, night)

The full importer also runs from the **retail ISO** (`The-Typing-of-the-Dead_Win_EN_ISO-Version/Typing of the Dead.iso`, "The Typing of The Dead US",
InstallShield) plus the `Update Fix` exe, without the RIP's password-protected zip. Exit state: no unresolved conversions, bank 89.5 MB,
`sound_ids` 1138, `additional_sound_payloads` 335. (Not yet compared with the shipped bank or loaded in the game.)

1. Copy the ISO to refbox (`~/tod-en-iso/tod.iso`), `7z x` it, then `unshield -d cab x iso/DATA1.CAB` (refbox has `unshield`; no need to run the installer).
   Assemble the install: `cp -r cab/Data_Files/* cab/Program_Files/* cab/Sound_Files/* game/` -> `cam coli evt mot pol tex word sound Todus.exe`,
   1313 sound files under `sound/` (uppercase subfolders `SE/STAGE1_SE`, `voice`, `bgm`). Patched copy `game-patched` = + `Tod_e.exe` and `tex/scr_etc003.bin`
   from `Update Fix` (the .bin is byte-identical to the ISO's; `Tod_e.exe` 2,027,520 B vs `Todus.exe` 2,035,712 B). Laptop copy: `~/tod-en-patched`.
2. Source dir for the importer = symlinks to the install's dirs, but `Sound` must be a real directory named **`Sound`** (the importer reads `source/"Sound"`;
   names are lowercased internally, so the uppercase subfolders are fine). Used: `~/tod-en-src`.
3. **One sound is missing from the ISO**: `SE/STAGE4_SE/mech5_44.wav` (the exe references it; the ISO only has `mech5_44.wav` in STAGE2_SE / STAGE3_SE).
   The RIP's `myth.pak` has it - and is otherwise the same file set (1314 vs 1313; most payloads differ by a few header bytes, not investigated). Only this one
   file was copied into the importer's `Sound` copy. Unpacking the RIP: `7z x -p123` (the zip's own prompt says 123; AES, `unzip` cannot) for `ttotd/myth.pak`,
   `mythxpak.exe` **and `myth.acm`** (without it: "couldn't find either Myth.acm or Dynasty.acm"), then `wine mythxpak.exe myth.pak` with
   `WINEPREFIX=~/tod-work/prefix PATH=~/tod-work/wine/bin:$PATH` (no display needed on the laptop). Result: `~/tod-rip-unpacked/sound`.
4. **`model identity missing for N`** = a stale/stub model map (`/tmp/imp/model_map.json` was `{"models":{"0":0}}`). Regenerate with the real tool:
   `~/build/hotd2-linux-full/typing_model_map SOURCE NATIVE out.json` (6708 exact matches, 2576 need prepared resources).
5. Run (never from inside the data dirs):
   `~/tod-work/xvenv/bin/python -I tools/import_typing_reference.py ~/tod-en-src /tmp/imp/native OUT.bank --model-map model_map.json --report report.json`
   (`/tmp/imp/native` = HOD2 game dir symlinks incl. `Hod2.exe`). Output: `~/tod-en-out/`.

Wine note: the system wine on refbox lacks wine32; use refbox's `~/tod-work/wine` + `prefix` as `run.sh` does. A headless (xvfb) launch of `Tod_e.exe` ran 25 s
without errors but was not checked visually; to run the patched exe set `TOD_INSTALL=~/tod-en-iso/game-patched` and change `Todus.exe` to `Tod_e.exe` in `run.sh`.
Next: diff the new bank against `typing_reference.bank` (`tools/layout-probe/bankparse.py`), then try `--extra-stages`.

## ISO bank vs the shipped bank (2026-11-05, night)

`tools/layout-probe`-style section diff (`typing_bank_io.read_bank` on both) of `~/tod-en-out/typing_reference.bank` (retail US ISO + Update Fix exe) against
the shipped bank (built from the English RIP): **identical** are the common block, cameras, motions, palettes, civilians, sprites, rewards, models,
native audio, dialogue and bindings. What differs is the **US vs UK data** (the RIP is the UK release, the ISO the US one):
- stages: `st3evtbl` (mode 2) has 180 instead of 300 for two frame counts (offsets 39972 / 43788), `st6evtbl` (mode 5, the demo) three float
  constants 0.3 -> 0.8 (offsets 19708..19743);
- 14 resources differ in texture/palette tails (`typing_char_adv05/06`, `player1..4`, `logan`, `scr_boss`, `scr_tod_vscpu`, `scr_tod_res_boss`, ...); the
  word lists (`word/*.bin`, 414 of 489) are US spellings and a different size;
- audio: 17 payload aliases differ (names, not content), 335 additional payloads instead of 334 (the `mech5_44.wav` fix-up).
Loaded in the port (`HOTD2_TYPING_REFERENCE=~/tod-en-out2/iso.bank`, `--tod-front`, built with `--extra-stages 10,11`): the whole idle loop runs
(intro 11 -> 10 -> title 3 -> how-to-play 9, frames 1178 .. 10397), so the ISO route is a working replacement and the only source of the US data.
`--extra-stages 10,11` is clean on the ISO data; `6,8` still report the ops 0x69 (19x, mode 6), 0x6A (2x), 0x72 (142x) and 0x74 (124x) (mode 8), plus
actor 0x6F schema (6x, one record out of bounds: 36 bytes needed) and civilian script 67.

## Lesson ops 0x69 / 0x6A / 0x74 in Tod_e.exe (read 2026-11-05, night; handler table 0x59D700, script pointer = global 0xA34E48)
Disassembly helper: `~/tod-work/scan/dis.py ADDR LEN` (objdump on a slice of the Update Fix exe), `dis.py table 59D700 69 6a ...` prints handlers.
- **0x69 typing_lesson** (0x420740): operand 1 non-zero -> `lesson_id = operand` (global 0xA34E60), 8 bytes. Operand 0 -> sub-command word:
  0 = create the lesson marker task (`0x4A3470`, 0x5C bytes, models 0x1B7 / 0x1BF via 0x495760) and clear the lesson globals (0xA37178, 0xA10790, 0xA36988,
  0xA34E4C, 0xA34E60, 0xA37284, 0xA0D058, 0xA34D60; 0xA36FDC = 1); 1 = hide them again (0x495790, 0x9E1B84 = 1, 0xA10790 = 1);
  2 = 0xA34E4C = 1; 3 = toggle 0xA34D60. 12 bytes in all but the "id" form.
- **0x6A typing_wait_lesson** (0x44F290): the usual wait idiom (0xA37040 = "waiting" flag): continues when `lesson_id (0xA34E60) == operand`.
  0x6B (wait_count, 0x44F2D0) similarly compares a counter (word 0xA3722A) with the operand and needs 0x811D8C != 0.
- **0x74 typing_wait_result** (0x44F4C0): continues at once when 0xA0D1F4 != 0, else polls the player task through 0x4B7A50 until it returns neither 0 nor 5.
So the event program only *selects* a lesson id and waits; the lesson itself (what the player must type, the instructor, the marker task 0x4A3470, the result)
is game code outside the event runner (0x4A3470, 0x420880 = the marker's update with the table 0x593D10 / 0x4DBCB0). A port of Tutorial mode therefore needs
that code analysed first (marker task + per-lesson rules); the importer side is done up to the actor 0x6F schema and civilian script 67.

## Actor scripts after a player-count branch, and the vehicle riders' lists (s78, 2026-11-20)

Chapter 3's boat scenes showed two defects that came from unconverted words in the event programs, not from the engine:

- The agents (actor 0x25, op 0xA n ... end ... op 0xA -2) have one script per player-count branch; the importer's `npc_script` stopped at the first
  end command (`-1` / `0x12`), so every command after the `0xA -2` marker kept the reference's own camera / motion / path ids. With one player
  the engine takes exactly that branch: James played HOTD2's motions 0x31B / 0x30B (stand up and walk off) instead of the reference's head turn
  (0x431B / 0x430B / 0x2F3), and the grey-suited agent followed the HOTD2 path 0x178 instead of the imported 0x4178 (far outside the map: he was missing).
  The scan now continues across an end command that is followed by a `0xA -2` marker.
- The zombies riding the boats (actor 0x18, same parameter layout as a generic enemy) only had their camera converted; their motion lists
  (behaviours 35 / 48, the jump list: floats x z vy g, then motion / jump tick / flag tick) kept the reference ids. The jump played HOTD2's 0x3C8, which carries
  root motion, instead of the identical-data 0x39D, so the zombie was carried off to the shore. `convert_enemy` handles behaviour 48 now and
  actor 0x18 calls it.

Existing banks do not have to be regenerated (an import from the US ISO differs from the shipped UK bank in text and a few constants):
`tools/typing_bank_stage_patch.py OLD_IMPORT NEW_IMPORT TARGET OUT` copies the stage-program bytes that the fixed importer changed. Import twice from the same
source data (before / after the fix; `--extra-stages 6,8,10,11` for the development bank) and patch the target. 263 bytes change in modes 0..5.
Test with `TOD_BANK=PATCHED.bank tools/pi/local/session/start_port_tod.sh --arcade 3` (the session start scripts take the bank from `$TOD_BANK`).
