#pragma once
// The installer's logic, shared by the console tool (todi18n-setup) and the Windows Installer custom-action DLL.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace setup {

struct ManifestEntry { const char* path; uint64_t size; const char* sha256; };
const std::vector<ManifestEntry>& Manifest();   // the pristine US install, from asset_manifest.inc

// Progress / log text (one line each); may be empty.
using Log = std::function<void(const std::string&)>;

struct VerifyResult {
    bool cancelled = false;   // the progress callback asked to stop
    size_t checked = 0;
    std::vector<std::string> missing, wrongSize, wrongHash;   // relative paths
    bool Ok() const { return missing.empty() && wrongSize.empty() && wrongHash.empty(); }
    std::string Summary() const;                              // a few lines for a message box
};
// Checks gameDir against the manifest.  `quick` skips the SHA-256 of files whose size matches (the dialog's first look).
// `before` is called with each manifest entry just before it is checked (return false to cancel); `failFast` stops at the first problem.
using FileProgress = std::function<bool(const ManifestEntry&)>;
VerifyResult VerifyGameDir(const std::filesystem::path& gameDir, bool quick, const Log& log, const FileProgress& before = {}, bool failFast = false);
uint64_t ManifestTotalBytes();

// Writes typing_reference.bank (format TOTDREF1 v6) for the pristine folder gameDir.  Byte-identical to tools/import_typing_reference.py.
bool MakeBank(const std::filesystem::path& gameDir, const std::filesystem::path& out, std::string* error, const Log& log);

}  // namespace setup
