// Android: finds the user's pristine game folder (a USB stick or shared storage), checks it and generates typing_reference.bank on the
// device, so that nothing has to be pushed with adb (docs/ANDROID-INSTALL.md).  Called from main() in play.cpp before anything else starts.
#include "android_data.h"

#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_timer.h>
#include <jni.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "setup_core.h"
#include "sha256.h"

namespace fs = std::filesystem;

namespace {

// ---- TodActivity.showStatus / hideStatus: a full-screen text over the (still empty) SDL surface ----
void CallActivityString(const char* name, const char* text) {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) return;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = cls ? env->GetMethodID(cls, name, text ? "(Ljava/lang/String;)V" : "()V") : nullptr;
    if (method) {
        if (text) {
            jstring s = env->NewStringUTF(text);
            env->CallVoidMethod(activity, method, s);
            env->DeleteLocalRef(s);
        } else {
            env->CallVoidMethod(activity, method);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (cls) env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
}
void Status(const std::string& text) { CallActivityString("showStatus", text.c_str()); }

std::atomic<int> g_permission{-1};
void SDLCALL OnPermission(void*, const char*, bool granted) { g_permission = granted ? 1 : 0; }

bool HasGame(const fs::path& d) {
    std::error_code ec;
    return fs::exists(d / "Tod_e.exe", ec) && fs::exists(d / "evt" / "comevtbl.bin", ec);
}

std::string ReadFirstLine(const fs::path& f) {
    std::ifstream in(f);
    std::string s;
    std::getline(in, s);
    return s;
}

void Fail(const std::string& message) {
    CallActivityString("hideStatus", nullptr);
    fprintf(stderr, "%s\n", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "todi18n", message.c_str(), nullptr);
}

using Clock = std::chrono::steady_clock;

// Copies one manifest file from the source folder to dest (through a .tmp file), hashing the bytes as they are read: the copy is the check.
// Returns "" on success or a message.  `done` counts the bytes copied so far (for the percentage).
std::string CopyChecked(const fs::path& from, const fs::path& to, const setup::ManifestEntry& e, uint64_t& done, const std::function<void()>& tick) {
    std::error_code ec;
    if (!fs::is_regular_file(from, ec)) return std::string("Missing: ") + e.path;
    if (fs::file_size(from, ec) != e.size) return std::string("Different size: ") + e.path;
    fs::create_directories(to.parent_path(), ec);
    const fs::path tmp = to.string() + ".tmp";
    {
        std::ifstream in(from, std::ios::binary);
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return "Cannot write " + tmp.string();
        setup::Sha256 h;
        std::vector<char> buf(1 << 20);
        while (in) {
            in.read(buf.data(), std::streamsize(buf.size()));
            const size_t n = size_t(in.gcount());
            if (!n) break;
            h.Update(reinterpret_cast<const uint8_t*>(buf.data()), n);
            out.write(buf.data(), std::streamsize(n));
            done += n;
            tick();
        }
        out.flush();
        if (!out) { out.close(); fs::remove(tmp, ec); return "Cannot write " + to.string() + " (is the device full?)"; }
        if (h.Hex() != e.sha256) { out.close(); fs::remove(tmp, ec); return std::string("Different content: ") + e.path; }
    }
    fs::rename(tmp, to, ec);
    return ec ? "Cannot write " + to.string() + ": " + ec.message() : "";
}

}  // namespace

bool AndroidPrepareData(const fs::path& filesDir, const fs::path& internalDir, game::InstallConfig& c) {
    std::error_code ec;
    c.user = (internalDir / "user").string();

    // 1. A game folder pushed with adb (game/ in the app's files folder, bank included) is used as it is.
    const fs::path pushed = filesDir / "game";
    if (HasGame(pushed) && fs::exists(pushed / "typing_reference.bank", ec)) {
        c.game = c.data = pushed.string();
        return true;
    }

    // 2. Reading a removable volume or shared storage needs the storage permission (the manifest targets API 29 with legacy storage).
    SDL_RequestAndroidPermission("android.permission.READ_EXTERNAL_STORAGE", OnPermission, nullptr);
    for (int waited = 0; g_permission < 0 && waited < 1200; ++waited) {   // the system dialog: up to two minutes
        if (waited == 5) Status("todi18n needs access to the storage to read the game files.\nPlease allow it.");
        SDL_Delay(100);
    }
    if (g_permission == 0) fprintf(stderr, "storage permission denied\n");

    // 3. Where is the game? TodActivity wrote the volume roots (the internal storage and every USB / SD volume) to volumes.txt.
    std::vector<fs::path> roots;
    {
        std::ifstream in(internalDir / "volumes.txt");
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) roots.emplace_back(line);
    }
    fs::path source;
    std::string searched;
    for (const fs::path& r : roots)
        for (const char* sub : {"", "game", "TOD", "tod"}) {
            const fs::path d = *sub ? r / sub : r;
            searched += "\n  " + d.string();
            if (source.empty() && HasGame(d)) source = d;
        }
    if (source.empty()) {
        Fail("The game files were not found.\n\nCopy the folder with Tod_e.exe (your own US install of The Typing of the Dead) to a USB stick or to the "
             "device, into a folder named TOD or game, and start todi18n again.\n\nSearched:" + searched +
             (g_permission == 0 ? "\n\nThe storage permission was not granted: allow it in the app settings." : ""));
        return false;
    }
    fprintf(stderr, "Game folder: %s\n", source.c_str());

