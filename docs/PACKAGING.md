# Packaging: the Windows installer (MSI) and the Linux package (.deb)

The MSI is described first; the `.deb` follows at the end ([Linux: the .deb package](#linux-the-deb-package)).

`todi18n.msi` installs the port next to (or apart from) an existing US installation of The Typing of the Dead. It never modifies that
installation. The package is built with the [WiX Toolset](https://wixtoolset.org/) v7 (x64, per machine: Windows asks for administrator rights).

## What the installer does

1. Asks for the folder with `Tod_e.exe` (**required**). The wizard only takes an instant look (the files exist and have the right sizes).
2. First step of the installation itself: **"Checking original game files: <file>"**. Every original file is checked against a SHA-256 manifest
   (2810 files); the status line names the file being checked and the progress bar moves with it. Anything missing or different fails the installation
   before a single file is written; the message names the file.
3. Installs the port (`todi18n.exe`, `lang\`, `scenes\`, the shipped voice lines in `voice\`) into the **installation folder**.
   Default: `C:\Program Files\todi18n`.
4. Generates `typing_reference.bank` from the original files into the installation folder (about half a minute) and writes `todi18n.ini`.
5. Creates the **user data folder** (saves, settings, edited word lists). Default: `%APPDATA%\todi18n` of the installing user; the port itself
   creates it for every other Windows user at their first start (see `todi18n.ini`).
6. Adds a Start menu shortcut that starts the game with `--fullscreen` (Alt+Enter / F11 still toggle a window).

The wizard starts with a license page (a notice, `LICENSE` and `THIRD_PARTY_NOTICES.txt`, turned into RTF by `build-installer.ps1`) and every page, including the
end, cancel and error pages, carries the banner `installer/banner.bmp` (555 x 96 px, about 59 dialog units). The banner is only embedded in the MSI as a
bitmap; it is not installed. It is a picture of the game's title card with the lettering replaced by "TODi18n" (letters rendered once from Caslon Antique Bold,
whose licence forbids shipping the font), made in a throw-away worktree; the game's own title card is unchanged.

## Properties

All of them can be given on the command line; none is needed in the UI except the game folder.

| Property | Meaning | Default |
| --- | --- | --- |
| `GAMEDIR` | folder with `Tod_e.exe` of an unmodified US install (read only) | none, **required** |
| `INSTALLDIR` | where the port and the generated bank go | `C:\Program Files\todi18n` |
| `USERDATADIR` | saves, settings, word-list edits | `%APPDATA%\todi18n` |
| `REMOVEUSERDATA=1` | uninstall only: also delete the user's data and the generated bank | keep (the wizard asks) |

```text
msiexec /i todi18n.msi /qn GAMEDIR="D:\Games\TOD"                           silent (from an elevated prompt), every other value default
msiexec /i todi18n.msi /qn GAMEDIR="D:\Games\TOD" INSTALLDIR="D:\todi18n" USERDATADIR="D:\todi18n-data" /l*v install.log
msiexec /i todi18n.msi                                                       the wizard
msiexec /x todi18n.msi /qn REMOVEUSERDATA=1                                 silent uninstall that also deletes the user's data
```

A silent install fails (error 1603, message in the log) when `GAMEDIR` is missing or does not verify.

## The wizard

One page: the game folder (edit box, **Browse...**, result of the check) and **Install**. **Advanced...** opens a second page with the
installation folder and the user data folder, each with its own **Browse...**. Browse opens the standard Windows folder picker, which
has **Make New Folder**. Uninstalling asks "Remove your data too?": *Delete my data* removes the port's files in the user folder
(`todi18n_save.bin*`, which includes the language `.json` files, and `todi18n_settings.ini`) and the generated `typing_reference.bank`; *Keep my data*
leaves them. Other files in the user folder are never touched, and an upgrade never deletes anything.

## `todi18n.ini`

Written next to `todi18n.exe`; the port reads it at start-up (`src/game/install_config.h`):

```ini
[paths]
game=D:\Games\TOD            original files (Tod_e.exe, cam coli evt mot pol sound tex word)
data=D:\todi18n              typing_reference.bank and voice\
user=%APPDATA%\todi18n      %NAME% is expanded when the port starts; an explicit USERDATADIR is written as it is
```

Without the file the port behaves as before: first argument or `game\` above the executable, files in the working directory.

## Tools

`todi18n-setup` (CMake target, also used by the installer's custom actions, `src/setup/`):

```text
todi18n-setup verify GAMEDIR [--quick]    compare with the manifest (exit 0 = identical); --quick checks names and sizes only
todi18n-setup mkbank GAMEDIR OUT.bank     write typing_reference.bank (C++ port of tools/import_typing_reference.py)
todi18n-setup sha256 FILE
```

`mkbank` output is byte-identical to the Python importer's (checked on Linux and Windows against `game/typing_reference.bank`). After changing the
importer or the manifest of resources, regenerate `src/setup/asset_manifest.inc` and `src/setup/bank_resources.inc` with
`python3 -I tools/make_asset_manifest.py PRISTINE_TOD_DIR`.

## Building the MSI

On Windows (the Linux build of the WiX tool cannot create packages):

```powershell
dotnet tool install --global wix
wix eula accept wix7                      # read https://wixtoolset.org/osmf/ first
wix extension add -g WixToolset.UI.wixext
wix extension add -g WixToolset.Firewall.wixext      # the network-play firewall rules

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DTOD_ALLOW_64BIT=ON     # from an x64 Visual Studio prompt
cmake --build build --target todi18n todi18n_ca todi18n-setup
installer\build-installer.ps1 -BuildDir build -VoiceDir <folder holding de\org\*.wav, e.g. game\voice> -Version 0.3.0 -Output todi18n.msi
```

`installer\todi18n.wxs` is the package, `installer\ui.wxs` the wizard, `src/setup/setup_ca.cpp` the custom actions (path defaults, verification,
folder picker, the deferred bank + `todi18n.ini` creation with rollback, the data removal). The voice lines are generated files that are not in git
(`game/voice`), so the build takes them from `-VoiceDir`.

## Notes for changes to the wizard

- A custom action's own property change does not repaint dialog controls. Actions answer in scratch properties (`BROWSE_RESULT`, `GameDirStatusOut`)
  and the buttons copy them with `Publish Property` (that is a control event and does repaint).
- `NewDialog` to the dialog that is already open is error 2856; refresh with a property event instead.
- The full SHA-256 check (about 570 MB) must not run in a dialog: it blocks the window. The wizard only uses the instant name-and-size check
  (`CheckGameDirQuick`); the full check is the deferred action `VerifyGameFiles`. `ExtendProgress` reserves one progress tick per MB of original
  files (+8 for the bank steps), the actions report their file / step with ACTIONDATA messages (`ProgressText` in `ui.wxs` holds the templates).
- The installer log (`msiexec /i todi18n.msi /l*v install.log`) names the failing dialog, control or custom action.

## Not done yet

- x64 only (no x86 package); no code signing; English only; the Start menu shortcut is the only entry point.
- The deferred actions run as the system account (they write into Program Files): a game folder on a mapped network drive is not readable for them.

## Linux: the .deb package

`todi18n_VERSION_ARCH.deb` (amd64 or arm64; Debian, Ubuntu, Mint, Raspberry Pi OS) installs the port system-wide. Like the MSI it never modifies the
user's copy of the original game and it checks every original file against the same SHA-256 manifest. Unlike the MSI the game-specific work is **per user**
and happens at the first start, because a package cannot ask questions and the bank, saves and settings belong to a user.

```text
sudo apt install ./todi18n_0.3.0_amd64.deb      installs the shared files (apt pulls the few dependencies)
todi18n                                          first start: asks for the game folder, checks it, prepares the user data, then plays
todi18n --setup [GAMEDIR]                        run the setup again (game folder moved, or a damaged bank); GAMEDIR skips the question
sudo apt remove todi18n                          removes the program; ~/.config/todi18n and ~/.local/share/todi18n stay (delete them by hand)
```

| What | Where |
| --- | --- |
| program, `lang/`, `scenes/`, shipped voice lines, `todi18n-setup` | `/usr/lib/todi18n/` (the port runs from there; `/proc/self/exe` finds it) |
| launcher (first-run setup, then starts the port) | `/usr/bin/todi18n` (`installer/linux/todi18n`, POSIX sh) |
| menu entry (starts with `--fullscreen`), icon | `/usr/share/applications/todi18n.desktop`, `/usr/share/icons/hicolor/256x256/apps/todi18n.png` |
| `LICENSE`, `THIRD_PARTY_NOTICES.txt` | `/usr/share/doc/todi18n/` |
| per-user `todi18n.ini` | `$XDG_CONFIG_HOME/todi18n/todi18n.ini` (default `~/.config/todi18n/`) |
| generated `typing_reference.bank`, saves, settings, word-list edits | `$XDG_DATA_HOME/todi18n/` (default `~/.local/share/todi18n/`) |

The first-run setup is `todi18n-setup setup GAMEDIR`: full SHA-256 check of GAMEDIR (a missing or changed file stops it and names the file), the bank
written next to the user's data (to a temporary file, renamed at the end), then the ini: `game=` (read only), `data=` and `user=` (the data folder) and
`voice=/usr/lib/todi18n/voice`. The port looks for the per-user ini first, then next to the executable (the MSI layout). The launcher asks for the folder
with `zenity` or `kdialog` on a desktop (a zenity progress window during the setup, an error dialog on failure) and with a prompt in a terminal. The
package recommends `zenity | kdialog`; without either, run `todi18n --setup GAMEDIR` from a terminal.

### Building the .deb

On the laptop, from a finished build (never compile on the Raspberry Pi: cross-compile and pass `-a arm64` with that build's directory and a
cross `STRIP=aarch64-linux-gnu-strip`):

```bash
cmake -S . -B build-deb -DCMAKE_BUILD_TYPE=Release -DTOD_ALLOW_64BIT=ON
cmake --build build-deb --target tod todi18n-setup
installer/linux/build-deb.sh -b build-deb -v game/voice -V 0.3.0 -o todi18n_0.3.0_amd64.deb      # -a ARCH for another architecture
```

`-v` is the folder holding `de/org/*.wav` (not in git, like the MSI). The script needs `dpkg-deb` and `fakeroot`. Checked in a clean `debian:13-slim`
container: install, setup against a read-only copy of the original files (the generated bank is byte-identical to the Python importer's), the failure
exit code for a wrong folder, the terminal prompt (bash readline: Tab completes folders), the zenity paths under Xvfb, and the port starting from `/usr/lib/todi18n`.

### Not done yet

- No `.rpm` / AppImage / Flatpak; no repository (install from the file); the package is unsigned; English only.
- The arm64 package has not been built yet (needs the cross build); `Depends` lists only what `ldd` shows (libc, libstdc++, X11); audio and Wayland
  libraries are loaded by SDL when present.
- Upgrades keep the per-user data; a new package with a changed bank format needs `todi18n --setup` once.
