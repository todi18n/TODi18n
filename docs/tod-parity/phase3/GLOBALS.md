# Event-runner globals: one key scheme (Tod_e RAM addresses)

`EventRunner::globals` (a `std::map<uint32_t,uint32_t>`) and `World::Impl::GlobalInt` are keyed by the **Tod_e.exe RAM
address** of the variable (BSS 0x00A0xxxx..0x00A3xxxx, or the identical `.data` address 0x00811D9C). Every key is a named
constant of `src/game/tod_globals.h` (`game::tod::g::k...`); no number appears at a use site. `tools/check_globals_keys.py`
fails when a raw numeric key is used (run it from the repo root; it is also a cheap pre-merge check).

Why: before this the keys were the Hod2 addresses (0x009Axxxx..0x009Cxxxx) in the event runner and some actors, and Tod
addresses in code the Phase 3 stage agents rewrote. Writers and readers therefore disagreed and several reads silently
returned the default. Found and fixed by unifying:

* `ApproachDistance` (A0D060) and `GlobalInt(A36FD0..)` read Tod keys while ops 0x0E/0x0F/0x12/0x4D wrote Hod2 keys:
  the script-set approach distances and the per-scene enemy counts never arrived.
* `st3` actors read `A39F40` (game type) but `world.cpp` wrote `0x9CA08C`.
* `A0FB88` readers (stage 2/3) vs `0x9A5C48` written by op 0x2F / read by stage 1 / routes: the "hits not counted" flag was split
  in two variables. Same for `A0C910` (coin drill result) vs `0x9A2234`, `A0CB2A` vs `0x9A244A`, `0xA37322` vs `0x9C911E`.
* `world.cpp` read 0x9A1A14 / 0x9A34D8 / 0x9C8E58.. (op 0x10/0x11/0x1A.. results) while the runner wrote them under the same
  Hod2 keys; now both Tod.

Resolution: the opcode table is Tod_e 0x0059D700; each handler was decompiled (Ghidra `ghidra-tode`) and its destination read
off ("proved"). The older table in `enemies.md` (section "bss") had three wrong rows, corrected here: Hod2 0x9A2BB4 is Tod
0xA0D032 (op 0x14, not 0xA39F44), Hod2 0x9C71D4 is Tod 0xA34E74 (op 0x16: three dwords, not 0xA34E48 which is the script
pointer), Hod2 0x9C71C0 (Stage_End flag) is Tod 0xA34E58 (set by Stage_End 0x0044E0D0).

No port-internal key exists any more: every key is an original variable. (Port-only state lives in members of
`World::Impl` / `EventRunner`, not in `globals`.)

