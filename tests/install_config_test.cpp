// todi18n.ini round trip and tolerance (src/game/install_config.h).
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "game/install_config.h"

static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "install_config_test";
    fs::create_directories(dir);
    const fs::path f = dir / "todi18n.ini";

    CHECK(!game::LoadInstallConfig(dir / "missing.ini").found);

    game::InstallConfig c;
    c.game = "C:\\Games\\TOD \xC3\xA4"; c.data = "D:\\todi18n"; c.user = "C:\\Users\\me\\AppData\\Roaming\\todi18n";
    CHECK(game::WriteInstallConfig(f, c));
    const game::InstallConfig r = game::LoadInstallConfig(f);
    CHECK(r.found && r.game == c.game && r.data == c.data && r.user == c.user);

    {   // comments, sections, spaces, a missing data= (defaults to game=), CRLF
        std::ofstream o(f, std::ios::binary | std::ios::trunc);
        o << "; note\r\n# note\r\n[paths]\r\n  game = /opt/tod  \r\nuser=/home/x/.todi18n\r\nbogus line\r\n";
    }
    const game::InstallConfig d = game::LoadInstallConfig(f);
    CHECK(d.found && d.game == "/opt/tod" && d.data == "/opt/tod" && d.user == "/home/x/.todi18n");

    {   // voice= is optional and survives a round trip; the per-user Linux paths follow XDG_*, then HOME
        game::InstallConfig v; v.game = "/g"; v.data = "/d"; v.user = "/d"; v.voice = "/usr/lib/todi18n/voice";
        CHECK(game::WriteInstallConfig(f, v));
        const game::InstallConfig w = game::LoadInstallConfig(f);
        CHECK(w.voice == v.voice && w.game == "/g");
        CHECK(game::LoadInstallConfig(dir / "missing.ini").voice.empty());
#ifndef _WIN32
        setenv("XDG_CONFIG_HOME", "/xdg/config", 1); setenv("XDG_DATA_HOME", "/xdg/data", 1);
        CHECK(game::UserConfigFile() == "/xdg/config/todi18n/todi18n.ini" && game::UserDataDir() == "/xdg/data/todi18n");
        unsetenv("XDG_CONFIG_HOME"); unsetenv("XDG_DATA_HOME"); setenv("HOME", "/home/x", 1);
        CHECK(game::UserConfigFile() == "/home/x/.config/todi18n/todi18n.ini" && game::UserDataDir() == "/home/x/.local/share/todi18n");
#endif
    }

    {   // %NAME% expansion: known variables are replaced, unknown ones and lone % stay
#ifdef _WIN32
        _putenv_s("TODI18N_TEST_DIR", "C:\\Users\\x");
#else
        setenv("TODI18N_TEST_DIR", "/home/x", 1);
#endif
        std::ofstream o(f, std::ios::binary | std::ios::trunc);
        o << "game=%TODI18N_TEST_DIR%/TOD\nuser=%NO_SUCH_VARIABLE_TODI18N%/a 100% sure\n";
    }
    const game::InstallConfig e = game::LoadInstallConfig(f);
#ifdef _WIN32
    CHECK(e.game == "C:\\Users\\x/TOD");
#else
    CHECK(e.game == "/home/x/TOD");
#endif
    CHECK(e.user == "%NO_SUCH_VARIABLE_TODI18N%/a 100% sure");

    fs::remove_all(dir);
    if (!fails) std::puts("install_config_test OK");
    return fails ? 1 : 0;
}
