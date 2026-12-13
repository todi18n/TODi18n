#pragma once

#include <cstdint>
#include <string>

namespace play {

// Typing mode, two players: the logic behind Options > "Keyboard setup" (the screen is drawn by the world, see
// World::KeyboardSetupScreen). The screen asks for one player at a time: Enter on a Player row opens this for that player, who presses
// Enter on their keyboard; Esc cancels. Keyboards are told apart by SDL's per-session id; the OS name is what gets saved, so the choice
// survives a restart.
class KeyboardSetup {
public:
    enum class Result { None, Done, Cancelled };

    // Wait for `player`'s keyboard; `otherId` is the id of the other player's keyboard (0 = none yet), which cannot be taken twice.
    void Open(int player, uint32_t otherId) {
        open_ = true;
        player_ = player;
        otherId_ = otherId;
        id_ = 0;
        name_.clear();
        note_.clear();
    }
    bool IsOpen() const { return open_; }
    int Player() const { return player_; }
    uint32_t Id() const { return id_; }
    const std::string& Name() const { return name_; }
    const std::string& Note() const { return note_; }

    // One key press. `name` is the OS name of the keyboard that produced it.
    Result Press(uint32_t keyboardId, const std::string& name, bool enter, bool escape) {
        if (!open_) return Result::None;
        if (escape) {
            open_ = false;
            return Result::Cancelled;
        }
        if (!enter) return Result::None;
        if (!keyboardId) {  // remote desktops, VMs and some nested X servers merge all keyboards into one device
            note_ = "Keyboards cannot be told apart here";
            return Result::None;
        }
        if (otherId_ && keyboardId == otherId_) {
            note_ = "Please use a different keyboard";
            return Result::None;
        }
        id_ = keyboardId;
        name_ = name;
        open_ = false;
        return Result::Done;
    }

private:
    bool open_ = false;
    int player_ = 0;
    uint32_t otherId_ = 0, id_ = 0;
    std::string name_, note_;
};

}  // namespace play
