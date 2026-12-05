#pragma once
// TOD build: the port's online username prompt does not exist. Inert stand-in so play.cpp compiles unchanged.
#include <string>
#include "game/menu_pointer.h"
#include "play/display_menu.h"
namespace play {
inline std::string NormalizeUsername(const std::string&) { return {}; }
inline bool ValidUsername(const std::string&) { return false; }
class UsernamePrompt {
public:
    enum class Action { None, Save, Cancel };
    void Open(const std::string&, bool) {}
    void Close() {}
    bool IsOpen() const { return false; }
    const std::string& Name() const { return name_; }
    void Edit(const std::string&, bool = false) {}
    Action Update(const MenuInput&) { return Action::None; }
    void SetError(const std::string&) {}
    void ModernHud(game::WorldHud&) const {}
private:
    std::string name_;
};
}  // namespace play