| constant | Tod_e address | Hod2 address | status | meaning (writer / reader) |
|---|---|---|---|---|
| `kEvtValues` | `0x00A36FD0` | 0x9C8E40 | proved | dword[4], ops 0x0F/0x12 (0x41FEF0 / 0x41FF50; op 0x12 adds 1 to [0] when a37020 == 2); Start() sets 2,3,4. |
| `kApproachTable` | `0x00A0D060` | 0x9A2BE0 | proved | float[4][3] approach distances, op 0x0E (0x41FFC0) / reset by op 0x4D (0x44E200 from 0x4DBC80). |
| `kCollListA` | `0x00A0C3F4` | 0x9A1A14 | proved | op 0x10 (0x44E480): script ptr of a collision-list block. |
| `kCollListB` | `0x00A0D250` | 0x9A34D8 | proved | op 0x11 (0x44E4B0). |
| `kOp13Panel` | `0x00A100E0` | 0x9A5FE0 | proved | op 0x13 (0x44E4E0) dest 0 = the value itself (sky panel light). |
| `kOp13A` | `0x00A0C3EC` | 0x9A1A0C | proved | op 0x13 dest 1 (dword read through the pointer). |
| `kOp13B` | `0x00A0C89C` | 0x9A21BC | proved | op 0x13 dest 2. |
| `kOp13C` | `0x00A0C894` | 0x9A21B4 | proved | op 0x13 dest 3. |
| `kOp13D` | `0x00A0CB24` | 0x9A2444 | proved | op 0x13 dest 4. |
| `kAltModels` | `0x00A0D032` | 0x9A2BB4 | proved | op 0x14 (0x471F20), a byte. |
| `kFlashlightOn` | `0x00A36EEE` | 0x9C8D4C | proved | op 0x15 (0x471F40), a byte. |
| `kTableAmbient` | `0x00A34E74` | 0x9C71D4 | proved | dword[3], op 0x16 (0x471F60: three dwords through pointers). |
| `kGround` | `0x00A36FEC` | 0x9C8E58 | proved | op 0x1A (0x44E600) camera eye height / ground float. |
| `kSkyType` | `0x00A0D0B4` | 0x9A2C34 | proved | op 0x1B (0x44E620). |
| `kSkyMode` | `0x00A39F44` | 0x9CA090 | proved | op 0x1C (0x44E640); 2 = frozen sky. |
| `kRainFlag` | `0x00A36FE4` | 0x9C8E50 | proved | op 0x1D (0x44E660). |
| `kOp1EValue` | `0x00A36C18` | 0x9C8A78 | proved | op 0x1E (0x44E680), int16 sign-extended. |
| `kLetterbox` | `0x00A39F94` | 0x9CA0F4 | proved | op 0x1F (0x44E6A0), a byte. |
| `kSkippableNoSkip` | `0x00A0C90C` | 0x9A2230 | proved | op 0x2C (0x44F010) clears it when the skippable flag is switched on; civilian actors read it. |
| `kHitsNotCounted` | `0x00A0FB88` | 0x9A5C48 | proved | op 0x2F (0x44F0A0) int16; 0 = shots and hits are counted; cleared by op 0x4D and Stage_End 0x44E0D0. |
| `kQueueFlag` | `0x00A0D258` | 0x9A34F0 | proved | op 0x30 (0x44EA20) clears it when a queued block has id 0x21. |
| `kEyeMode` | `0x00A34E34` | 0x9C70F4 | proved | op 0x36 (0x44EC70); cleared by op 0x4D. |
| `kOp4DCleared` | `0x00A0FB90` | 0x9A5C50 | proved | cleared by op 0x4D (0x44E200). |
| `kGroupCount` | `0x00A36C14` | 0x9C8A74 | proved | cleared by op 0x4D (0x44E200). |
| `kEvtOneShot` | `0x00811D9C` | - | proved | op 0x44 (0x44EE70) one-shot wait override; identical address in Tod_e. proved |
| `kStageEnd` | `0x00A34E58` | 0x9C71C0 | proved | Stage_End 0x44E0D0 (op 0x4F past the last scene) sets 1. |
| `kSceneAfterEnd` | `0x00A0D038` | 0x9A2BBC | proved | op 0x4F (0x44E360): scene to continue with for game types 2/3. |
| `kGameType` | `0x00A39F40` | 0x9CA08C | proved | 0 arcade / 1 / 2 training / 3 (cleared by 0x401000 / 0x401110). |
| `kLanguage` | `0x00A37322` | 0x9C911E | proved | hi word of 0x44DE50 (language): 2 in Tod_e; the port never writes it. |
| `kCoinDrillResult` | `0x00A0C910` | 0x9A2234 | matched | lesson / coin-drill result: 0 ok, 1 failed, 2 running at the end of a drill, -1 reset. |
| `kKillCounter` | `0x00A0CB2A` | 0x9A244A | matched | kill counter (+1 per actor-0x20 death; 0x440F79 reads/writes it). |
| `kMenuCursor` | `0x00A0C906` | 0x9A2226 | matched | mode-select cursor read by civilian actor op 0x1F; never written by the port. |

`matched` = the variable was matched by role and neighbours in the stage agents' tables and the Ghidra xrefs agree
(0xA0C910 / 0xA0CB2A have Tod writers and readers in the lesson / path code; 0xA0C906 is only read); the opcode rows are
`proved` from the handler bodies.

Behaviour changes caused by the unification (all intended): the script-set approach distances (op 0x0E) and per-scene
enemy values (ops 0x0F/0x12) now reach the enemy AI; `kGameType` is now visible to the stage-3 actors; the stage-2/3
"hits not counted" flag follows op 0x2F; the `Start()` defaults of `kEvtValues` are 2,3,4 as before.
