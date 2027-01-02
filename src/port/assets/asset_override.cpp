#include "assets/asset_override.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#ifndef _WIN32
#include <cctype>
#include <mutex>
#include <unordered_map>
#endif

namespace port {

namespace {

std::string& Dir() {
    // Thread-safe first use: AssetStore's prefetch workers call AssetDir() (LoadOverride) while the main thread does. SetAssetDir runs once at start-up.
    static std::string dir = [] { const char* e = getenv("TOD_ASSET_DIR"); return std::string(e && *e ? e : ""); }();
    return dir;
}

std::atomic<int> g_hits{ 0 };  // AssetStore's prefetch threads look overrides up too

#ifndef _WIN32
// The game's tables use the original Windows capitalisation ("Sound\SE\COMMON\...", "Sound\Voice\..."), and Windows
// does not care. The release ships "sound/SE", "sound/voice", "sound/bgm", so on a case-sensitive file system a path
// that does not exist is matched component by component against the directory listing, ignoring case. Results
// (found or not) are cached; paths that exist as written cost one stat.
bool EqualsNoCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

std::string ResolveCase(const std::string& path) {
    namespace fs = std::filesystem;
    static std::mutex mutex;
    static std::unordered_map<std::string, std::string> cache;
    std::error_code ec;
    if (fs::exists(path, ec)) return path;
    std::lock_guard<std::mutex> lock(mutex);
    if (const auto hit = cache.find(path); hit != cache.end()) return hit->second;
    fs::path resolved;
    bool found = true;
    const fs::path in(path);
    if (in.has_root_path()) resolved = in.root_path();
    for (const fs::path& part : in.relative_path()) {
        if (part.empty()) continue;
        fs::path next = resolved / part;
        if (!fs::exists(next, ec)) {
            found = false;
            for (const auto& entry : fs::directory_iterator(resolved.empty() ? fs::path(".") : resolved, ec)) {
                if (EqualsNoCase(entry.path().filename().string(), part.string())) {
                    next = resolved / entry.path().filename();
                    found = true;
                    break;
                }
            }
            if (!found) break;
        }
        resolved = next;
    }
    return cache[path] = found ? resolved.string() : path;  // a miss keeps the original, so opening it fails as before
}
#endif

}  // namespace

const std::string& AssetDir() { return Dir(); }
std::string AssetDirSnapshot() { return Dir(); }

void SetAssetDir(const std::string& dir) {
    if (const char* e = getenv("TOD_ASSET_DIR"); e && *e) return;
    Dir() = dir;
}

std::string AssetOverride(const std::string& rel) {
    const std::string& dir = Dir();
    if (dir.empty()) return {};
    std::string r = rel;
    std::replace(r.begin(), r.end(), '\\', '/');
    std::filesystem::path p = std::filesystem::path(dir) / r;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return {};
    ++g_hits;
    return p.string();
}

int AssetOverrideHits() { return g_hits; }

std::string GamePath(const std::string& gameDir, const std::string& rel) {
    std::string p = gameDir;
    if (!p.empty() && p.back() != '/' && p.back() != '\\') p += '/';
    p += rel;
    std::replace(p.begin(), p.end(), '\\', '/');
#ifndef _WIN32
    return ResolveCase(p);
#else
    return p;
#endif
}

std::string SoundPath(const std::string& gameDir, const std::string& rel) {
    if (std::string o = AssetOverride(rel); !o.empty()) return o;
    return GamePath(gameDir, rel);
}

}  // namespace port
