// Learned prefetch plan: which texture files each scene asks for in its first frames, and which scene follows which.
// Pure logic (no GL, no threads): the game loop feeds it, the asset store's workers act on what it predicts.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace port {

class PrefetchPlan {
public:
    using Key = long long;   // a scene identity: game mode, chapter and which texture files are loaded (a lesson page, a stage section)
    static Key MakeKey(int mode, int chapter, const std::vector<unsigned char>& loadedFiles = {}) {
        unsigned long long h = 1469598103934665603ull;
        auto mix = [&](unsigned long long v) { h = (h ^ v) * 1099511628211ull; };
        mix(static_cast<unsigned>(mode)); mix(static_cast<unsigned>(chapter));
        for (size_t i = 0; i < loadedFiles.size(); ++i) if (loadedFiles[i]) mix(i + 1);
        return static_cast<Key>(h >> 1);   // non-negative: -1 means "no scene yet"
    }

    // A texture file the current scene asked for `sceneFrame` frames after it began. Only the early requests are learned.
    void Observe(Key scene, const std::string& file, int sceneFrame);
    // The scene changed from `from` to `to` (from < 0: the first). Returns the files worth decoding ahead during `to`:
    // the early files of its likeliest successors (seen at least twice, at most two of them), minus what `to` itself asked for.
    std::vector<std::string> Enter(Key from, Key to);

    bool Dirty() const { return dirty_; }
    bool Load(const std::string& path);
    bool Save(const std::string& path);

    static constexpr int kEarlyFrames = 240;
    static constexpr size_t kMaxFilesPerScene = 200;

private:
    std::map<Key, std::vector<std::string>> files_;   // in order of first request
    std::map<Key, std::map<Key, int>> next_;          // scene -> successor -> times seen
    bool dirty_ = false;
};

}  // namespace port
