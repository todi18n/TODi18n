#include "game/typing_words.h"
#include "game/typing_language.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

namespace game {
namespace {
#include "game/typing_word_data.inc"
// TOD_BANKLOG=1: every bank the game reads words from is named once on stderr ("BANK Z000L020"), so a test can tell which banks a
// mode or boss fight draws from (tools/check_edited_boss.py).
void LogBank(std::string_view name) {
    static const bool on = std::getenv("TOD_BANKLOG") != nullptr;
    if (!on) return;
    static std::set<std::string> seen;
    if (seen.emplace(name).second) std::fprintf(stderr, "BANK %.*s\n", int(name.size()), name.data());
}
}

std::span<const TypingWordBank> TypingWordBanks() { return kBanks; }
std::span<const TypingBuiltinBank> TypingBuiltinBanks() { return kBuiltinBanks; }
std::span<const uint32_t> TypingBonusBankLevels(int chapter) {
    return chapter <= 3 ? std::span<const uint32_t>(kBonusBanksEarly) : std::span<const uint32_t>(kBonusBanksLate);
}
std::span<const TypingWordRecord> TypingWords(const TypingWordBank& b) {
    LogBank(b.name);
    if (const auto words = TypingLanguageBank(b.name); !words.empty()) return words;
    return std::span(kWords).subspan(b.first, b.count);
}
std::span<const TypingWordRecord> TypingWords(const TypingBuiltinBank& b) {
    LogBank(b.name);
    if (const auto words = TypingLanguageBank(b.name); !words.empty()) return words;
    return std::span(kWords).subspan(b.first, b.count);
}
std::span<const TypingWordRecord> TypingShippedWords(std::string_view name) {
    if (const auto words = TypingLanguageShippedBank(name); !words.empty()) return words;
    for (const auto& b : kBanks) if (b.name == name) return std::span(kWords).subspan(b.first, b.count);
    for (const auto& b : kBuiltinBanks) if (b.name == name) return std::span(kWords).subspan(b.first, b.count);
    return {};
}
void TypingDebugLog(const char* kind, std::string_view text) {
    static const bool on = std::getenv("TOD_BANKLOG") != nullptr;
    if (on) std::fprintf(stderr, "%s %.*s\n", kind, int(text.size()), text.data());
}
const TypingWordBank* TypingBossBankOverride(int group) {
    static const char* list = std::getenv("TOD_BOSS_BANKS");
    if (!list) return nullptr;
    const std::string all = list;
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find(',', at);
        if (end == std::string::npos) end = all.size();
        if (const auto* bank = FindTypingWordBank(std::string_view(all).substr(at, end - at)); bank && bank->group == group) return bank;
        at = end + 1;
    }
    return nullptr;
}
std::span<const TypingWordRecord> TypingEnglishWords(std::string_view name) {
    for (const auto& b : kBanks) if (b.name == name) return std::span(kWords).subspan(b.first, b.count);
    for (const auto& b : kBuiltinBanks) if (b.name == name) return std::span(kWords).subspan(b.first, b.count);
    return {};
}
const TypingWordBank* FindTypingWordBank(int group, int level) {
    for (const auto& bank : kBanks) if (bank.group == group && bank.level == level) return &bank;
    return nullptr;
}
const TypingWordBank* FindTypingWordBank(std::string_view name) {
    for (const auto& bank : kBanks) if (bank.name == name) return &bank;
    return nullptr;
}
const TypingBuiltinBank* FindTypingBuiltinBank(std::string_view name) {
    for (const auto& bank : kBuiltinBanks) if (bank.name == name) return &bank;
    return nullptr;
}

int TypingWordBankLevel(int selector, int dynamicRank, int minimum, int maximum, float scale) {
    // Original adaptive word difficulty has 16 rank entries. The two smallest
    // ranges use additive offsets; the remaining ranges use a multiplier.
    constexpr std::array<float,16> adjustment = {
        -.4f,-.3f,-.2f,-.15f,-.1f,-.05f,0,.05f,.1f,.1f,.15f,.15f,.2f,.2f,.25f,.3f};
    constexpr std::array<int,16> low = {-10,-5,-5,-5,0,0,0,0,5,5,10,10,15,15,20,20};
    constexpr std::array<int,16> middle = {-10,-10,-5,-5,0,0,0,5,5,10,10,15,15,20,20,25};
    const int rank = std::clamp(dynamicRank, 0, 15);
    float value = selector * scale;
    if (value <= 15) value += low[rank];
    else if (value <= 30) value += middle[rank];
    else {
        const float scale = value <=45 ? 1.5f : value<=65 ? 1.4f : value<=85 ? 1.3f :
                            value<=120 ? 1.2f : value<=150 ? 1.0f : value<=180 ? .9f :
                            value<=210 ? .8f : value<=240 ? .7f : .6f;
        value *= 1.0f + adjustment[rank] * scale;
    }
    value = std::clamp(value, float(minimum), float(maximum));
    return value < 3.0f ? 0 : std::min(19, int((value + 5.0f) * .1f));
}
} // namespace game