    // 4. The needed files are copied from the stick into the app's own folder (the stick can then be unplugged). Every file is hashed while it is
    //    copied, so the copy is also the check against the pristine US install; the bank is generated from the copy and written last.
    //    A file that is already there with the right size is skipped, so an interrupted first start continues where it stopped.
    const auto log = [](const std::string& s) { fprintf(stderr, "%s\n", s.c_str()); };
    const uint64_t total = setup::ManifestTotalBytes();
    uint64_t done = 0;
    auto last = Clock::now() - std::chrono::seconds(1);
    std::string current;
    const auto tick = [&] {
        if (Clock::now() - last < std::chrono::milliseconds(250)) return;
        last = Clock::now();
        Status("Copying the game files (first start only)\n" + std::to_string(done * 100 / (total ? total : 1)) + " %\n" + current);
    };
    for (const setup::ManifestEntry& e : setup::Manifest()) {
        current = e.path;
        const fs::path to = pushed / fs::path(std::u8string(e.path, e.path + std::char_traits<char>::length(e.path)));
        if (fs::is_regular_file(to, ec) && fs::file_size(to, ec) == e.size) { done += e.size; continue; }
        const std::string err = CopyChecked(source / fs::path(std::u8string(e.path, e.path + std::char_traits<char>::length(e.path))), to, e, done, tick);
        if (!err.empty()) {
            Fail("The game folder is not an unchanged US install of The Typing of the Dead:\n" + source.string() + "\n\n" + err);
            return false;
        }
    }
    // Optional extras of the user's folder (translated spoken lines): copied as they are.
    if (fs::is_directory(source / "voice", ec)) {
        Status("Copying the voice lines");
        fs::copy(source / "voice", pushed / "voice", fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) fprintf(stderr, "voice lines: %s\n", ec.message().c_str());
    }
    Status("Preparing the game data (first start only)");
    const fs::path bank = pushed / "typing_reference.bank", tmp = pushed / "typing_reference.bank.tmp";
    std::string err;
    if (!setup::MakeBank(pushed, tmp, &err, log)) {
        fs::remove(tmp, ec);
        Fail("Preparing the game data failed: " + err);
        return false;
    }
    fs::rename(tmp, bank, ec);
    if (ec) { Fail("Cannot write " + bank.string() + ": " + ec.message()); return false; }
    fs::remove_all(internalDir / "data", ec);   // the bank of the earlier version, which read the stick on every start
    CallActivityString("hideStatus", nullptr);
    c.game = c.data = pushed.string();
    return true;
}
