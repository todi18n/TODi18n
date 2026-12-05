# Screen / mode ids: the original's and the port's

Written 2026-11-25 after Options > Sound settings and VS CPU turned out to share `todScreen == 10` in the port (the VS CPU check
sits first in `TodScreenFrame2`, so Sound settings opened the VS CPU select). Language settings had been added the same way,
without checking which ids were taken. Source for everything below: the clean `Todus.exe` (sha256 5bc22670...a49f), read
statically (`objdump -D -b binary -m i386 -M intel --adjust-vma=0x400000`) and cross-checked with Ghidra MCP xrefs. Items marked
**(not decoded)** were not traced; do not rely on them.

**The two numbering schemes are unrelated.** The original has *game modes* (a global) and *menu entry types*. The port has
`front.todScreen` (`src/game/tod_screen_ids.h`). A port id is NOT an original id; the tables below give the mapping.

## 1. Original: game modes

- Current mode `[0xA39BD8]`. Anything that wants another mode calls `0x472270(mode)` (wrapper of `0x472260`), which only stores the
  request in `[0x81518C]`. `0x472140` applies it once per frame: clears the request to -1, writes `[0xA39BD8]` (at 0x472213) and
  resets the sub-state `[0xA39E28]` to 0.
- Dispatcher `0x452120`: `[0xA39BD8] - 1` indexes the 18-entry table at `0x4521B4` (values 0x01..0x12).

| mode | handler | what | notes |
|---|---|---|---|
| 0x01 | 0x4AFC50 | (not decoded) | same handler as 0x02 |
| 0x02 | 0x4AFC50 | (not decoded) | |
| 0x03 | 0x497860 | Title | task 0x497A80 |
| 0x04 | 0x4980E0 | Main menu (drum) | init 0x498100, task 0x498610 |
| 0x05 | 0x411830 | Attract demo | |
| 0x06 | 0x4515C0 | In-game / lessons | the campaign itself |
| 0x07 | 0x452200 | (not decoded) | |
| 0x08 | 0x47D980 | (not decoded) | |
| 0x09 | 0x4ABA70 | How-to-play | per ORIGINAL-MENU-FLOW.md |
| 0x0A | 0x401000 | (not decoded) | |
| 0x0B | 0x401110 | Intro story (adv2evtbl) | per ORIGINAL-MENU-FLOW.md |
| **0x0C** | 0x47BAB0 | **Options** | sub-state `[0xA39E28]` 0/1/2, row cursor `[0xA39B60]` |
| 0x0D | none | empty slot | dispatcher does nothing |
| 0x0E | none | empty slot | (the switch code special-cases 0x0E, so it is referenced somewhere) |
| 0x0F | 0x4AFC70 | (not decoded) | |
| **0x10** | 0x4A16E0 | **Password Entry** | sub-states in password/PASSWORDS.md |
| **0x11** | 0x4A2020 | **Rankings** | |
| **0x12** | 0x477260 | **Network** | crashes/exits the game when entered by accident |

Free-looking slots 0x0D and 0x0E are NOT free to reuse for a port feature: the original numbering is only a reference table here.

## 2. Original: main menu entry types (locked and unlocked layouts)

The drum is built from a byte table of entry types. Picked at 0x498210 by profile flag **bit 0x40 of `[0xA3C948]`**
(set by the VS CPU password, see password/PASSWORDS.md):

| flag 0x40 | table | entries |
|---|---|---|
| clear (locked) | 0x5E87E8, 9 entries | types 0 1 2 3 4 6 7 8 9 |
| set (unlocked) | 0x5E87F4, 10 entries | types 0 1 2 3 4 **5** 6 7 8 9 |

So **type 5 = VS CPU** exists only when unlocked; the cursor index of every later entry shifts by one between the two layouts
(also noted in vscpu/HANDOFF.md). The drum models are `0x13A2 + type`.

| type | entry | on Enter (code at 0x498559, jump table 0x4985DC) |
|---|---|---|
| 0 | Arcade | stays in mode 4: `0xA3CAE0` = cursor, sub-menu in the menu task |
| 1 | Original | same path (types 0..5) |
| 2 | Tutorial | same path |
| 3 | Drill | same path |
| 4 | Boss | same path |
| 5 | VS CPU (unlocked only) | same path |
| 6 | Rankings | also sets `[0x5E89D8] = 1`, then mode **0x11** |
| 7 | Options | also sets `[0xA0FDD8] = 0xE0`, then mode **0x0C** |
| 8 | Password Entry | mode **0x10** |
| 9 | Network | mode **0x12** |

Types 0..5 call `0x4116A0(arg)` (arg from `0x4986F0`: 1 for types 2..4, else `[0xA3A56A]+1`, -1 if 0xFF) and stay in the menu mode;
the sub-screens they open (Mode Select, Chapter Select, opponent select ...) are not separate modes. **(arg meaning not decoded)**

## 3. Original: Options (mode 0x0C)

- Row cursor `[0xA39B60]`, 11 rows (0..10); row 7 and row 10 are the rows the code treats specially on Enter/confirm
  (row 7 installs the sub-handler `0x47CDB0` through the function pointer `[0xA3CB30]`; row 10's handler at 0x47C660 copies a block of
  profile bytes `[0x81596C]+0x680..0x68A` into `0xA39B61..` and calls two helpers; its purpose is unknown).
  **(row-to-label mapping of rows 8..10 not decoded)**
- The original has NO Language settings, NO Sound settings and NO 2 Player keyboard setup. Those three rows are todi18n additions.
  In particular there is no original id to "match" for them.
- Locked rows: Life / Continue choices depend on unlock bits (port: `TypingLifeOptions`, `TypingContinueOptions`, unlocks bits 1, 2, 32);
  the original's own gating of these was **not** re-verified in this pass.

## 4. Port: `front.todScreen` (src/game/tod_screen_ids.h)

| id | constant | original counterpart |
|---|---|---|
| 0 | kNone | menu drum (mode 4) |
| 1 | kModeSelect | sub-menu of entry types 0/1 (inside mode 4) |
| 2 | kRankings | mode 0x11 |
| 3 | kOptions | mode 0x0C |
| 4 | kPassword | mode 0x10 |
| 5 | kLessonSelect | sub-menu of entry type 2 (Tutorial) |
| 6 | kKeyboardSetup | none (todi18n) |
| 7 | kConfigLanguage | none (port only) |
| 8 | kConfigActions | none (port only) |
| 9 | kLanguageSettings | none (todi18n) |
| 10 | kVsCpuSelect | entry type 5 (unlocked only) |
| 11 | kSoundSettings | none (todi18n) |

Network (mode 0x12) has no port screen: "Tutorial and Network do nothing" in the port's menu.

## 5. Rules so this cannot happen again

1. A new port screen takes the next id in `tod_screen_ids.h` (kLast + 1) AND is added to `kAll`; the `static_assert`s fail the build on a
   duplicate value or a gap. No bare number in a `todScreen` comparison or assignment.
2. Before adding anything that looks like it belongs to the original's flow, look it up in sections 1-3 first.
3. `TodScreenFrame` / `TodScreenFrame2` take their range from `TodScreen::kFirst..kLast`, so a new id is never silently ignored.
