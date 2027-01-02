#include "render/prefetch_plan.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace port {

void PrefetchPlan::Observe(Key scene, const std::string& file, int sceneFrame) {
    if (sceneFrame > kEarlyFrames || file.empty()) return;
    auto& list = files_[scene];
    if (list.size() >= kMaxFilesPerScene || std::find(list.begin(), list.end(), file) != list.end()) return;
    list.push_back(file);
    dirty_ = true;
}

std::vector<std::string> PrefetchPlan::Enter(Key from, Key to) {
    if (from >= 0 && from != to) {
        ++next_[from][to];
        dirty_ = true;
    }
    std::vector<std::string> out;
    auto it = next_.find(to);
    if (it == next_.end()) return out;
    std::vector<std::pair<int, Key>> ranked;
    for (const auto& [succ, n] : it->second)
        if (n >= 2 && succ != to) ranked.push_back({n, succ});
    std::sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    if (ranked.size() > 2) ranked.resize(2);
    const auto own = files_.find(to);
    for (const auto& [n, succ] : ranked) {
        auto f = files_.find(succ);
        if (f == files_.end()) continue;
        for (const std::string& name : f->second)
            if ((own == files_.end() || std::find(own->second.begin(), own->second.end(), name) == own->second.end()) &&
                std::find(out.begin(), out.end(), name) == out.end())
                out.push_back(name);
    }
    return out;
}

// Text format: "S <scene> <file> <file>..." and "N <from> <to> <count>", one per line.
bool PrefetchPlan::Load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    files_.clear();
    next_.clear();
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string tag;
        s >> tag;
        if (tag == "S") {
            Key k;
            if (!(s >> k)) continue;
            auto& list = files_[k];
            std::string f;
            while (s >> f && list.size() < kMaxFilesPerScene) list.push_back(f);
        } else if (tag == "N") {
            Key a, b;
            int n;
            if (s >> a >> b >> n) next_[a][b] = n;
        }
    }
    dirty_ = false;
    return true;
}

bool PrefetchPlan::Save(const std::string& path) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    for (const auto& [k, list] : files_) {
        out << "S " << k;
        for (const auto& f : list) out << ' ' << f;
        out << '\n';
    }
    for (const auto& [a, m] : next_)
        for (const auto& [b, n] : m) out << "N " << a << ' ' << b << ' ' << n << '\n';
    dirty_ = !out.good();
    return out.good();
}

}  // namespace port
