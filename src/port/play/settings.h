#pragma once

// The port's settings file (todi18n_settings.ini, "key=value" lines): only the two typing keyboards and their layouts chosen in
// "Keyboard setup" are stored. Volumes and display values are built-in defaults for a run (sound groups
// have their own storage in the typing options).

#include <cstdint>
#include <string>

#include "port/play/display_settings.h"

namespace play {

struct Settings {
    int music = 5, sfx = 5;    // 0..10 (gain = value / 10); not stored
    int master = 5, attraction = 5;   // master scales all audio; attraction controls the menu's background loop; not stored
    DisplaySettings display;          // not stored
    // Typing mode, two players: OS names of the keyboards chosen for player 1 / 2 ("Keyboard setup").
    // Empty = not set up: the first keyboard that types is player 1, a second one player 2.
    std::string typingKeyboard[2];
    // The keyboard layout chosen for player 1 / 2 (a game::KeyLayoutCode such as "de"); empty = detected automatically. Player 1's draws the tutorial laptop.
    std::string typingLayout[2];
    bool Load(const std::string& path);   // a missing file or key keeps the default
    bool Save(const std::string& path) const;
    bool operator==(const Settings& o) const {
        return music == o.music && sfx == o.sfx && master == o.master && attraction == o.attraction &&
               display == o.display && typingKeyboard[0] == o.typingKeyboard[0] && typingKeyboard[1] == o.typingKeyboard[1] &&
               typingLayout[0] == o.typingLayout[0] && typingLayout[1] == o.typingLayout[1];
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};
using VolumeSettings = Settings;  // the old name

}  // namespace play
