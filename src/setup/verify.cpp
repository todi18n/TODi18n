#include <fstream>

#include "setup_core.h"
#include "sha256.h"

namespace setup {

static const ManifestEntry kManifest[] = {
#include "asset_manifest.inc"
};

const std::vector<ManifestEntry>& Manifest() {
    static const std::vector<ManifestEntry> all(std::begin(kManifest), std::end(kManifest));
    return all;
}

std::string VerifyResult::Summary() const {
    std::string s = std::to_string(missing.size()) + " missing, " + std::to_string(wrongSize.size() + wrongHash.size()) + " changed of " +
                    std::to_string(Manifest().size()) + " files.";
    const auto list = [&](const char* title, const std::vector<std::string>& v) {
        if (v.empty()) return;
        s += std::string("\n") + title + ": ";
        for (size_t i = 0; i < v.size() && i < 3; ++i) s += (i ? ", " : "") + v[i];
        if (v.size() > 3) s += ", ... (" + std::to_string(v.size()) + ")";
    };
    list("Missing", missing);
    list("Different size", wrongSize);
    list("Different content", wrongHash);
    return s;
}

static std::filesystem::path Rel(const char* p) { return std::filesystem::path(std::u8string(p, p + std::char_traits<char>::length(p))); }

uint64_t ManifestTotalBytes() {
    uint64_t total = 0;
    for (const ManifestEntry& e : Manifest()) total += e.size;
    return total;
}

VerifyResult VerifyGameDir(const std::filesystem::path& gameDir, bool quick, const Log& log, const FileProgress& before, bool failFast) {
    VerifyResult r;
    std::vector<char> buf(1 << 20);
    size_t index = 0;
    for (const ManifestEntry& e : Manifest()) {
        ++index;
        if (failFast && !r.Ok()) break;
        if (before && !before(e)) { r.cancelled = true; break; }
        const std::filesystem::path file = gameDir / Rel(e.path);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec)) { r.missing.push_back(e.path); continue; }
        if (std::filesystem::file_size(file, ec) != e.size) { r.wrongSize.push_back(e.path); continue; }
        ++r.checked;
        if (quick) continue;
        std::ifstream in(file, std::ios::binary);
        Sha256 h;
        while (in) {
            in.read(buf.data(), std::streamsize(buf.size()));
            h.Update(reinterpret_cast<const uint8_t*>(buf.data()), size_t(in.gcount()));
        }
        if (h.Hex() != e.sha256) r.wrongHash.push_back(e.path);
        if (log && index % 250 == 0) log("verified " + std::to_string(index) + " of " + std::to_string(Manifest().size()));
    }
    return r;
}

}  // namespace setup
