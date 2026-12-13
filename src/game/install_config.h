#pragma once
// todi18n.ini, written by the installer next to the executable:
//
//   [paths]
//   game=C:\Games\TOD          the original game folder (Tod_e.exe, cam coli evt mot pol sound tex word): read only
//   data=C:\Games\todi18n      the folder with typing_reference.bank and voice\ (generated / shipped by the installer)
//   user=%APPDATA%\todi18n    saves, settings and the user's word-list edits (%NAME% is expanded when the port starts)
//   voice=C:\Games\todi18n\voice   optional: the folder with the shipped voice lines (default: data\voice)
//
// Linux (.deb): the file is per user, ~/.config/todi18n/todi18n.ini (or $XDG_CONFIG_HOME), written by `todi18n-setup setup`; it is looked
// for there first, then next to the executable.
//
// Without the file the port behaves as before (game folder argument or game\ above the executable, files in the working
// directory).  Values are UTF-8 paths; lines starting with ; or # and [sections] are ignored; `data` defaults to `game`.
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace game {

struct InstallConfig {
    bool found = false;
    std::string game, data, user, voice;
};

// %NAME% -> the environment variable (an unknown name stays as written): the installer writes user=%APPDATA%\\todi18n so that every
// Windows user of a machine-wide install gets a data folder of their own.
inline std::string InstallExpand(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        const size_t end = in[i] == '%' ? in.find('%', i + 1) : std::string::npos;
        if (end != std::string::npos && end > i + 1) {
            const std::string name = in.substr(i + 1, end - i - 1);
            const char* value = std::getenv(name.c_str());
            if (value) { out += value; i = end + 1; continue; }
        }
        out += in[i++];
    }
    return out;
}

// A UTF-8 string from the file as a native path (no deprecated u8path).
inline std::filesystem::path InstallPath(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

inline std::string InstallConfigTrim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    return s.substr(a);
}

inline InstallConfig LoadInstallConfig(const std::filesystem::path& file) {
    InstallConfig c;
    std::ifstream in(file, std::ios::binary);
    if (!in) return c;
    c.found = true;
    std::string line;
    while (std::getline(in, line)) {
        line = InstallConfigTrim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = InstallConfigTrim(line.substr(0, eq)), value = InstallConfigTrim(line.substr(eq + 1));
        if (key == "game") c.game = InstallExpand(value);
        else if (key == "data") c.data = InstallExpand(value);
        else if (key == "user") c.user = InstallExpand(value);
        else if (key == "voice") c.voice = InstallExpand(value);
    }
    if (c.data.empty()) c.data = c.game;
    return c;
}

// Linux: the per-user files of the .deb ($XDG_CONFIG_HOME/todi18n/todi18n.ini, $XDG_DATA_HOME/todi18n).  Empty when HOME is unknown and on Windows
// (the MSI writes the ini next to the executable).
inline std::filesystem::path UserXdgDir(const char* variable, const char* homeRelative) {
#ifdef _WIN32
    (void)variable; (void)homeRelative;
    return {};
#else
    const char* x = std::getenv(variable);
    if (x && x[0] == '/') return std::filesystem::path(x) / "todi18n";
    const char* home = std::getenv("HOME");
    if (home && home[0] == '/') return std::filesystem::path(home) / homeRelative / "todi18n";
    return {};
#endif
}
inline std::filesystem::path UserConfigFile() {
    const std::filesystem::path d = UserXdgDir("XDG_CONFIG_HOME", ".config");
    return d.empty() ? d : d / "todi18n.ini";
}
inline std::filesystem::path UserDataDir() { return UserXdgDir("XDG_DATA_HOME", ".local/share"); }

inline bool WriteInstallConfig(const std::filesystem::path& file, const InstallConfig& c) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const char* nl = "\r\n";
#ifndef _WIN32
    nl = "\n";
#endif
    out << "[paths]" << nl << "game=" << c.game << nl << "data=" << c.data << nl << "user=" << c.user << nl;
    if (!c.voice.empty()) out << "voice=" << c.voice << nl;
    return static_cast<bool>(out);
}

}  // namespace game
