#pragma once

#include <cstdint>
#include <string>

namespace play {

// Typing mode, two players: the logic behind Options > "2 Player keyboard setup" (the screen is drawn by the world, see
// World::KeyboardSetupScreen). Player 1 presses Enter on their keyboard, then player 2 on theirs; Esc cancels. Same flow
// as the todi18n patch of the original (win/two-player.md). Keyboards are told apart by SDL's per-session id; the OS name is
// what gets saved, so the choice survives a restart.
class KeyboardSetup {
public:
    enum class Result { None, Done, Cancelled };

    void Open() {
        open_ = true;
        step_ = 0;
        ids_[0] = ids_[1] = 0;
        names_[0].clear();
        names_[1].clear();
        note_.clear();
    }
    bool IsOpen() const { return open_; }
    int Step() const { return step_; }  // 0 = waiting for player 1, 1 = waiting for player 2
    uint32_t Id(int player) const { return ids_[player]; }
    const std::string& Name(int player) const { return names_[player]; }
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
        if (step_ == 0) {
            ids_[0] = keyboardId;
            names_[0] = name;
            step_ = 1;
            note_.clear();
            return Result::None;
        }
        if (keyboardId == ids_[0]) {
            note_ = "Please use a different keyboard";
            return Result::None;
        }
        ids_[1] = keyboardId;
        names_[1] = name;
        open_ = false;
        return Result::Done;
    }

private:
    bool open_ = false;
    int step_ = 0;
    uint32_t ids_[2] = {};
    std::string names_[2], note_;
};

}  // namespace play
