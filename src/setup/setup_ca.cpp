// Windows Installer custom actions of the todi18n MSI (built from the same sources as todi18n-setup).
//   ResolvePaths           immediate: normalises GAMEDIR / INSTALLDIR / USERDATADIR and fills the defaults
//   CheckGameDirQuick      immediate: instant look (Tod_e.exe, file names and sizes), sets GameDirStatusOut only - the dialog calls it after Browse
//   RequireGameDir         immediate (install sequence): instant look at GAMEDIR, fails the install early (before the UAC prompt)
//   ExtendProgress         immediate (between InstallInitialize and InstallFinalize): reserves progress-bar ticks for the two actions below
//   VerifyGameFiles        deferred: full SHA-256 check of the original files, "Checking original game files: <file>", fails the install
//   BrowseFolder           immediate (from a dialog button): folder picker, starts at the property named by BROWSE_PROPERTY, answers in BROWSE_RESULT
//   MakeBank               deferred: typing_reference.bank + todi18n.ini into INSTALLDIR   (CustomActionData: game|install|user|appdata)
//   MakeBankRollback       deferred rollback: removes both again
//   RemoveUserData         deferred (uninstall, when the user agreed): the generated bank and the port's files in the user folder (install|user)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msi.h>
#include <msiquery.h>
#include <shobjidl.h>

#include <filesystem>
#include <string>
#include <vector>

#include "game/install_config.h"
#include "setup_core.h"

namespace fs = std::filesystem;

namespace {

std::wstring GetProp(MSIHANDLE h, const wchar_t* name) {
    DWORD n = 0;
    wchar_t empty[1] = L"";
    UINT r = MsiGetPropertyW(h, name, empty, &n);
    if (r != ERROR_MORE_DATA) return L"";
    std::wstring s(n + 1, L'\0');
    n = DWORD(s.size());
    if (MsiGetPropertyW(h, name, s.data(), &n) != ERROR_SUCCESS) return L"";
    s.resize(n);
    return s;
}
void SetProp(MSIHANDLE h, const wchar_t* name, const std::wstring& v) { MsiSetPropertyW(h, name, v.c_str()); }

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}

// Message to the installer log (and the UI as an error when `error`).
void Message(MSIHANDLE h, const std::wstring& text, bool error) {
    PMSIHANDLE rec = MsiCreateRecord(1);
    MsiRecordSetStringW(rec, 0, L"[1]");
    MsiRecordSetStringW(rec, 1, text.c_str());
    MsiProcessMessage(h, error ? INSTALLMESSAGE(INSTALLMESSAGE_ERROR | MB_OK | MB_ICONERROR) : INSTALLMESSAGE_INFO, rec);
}
// "C:\a\b\" for any of "C:\a\b", "\"C:\a\b\\\"", "C:/a/b/"; empty stays empty.
std::wstring Folder(std::wstring s) {
    while (!s.empty() && (s.front() == L'"' || s.front() == L' ')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L'"' || s.back() == L' ' || s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    if (s.empty()) return s;
    for (auto& c : s) if (c == L'/') c = L'\\';
    return s + L'\\';
}
std::wstring NoSlash(std::wstring s) {
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
}

constexpr uint64_t kMegabyte = 1 << 20;
constexpr uint32_t kBankSteps = 8;   // the log lines MakeBank writes

// Progress bar protocol (INSTALLMESSAGE_PROGRESS): 1 = action info, 2 = move forward, 3 = extend the total.  False when the user cancelled.
bool Progress(MSIHANDLE h, int kind, uint64_t a, uint64_t b = 0) {
    PMSIHANDLE rec = MsiCreateRecord(3);
    MsiRecordSetInteger(rec, 1, kind);
    MsiRecordSetInteger(rec, 2, int(a));
    MsiRecordSetInteger(rec, 3, int(b));
    return MsiProcessMessage(h, INSTALLMESSAGE_PROGRESS, rec) != IDCANCEL;
}
// The action text next to the bar; false when the user cancelled.
bool ActionText(MSIHANDLE h, const std::wstring& text) {
    PMSIHANDLE rec = MsiCreateRecord(1);
    MsiRecordSetStringW(rec, 1, text.c_str());
    return MsiProcessMessage(h, INSTALLMESSAGE_ACTIONDATA, rec) != IDCANCEL;
}

}  // namespace

