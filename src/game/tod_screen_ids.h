#pragma once
// The port's front-end sub-screen ids (World::Impl::front.todScreen). EVERY id lives here, nowhere else: a screen that
// is added takes the next free value in this list and a name, never a bare number in a comparison. kAll is checked at
// compile time, so two screens that share a value no longer build (Sound settings and VS CPU both being 10 went
// unnoticed for a while: the dispatcher answered with whichever check came first).
//
// These ids are the PORT's own. The original has a different numbering (game modes, menu entry types): see
// docs/tod-parity/menu/SCREEN-IDS.md for both tables and which port screen stands in for which original mode.
#include <array>
#include <cstddef>

namespace game::TodScreen {
inline constexpr int kNone = 0;               // no sub-screen, the drum menu
inline constexpr int kModeSelect = 1;         // Arcade: Training / Story cards
inline constexpr int kRankings = 2;           // original mode 0x11
inline constexpr int kOptions = 3;            // original mode 0x0C
inline constexpr int kPassword = 4;           // original mode 0x10
inline constexpr int kLessonSelect = 5;       // Tutorial lesson select
inline constexpr int kKeyboardSetup = 6;      // Options > 2 Player keyboard setup (todi18n, not in the original)
inline constexpr int kConfigLanguage = 7;     // Configuration Mode: language film strip (port only)
inline constexpr int kConfigActions = 8;      // Configuration Mode: Edit / Import / Export (port only)
inline constexpr int kLanguageSettings = 9;   // Options > Language settings (todi18n, not in the original)
inline constexpr int kVsCpuSelect = 10;       // VS CPU opponent select (original menu entry type 5, unlock bit 0x40)
inline constexpr int kSoundSettings = 11;     // Options > Sound settings (todi18n, not in the original)

inline constexpr int kFirst = kModeSelect;    // ids kFirst..kLast are drawn by TodScreenFrame
inline constexpr int kLast = kSoundSettings;

inline constexpr std::array<int, 12> kAll = {kNone, kModeSelect, kRankings, kOptions, kPassword, kLessonSelect, kKeyboardSetup,
                                             kConfigLanguage, kConfigActions, kLanguageSettings, kVsCpuSelect, kSoundSettings};
constexpr bool AllDistinct() {
    for (size_t i = 0; i < kAll.size(); ++i)
        for (size_t j = i + 1; j < kAll.size(); ++j)
            if (kAll[i] == kAll[j]) return false;
    return true;
}
constexpr bool Contiguous() {   // 0..kLast without a gap, so the next free id is kLast + 1
    for (size_t i = 0; i < kAll.size(); ++i)
        if (kAll[i] != int(i)) return false;
    return true;
}
static_assert(AllDistinct(), "two front-end screens share a todScreen id (src/game/tod_screen_ids.h)");
static_assert(Contiguous() && kAll.size() == size_t(kLast) + 1, "kAll must list every id 0..kLast (src/game/tod_screen_ids.h)");
}  // namespace game::TodScreen
