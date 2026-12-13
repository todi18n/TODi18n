// todi18n-setup: the installer's command-line tool (also usable by hand).
//   todi18n-setup verify GAMEDIR [--quick]       check GAMEDIR against the manifest of the pristine US install (exit 0 = all files match)
//   todi18n-setup mkbank GAMEDIR OUT.bank        write typing_reference.bank for GAMEDIR
//   todi18n-setup sha256 FILE                    hash a file
//   todi18n-setup setup GAMEDIR                  Linux (.deb): verify GAMEDIR, write the bank to ~/.local/share/todi18n and the per-user
//                                                ~/.config/todi18n/todi18n.ini (the first-run step of the `todi18n` launcher)
#include <cstdio>
#include <fstream>
#include <string>

#include "setup_core.h"
#include "sha256.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "game/install_config.h"
#endif

#ifndef _WIN32
// Linux: the per-user half of the installation.  The shared files (todi18n, lang/, scenes/, voice/) sit next to this program.
static int SetupUser(const std::filesystem::path& gameArg) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path game = fs::weakly_canonical(gameArg, ec);
    const fs::path ini = game::UserConfigFile(), data = game::UserDataDir();
    if (ini.empty() || data.empty()) { std::fprintf(stderr, "setup: HOME is not set\n"); return 1; }
    const auto log = [](const std::string& s) { std::fprintf(stderr, "%s\n", s.c_str()); std::fflush(stderr); };
    std::fprintf(stderr, "Checking the original game files in %s (this takes a minute)\n", game.c_str());
    const setup::VerifyResult r = setup::VerifyGameDir(game, false, log, {}, true);
    if (!r.Ok()) { std::fprintf(stderr, "%s\n", r.Summary().c_str()); return 1; }
    fs::create_directories(data, ec);
    fs::create_directories(ini.parent_path(), ec);
    if (ec) { std::fprintf(stderr, "setup: cannot create %s: %s\n", data.c_str(), ec.message().c_str()); return 1; }
    std::fprintf(stderr, "Generating typing_reference.bank\n");
    const fs::path bank = data / "typing_reference.bank", tmp = data / "typing_reference.bank.tmp";
    std::string err;
    if (!setup::MakeBank(game, tmp, &err, log)) { fs::remove(tmp, ec); std::fprintf(stderr, "setup: %s\n", err.c_str()); return 1; }
    fs::rename(tmp, bank, ec);
    if (ec) { std::fprintf(stderr, "setup: cannot write %s: %s\n", bank.c_str(), ec.message().c_str()); return 1; }
    game::InstallConfig c;
    c.game = game.string(); c.data = data.string(); c.user = data.string();
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && fs::is_directory(self.parent_path() / "voice")) c.voice = (self.parent_path() / "voice").string();
    if (!game::WriteInstallConfig(ini, c)) { std::fprintf(stderr, "setup: cannot write %s\n", ini.c_str()); return 1; }
    std::fprintf(stderr, "Done: %s\n", ini.c_str());
    return 0;
}
#endif

static int Run(const std::vector<std::filesystem::path>& a) {
    const auto log = [](const std::string& s) { std::fprintf(stderr, "%s\n", s.c_str()); std::fflush(stderr); };
    if (a.size() >= 3 && a[1] == "verify") {
        const bool quick = a.size() > 3 && a[3] == "--quick";
        const setup::VerifyResult r = setup::VerifyGameDir(a[2], quick, quick ? setup::Log() : log);
        std::printf("%s\n", r.Summary().c_str());
        return r.Ok() ? 0 : 1;
    }
    if (a.size() == 4 && a[1] == "mkbank") {
        std::string err;
        if (!setup::MakeBank(a[2], a[3], &err, log)) { std::fprintf(stderr, "mkbank: %s\n", err.c_str()); return 1; }
        return 0;
    }
    if (a.size() == 3 && a[1] == "sha256") {
        std::ifstream in(a[2], std::ios::binary);
        if (!in) { std::fprintf(stderr, "cannot read file\n"); return 1; }
        setup::Sha256 h;
        char buf[1 << 16];
        while (in) { in.read(buf, sizeof buf); h.Update(reinterpret_cast<const uint8_t*>(buf), size_t(in.gcount())); }
        std::printf("%s\n", h.Hex().c_str());
        return 0;
    }
#ifndef _WIN32
    if (a.size() == 3 && a[1] == "setup") return SetupUser(a[2]);
#endif
    std::fprintf(stderr, "usage: todi18n-setup verify GAMEDIR [--quick] | mkbank GAMEDIR OUT.bank | sha256 FILE | setup GAMEDIR (Linux)\n");
    return 2;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    std::vector<std::filesystem::path> a;
    for (int i = 0; i < argc; ++i) a.emplace_back(argv[i]);
    return Run(a);
}
#else
int main(int argc, char** argv) {
    std::vector<std::filesystem::path> a;
    for (int i = 0; i < argc; ++i) a.emplace_back(argv[i]);
    return Run(a);
}
#endif
