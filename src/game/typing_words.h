#pragma once
#include <cstdint>
#include <span>
#include <string_view>

namespace game {

struct TypingWordRecord {
    uint16_t measure, flags;
    std::string_view text, glyphs; // FF glyph markers retain original emphasis.
};
struct TypingWordBank {
    std::string_view name;
    int group, level; // The original group and one-based bank selector.
    uint32_t first, count;
};
struct TypingBuiltinBank {
    std::string_view name;
    uint32_t first, count;
};

std::span<const TypingWordBank> TypingWordBanks();
std::span<const TypingBuiltinBank> TypingBuiltinBanks();
std::span<const TypingWordRecord> TypingWords(const TypingWordBank& bank);
std::span<const TypingWordRecord> TypingWords(const TypingBuiltinBank& bank);
// The words of a bank by name as shipped for the active language (its own bank, else the built-in English), ignoring user edits.
// Empty if no bank has this name.
std::span<const TypingWordRecord> TypingShippedWords(std::string_view name);
// The built-in English words of a bank by name, whatever language is active (the fallback of a bank a language pack does not ship).
std::span<const TypingWordRecord> TypingEnglishWords(std::string_view name);
const TypingWordBank* FindTypingWordBank(int group, int level);
const TypingWordBank* FindTypingWordBank(std::string_view name);
const TypingBuiltinBank* FindTypingBuiltinBank(std::string_view name);
std::span<const uint32_t> TypingBonusBankLevels(int chapter);

// Test hooks (tools/check_edited_boss.py), both off unless the environment asks:
//  TOD_BANKLOG=1 logs to stderr every bank words are read from ("BANK Z000L030"), every word given to a target ("WORD <cells>")
//  and every quiz / survey question ("QUESTION <cells>");
//  TOD_BOSS_BANKS=ZE01L128,ZE04L188,ZE06L114 makes the boss fights pick these banks (one per group) instead of a random one.
void TypingDebugLog(const char* kind, std::string_view text);
const TypingWordBank* TypingBossBankOverride(int group);

// The supplied PC build's alphabet-mode selector conversion. Dynamic rank is
// a separate original game value; it is not the five-position options setting.
// scale is [0x005E569C] (0x004AD5E0): 0.1, times 0.6 / 0.8 at Very Easy / Easy in game types 0 and 1.
int TypingWordBankLevel(int selector, int dynamicRank, int minimum = 0, int maximum = 200, float scale = .1f);

} // namespace game
