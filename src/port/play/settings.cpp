#include "port/play/settings.h"

#include <fstream>

namespace play {

bool Settings::Load(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    for (std::string line; std::getline(f, line);) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
        if (key == "keyboard1" || key == "keyboard2") typingKeyboard[key == "keyboard2"] = val;
        else if (key == "layout1" || key == "layout2") typingLayout[key == "layout2"] = val;
    }
    return true;
}

bool Settings::Save(const std::string& path) const {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    for (int i = 0; i < 2; ++i)
        if (!typingKeyboard[i].empty()) f << "keyboard" << i + 1 << "=" << typingKeyboard[i] << "\n";
    for (int i = 0; i < 2; ++i)
        if (!typingLayout[i].empty()) f << "layout" << i + 1 << "=" << typingLayout[i] << "\n";
    f.close();  // report write/flush errors
    return static_cast<bool>(f);
}

}  // namespace play
