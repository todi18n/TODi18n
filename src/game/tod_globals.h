// Keys of EventRunner::globals (and World::Impl::GlobalInt): the RAM address in the pristine Tod_e.exe of the
// variable the original keeps there. One scheme only: every reader and every writer names the variable here.
//
// The event script opcodes are the Tod_e handlers of the opcode table 0x0059D700 (tod_tables.h kEvtOpcodeTable);
// their operand pointers address Tod RAM. The Tod address of each key below was read off the Tod_e decompilation
// of the writer or reader named in the comment ("proved" = the code body was read in Ghidra; "likely" = the
// variable is matched by role / neighbours only). The Hod2 address each one replaces is given for the record.
// Docs: docs/tod-parity/phase3/GLOBALS.md. Checked by tools/check_globals_keys.py.
#pragma once

#include <cstdint>

namespace game::tod::g {

// ---- script opcode destinations (EventRunner::Op) ----
inline constexpr uint32_t kEvtValues = 0x00A36FD0;        // dword[4], ops 0x0F/0x12 (0x41FEF0 / 0x41FF50; op 0x12 adds 1 to [0] when a37020 == 2); Start() sets 2,3,4. Hod2 0x9C8E40. proved
inline constexpr uint32_t kApproachTable = 0x00A0D060;    // float[4][3] approach distances, op 0x0E (0x41FFC0) / reset by op 0x4D (0x44E200 from 0x4DBC80). Hod2 0x9A2BE0. proved
inline constexpr uint32_t kCollListA = 0x00A0C3F4;        // op 0x10 (0x44E480): script ptr of a collision-list block. Hod2 0x9A1A14. proved
inline constexpr uint32_t kCollListB = 0x00A0D250;        // op 0x11 (0x44E4B0). Hod2 0x9A34D8. proved
inline constexpr uint32_t kOp13Panel = 0x00A100E0;        // op 0x13 (0x44E4E0) dest 0 = the value itself (sky panel light). Hod2 0x9A5FE0. proved
inline constexpr uint32_t kOp13A = 0x00A0C3EC;            // op 0x13 dest 1 (dword read through the pointer). Hod2 0x9A1A0C. proved
inline constexpr uint32_t kOp13B = 0x00A0C89C;            // op 0x13 dest 2. Hod2 0x9A21BC. proved
inline constexpr uint32_t kOp13C = 0x00A0C894;            // op 0x13 dest 3. Hod2 0x9A21B4. proved
inline constexpr uint32_t kOp13D = 0x00A0CB24;            // op 0x13 dest 4. Hod2 0x9A2444. proved
inline constexpr uint32_t kAltModels = 0x00A0D032;        // op 0x14 (0x471F20), a byte. Hod2 0x9A2BB4. proved
inline constexpr uint32_t kFlashlightOn = 0x00A36EEE;     // op 0x15 (0x471F40), a byte. Hod2 0x9C8D4C. proved
inline constexpr uint32_t kTableAmbient = 0x00A34E74;     // dword[3], op 0x16 (0x471F60: three dwords through pointers). Hod2 0x9C71D4. proved
inline constexpr uint32_t kGround = 0x00A36FEC;           // op 0x1A (0x44E600) camera eye height / ground float. Hod2 0x9C8E58. proved
inline constexpr uint32_t kSkyType = 0x00A0D0B4;          // op 0x1B (0x44E620). Hod2 0x9A2C34. proved
inline constexpr uint32_t kSkyMode = 0x00A39F44;          // op 0x1C (0x44E640); 2 = frozen sky. Hod2 0x9CA090. proved
inline constexpr uint32_t kRainFlag = 0x00A36FE4;         // op 0x1D (0x44E660). Hod2 0x9C8E50. proved
inline constexpr uint32_t kOp1EValue = 0x00A36C18;        // op 0x1E (0x44E680), int16 sign-extended. Hod2 0x9C8A78. proved
inline constexpr uint32_t kLetterbox = 0x00A39F94;        // op 0x1F (0x44E6A0), a byte. Hod2 0x9CA0F4. proved
inline constexpr uint32_t kSkippableNoSkip = 0x00A0C90C;  // op 0x2C (0x44F010) clears it when the skippable flag is switched on; civilian actors read it. Hod2 0x9A2230. proved
inline constexpr uint32_t kHitsNotCounted = 0x00A0FB88;   // op 0x2F (0x44F0A0) int16; 0 = shots and hits are counted; cleared by op 0x4D and Stage_End 0x44E0D0. Hod2 0x9A5C48. proved
inline constexpr uint32_t kQueueFlag = 0x00A0D258;        // op 0x30 (0x44EA20) clears it when a queued block has id 0x21. Hod2 0x9A34F0. proved
inline constexpr uint32_t kEyeMode = 0x00A34E34;          // op 0x36 (0x44EC70); cleared by op 0x4D. Hod2 0x9C70F4. proved
inline constexpr uint32_t kOp4DCleared = 0x00A0FB90;      // cleared by op 0x4D (0x44E200). Hod2 0x9A5C50. proved
inline constexpr uint32_t kGroupCount = 0x00A36C14;       // cleared by op 0x4D (0x44E200). Hod2 0x9C8A74. proved
inline constexpr uint32_t kEvtOneShot = 0x00811D9C;       // op 0x44 (0x44EE70) one-shot wait override; identical address in Tod_e. proved
inline constexpr uint32_t kStageEnd = 0x00A34E58;         // Stage_End 0x44E0D0 (op 0x4F past the last scene) sets 1. Hod2 0x9C71C0. proved
inline constexpr uint32_t kSceneAfterEnd = 0x00A0D038;    // op 0x4F (0x44E360): scene to continue with for game types 2/3. Hod2 0x9A2BBC. proved

// ---- game state the port code reads or writes ----
inline constexpr uint32_t kGameType = 0x00A39F40;         // 0 arcade / 1 / 2 training / 3 (cleared by 0x401000 / 0x401110). Hod2 0x9CA08C. proved
inline constexpr uint32_t kLanguage = 0x00A37322;         // hi word of 0x44DE50 (language): 2 in Tod_e; the port never writes it. Hod2 0x9C911E. proved
inline constexpr uint32_t kCoinDrillResult = 0x00A0C910;  // lesson / coin-drill result: 0 ok, 1 failed, 2 running at the end of a drill, -1 reset. Hod2 0x9A2234. matched (table), same variable in every stage agent
inline constexpr uint32_t kKillCounter = 0x00A0CB2A;      // kill counter (+1 per actor-0x20 death; 0x440F79 reads/writes it). Hod2 0x9A244A. matched
inline constexpr uint32_t kMenuCursor = 0x00A0C906;       // mode-select cursor read by civilian actor op 0x1F; never written by the port. Hod2 0x9A2226. matched

}  // namespace game::tod::g