extern "C" {

UINT __stdcall ResolvePaths(MSIHANDLE h) {
    // Order of preference: a value given (command line, dialog) > the folders of the last install (upgrade, repair, uninstall) > defaults.
    std::wstring game = Folder(GetProp(h, L"GAMEDIR"));
    if (game.empty()) game = Folder(GetProp(h, L"PREV_GAMEDIR"));
    std::wstring install = Folder(GetProp(h, L"INSTALLDIR"));
    std::wstring user = Folder(GetProp(h, L"USERDATADIR"));
    if (install.empty()) {
        const std::wstring prev = Folder(GetProp(h, L"PREV_INSTALLDIR"));
        install = !prev.empty() ? prev : Folder(GetProp(h, L"ProgramFiles64Folder")) + L"todi18n\\";   // C:\Program Files\todi18n
    }
    if (user.empty()) {
        const std::wstring prev = Folder(GetProp(h, L"PREV_USERDATADIR"));
        user = !prev.empty() ? prev : Folder(GetProp(h, L"AppDataFolder")) + L"todi18n\\";   // %APPDATA%\todi18n
    }
    SetProp(h, L"GAMEDIR", game);
    SetProp(h, L"INSTALLDIR", install);
    SetProp(h, L"USERDATADIR", user);
    return ERROR_SUCCESS;
}

UINT __stdcall CheckGameDirQuick(MSIHANDLE h) {
    const std::wstring dir = Folder(GetProp(h, L"GAMEDIR"));
    std::wstring status;
    bool quickOk = false;
    std::error_code ec;
    if (dir.empty()) status = L"Choose the folder that contains Tod_e.exe.";
    else if (!fs::is_directory(fs::path(dir), ec)) status = L"This folder does not exist.";
    else if (!fs::is_regular_file(fs::path(dir) / L"Tod_e.exe", ec)) status = L"Tod_e.exe was not found in this folder.";
    else {
        const setup::VerifyResult r = setup::VerifyGameDir(fs::path(dir), true, setup::Log());
        quickOk = r.Ok();
        status = quickOk ? L"Tod_e.exe and all game files found. The files are checked in full during the installation."
                         : L"Some game files are missing or have a different size. " + Wide(r.Summary());
    }
    SetProp(h, L"GameDirQuickOk", quickOk ? L"1" : L"");
    SetProp(h, L"GameDirStatusOut", status);   // the dialog copies it into GameDirStatus with a control event (a CA's own property change does not repaint controls)
    return ERROR_SUCCESS;
}

UINT __stdcall RequireGameDir(MSIHANDLE h) {
    // The silent path: the same instant look the dialog takes (the full check is the VerifyGameFiles action of the install itself).
    CheckGameDirQuick(h);
    if (GetProp(h, L"GameDirQuickOk") == L"1") return ERROR_SUCCESS;
    Message(h, L"todi18n cannot be installed: GAMEDIR must name an unmodified US install of The Typing of the Dead. " + GetProp(h, L"GameDirStatusOut"), true);
    return ERROR_INSTALL_FAILURE;
}

UINT __stdcall ExtendProgress(MSIHANDLE h) {
    // one tick per megabyte of original files (the SHA-256 check), plus one per step of the bank creation
    const uint64_t ticks = (setup::ManifestTotalBytes() + kMegabyte - 1) / kMegabyte + kBankSteps;
    Progress(h, 3, ticks);
    return ERROR_SUCCESS;
}

UINT __stdcall VerifyGameFiles(MSIHANDLE h) {
    const fs::path game = NoSlash(GetProp(h, L"CustomActionData"));
    const uint64_t planned = (setup::ManifestTotalBytes() + kMegabyte - 1) / kMegabyte;
    Progress(h, 1, 0, 0);   // no automatic movement: the ticks below are reported by hand
    uint64_t done = 0, previous = 0, reported = 0;
    const auto before = [&](const setup::ManifestEntry& e) {
        done += previous;
        previous = e.size;
        if (done / kMegabyte > reported) {
            const uint64_t ticks = done / kMegabyte - reported;
            reported += ticks;
            if (!Progress(h, 2, ticks)) return false;
        }
        std::wstring name = Wide(e.path);
        for (auto& c : name) if (c == L'/') c = L'\\';
        return ActionText(h, name);
    };
    const setup::VerifyResult r = setup::VerifyGameDir(game, false, setup::Log(), before, true);
    if (r.cancelled) return ERROR_INSTALL_USEREXIT;
    if (!r.Ok()) {
        Message(h, L"todi18n cannot be installed: the original game files are not an unmodified US install of The Typing of the Dead. " + Wide(r.Summary()), true);
        return ERROR_INSTALL_FAILURE;
    }
    if (planned > reported) Progress(h, 2, planned - reported);
    return ERROR_SUCCESS;
}

UINT __stdcall BrowseFolder(MSIHANDLE h) {
    const std::wstring property = GetProp(h, L"BROWSE_PROPERTY");
    if (property.empty()) return ERROR_SUCCESS;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        const std::wstring title = GetProp(h, L"BROWSE_TITLE");
        if (!title.empty()) dialog->SetTitle(title.c_str());
        const std::wstring current = NoSlash(GetProp(h, property.c_str()));
        IShellItem* start = nullptr;
        if (!current.empty() && SUCCEEDED(SHCreateItemFromParsingName(current.c_str(), nullptr, IID_PPV_ARGS(&start)))) {
            dialog->SetFolder(start);
            start->Release();
        }
        if (SUCCEEDED(dialog->Show(GetForegroundWindow()))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    SetProp(h, L"BROWSE_RESULT", Folder(path));   // the button copies it into the target property with a control event
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return ERROR_SUCCESS;
}

UINT __stdcall MakeBank(MSIHANDLE h) {
    // CustomActionData: game|install|user|appdata (folders with a trailing backslash)
    const std::wstring data = GetProp(h, L"CustomActionData");
    std::wstring part[4];
    size_t from = 0;
    for (int i = 0; i < 4; ++i) {
        const size_t bar = data.find(L'|', from);
        part[i] = data.substr(from, bar == std::wstring::npos ? std::wstring::npos : bar - from);
        from = bar == std::wstring::npos ? data.size() : bar + 1;
    }
    const fs::path game = NoSlash(part[0]), install = NoSlash(part[1]), user = NoSlash(part[2]);
    if (game.empty() || install.empty()) { Message(h, L"MakeBank: missing folders", true); return ERROR_INSTALL_FAILURE; }
    std::error_code ec;
    fs::create_directories(install, ec);
    Progress(h, 1, 0, 0);
    std::string err;
    const auto log = [&](const std::string& s) {   // one line per step: shown next to the bar and moves it by one tick
        Message(h, L"mkbank: " + Wide(s), false);
        ActionText(h, Wide(s));
        Progress(h, 2, 1);
    };
    if (!setup::MakeBank(game, install / L"typing_reference.bank", &err, log)) {
        Message(h, L"Cannot create typing_reference.bank: " + Wide(err), true);
        return ERROR_INSTALL_FAILURE;
    }
    // todi18n.ini beside the executable tells the port where everything is
    game::InstallConfig cfg;
    cfg.game = Utf8(game.wstring());
    cfg.data = Utf8(install.wstring());
    // the default user folder is written as %APPDATA%\todi18n: a machine-wide install serves every Windows user, each with their own data
    const fs::path defaultUser = NoSlash(part[3] + L"todi18n");
    cfg.user = (!part[3].empty() && _wcsicmp(user.c_str(), defaultUser.c_str()) == 0) ? std::string("%APPDATA%\\todi18n") : Utf8(user.wstring());
    if (!game::WriteInstallConfig(install / L"todi18n.ini", cfg)) {
        Message(h, L"Cannot write todi18n.ini in " + install.wstring(), true);
        return ERROR_INSTALL_FAILURE;
    }
    return ERROR_SUCCESS;
}

UINT __stdcall MakeBankRollback(MSIHANDLE h) {
    const std::wstring data = GetProp(h, L"CustomActionData");
    const size_t first = data.find(L'|'), second = first == std::wstring::npos ? first : data.find(L'|', first + 1);
    if (first == std::wstring::npos || second == std::wstring::npos) return ERROR_SUCCESS;
    const fs::path install = NoSlash(data.substr(first + 1, second - first - 1));
    std::error_code ec;
    fs::remove(install / L"typing_reference.bank", ec);
    fs::remove(install / L"todi18n.ini", ec);
    return ERROR_SUCCESS;
}

UINT __stdcall RemoveUserData(MSIHANDLE h) {
    // CustomActionData: install|user.  Only files the port itself writes are touched: the user may have picked a shared folder.
    const std::wstring data = GetProp(h, L"CustomActionData");
    const size_t bar = data.find(L'|');
    if (bar == std::wstring::npos) return ERROR_SUCCESS;
    const fs::path install = NoSlash(data.substr(0, bar)), user = NoSlash(data.substr(bar + 1));
    std::error_code ec;
    if (!install.empty()) fs::remove(install / L"typing_reference.bank", ec);
    if (!user.empty() && fs::is_directory(user, ec)) {
        std::vector<fs::path> doomed;   // todi18n_save.bin + .typing.profile / .typing.drill / .typing.lang-<code>.json / ..., todi18n_settings.ini
        for (const auto& e : fs::directory_iterator(user, ec)) {
            const std::wstring name = e.path().filename().wstring();
            if (e.is_regular_file(ec) && (name.rfind(L"todi18n_save.bin", 0) == 0 || name == L"todi18n_settings.ini")) doomed.push_back(e.path());
        }
        for (const fs::path& f : doomed) fs::remove(f, ec);
    }
    return ERROR_SUCCESS;
}

}  // extern "C"
