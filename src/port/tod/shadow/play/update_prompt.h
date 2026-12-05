#pragma once
// TOD build: no update prompt. Inert stand-in so play.cpp compiles unchanged.
#include <string>
#include "play/display_menu.h"
namespace play {
class UpdatePrompt {
public:
    enum class Action { None, Later, Download, Install };
    void Open(const std::string&) {}
    void Close() {}
    bool IsOpen() const { return false; }
    void ShowError(const std::string&) {}
    Action Update(const MenuInput&) { return Action::None; }
    void ModernHud(game::WorldHud&) const {}
};
}  // namespace play
