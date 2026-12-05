#pragma once
// The typing build's pause screen (port only): "Paused" with Resume / Exit to main menu, and a confirmation that names
// the running activity. Drawn in the Options screen's look (blue wall, the menu's own font, red selected row).
#include "game/world.h"

namespace game {
enum class TypingPauseResult { None, Resume, Return };
// One frame of the open screen: takes the keys queued by World::PortPauseKey, draws. `activity` is shown in the
// confirmation; `pausePlayer` (0 / 1) is named in the heading only when `twoPlayers`.
TypingPauseResult TypingPauseFrame(World::Impl& w, const std::string& activity, bool twoPlayers, int pausePlayer);
// The two halves apart (the drill reads the keys in its own step and draws when it presents the nested world).
TypingPauseResult TypingPauseInput(World::Impl& w);
// `wallDepth`: where the background sits among the sprites (600 behind everything; the drill, whose sprites use another near plane, passes less).
void TypingPauseDraw(World::Impl& w, const std::string& activity, bool twoPlayers, int pausePlayer, float wallDepth = 600.f);
void TypingPauseReset(World::Impl& w);   // the screen closed
std::string TypingActivityName(const World::Impl& w);   // the activity of a typing game world ("Tutorial", "Arcade", ...)
}  // namespace game
