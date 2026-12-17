#pragma once
// Android only (android_data.cpp): locate and prepare the game data before the port starts.
#include <filesystem>

#include "game/install_config.h"

// filesDir: the app's external files folder (game/ pushed with adb is honoured); internalDir: the app's internal storage (volumes.txt written
// by TodActivity, the generated bank in data/, saves in user/).  Fills c.game / c.data / c.user; on failure shows a message box and returns false.
bool AndroidPrepareData(const std::filesystem::path& filesDir, const std::filesystem::path& internalDir, game::InstallConfig& c);
