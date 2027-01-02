# todi18n

**todi18n** is a native port of **The Typing of the Dead** for Windows, Linux, ARM and the web browser. It plays the original game from its own data files and adds 33 typing languages and variants, from Arabic to Yorùbá, each with its own word lists and keyboard rules. The game is keyboard-only.

## Play in your browser

**[play.todi18n.com](https://play.todi18n.com/)** runs todi18n in a web browser (Chromium-based browsers and Firefox), nothing to install. It still needs your own, unmodified
US copy of the game: the page asks once for the folder of your install and keeps the files in your browser's storage; they never leave your computer. Details and limits
(no two keyboards on one computer, Keychron lighting in Chromium only): [docs/WASM-PORT.md](docs/WASM-PORT.md).

## Features

- **Original game modes:** Arcade, Original, Boss Mode, Drill (all 13 courses), Tutorial, VS CPU, Password Entry, Rankings and two-player keyboards.
- **Typing languages:** 33 languages and variants, each with its own word lists, keyboard rules and glyph atlases, including right-to-left and joined scripts, Indic scripts, Chinese, Japanese and Korean (see [docs/TOD-LANGUAGES.md](docs/TOD-LANGUAGES.md)). Switch in Options > Language settings.
- **Configuration Mode:** edit the typing word lists of every language, see how much of each language is translated, and share lists as files (see [docs](docs/tod-parity/config-mode/README.md)).
- **Two players:** two physical keyboards, one per player; Options > Keyboard setup assigns them and shows each keyboard's layout (detected, or chosen from a filterable list).
- **Network play:** two players on the same local network, from the main menu's Network entry (todi18n to todi18n only; see [docs/NETWORK.md](docs/NETWORK.md)); in the browser version over the internet, browser to browser.
- **Keyboard layouts:** the on-screen keyboard shows your layout (US, German, French, Italian, Spanish, Latin American, Georgian, Romanian, Turkish, Persian, Bengali, Arabic).
- **Controls:** keyboard only; per-key lighting on Keychron keyboards ([docs/KEYCHRON-LEDS.md](docs/KEYCHRON-LEDS.md)).
- **Platforms:** Windows (x86 / x64), Linux x86-64, ARM (aarch64, Raspberry Pi); the browser ([play.todi18n.com](https://play.todi18n.com/), [docs/WASM-PORT.md](docs/WASM-PORT.md)); Apple Silicon Macs are planned, unsigned ([docs/MACOS-PORT.md](docs/MACOS-PORT.md)); Android (armeabi-v7a, sideloaded APK: [docs/ANDROID-INSTALL.md](docs/ANDROID-INSTALL.md); background in [docs/ANDROID-PORT.md](docs/ANDROID-PORT.md)).

## Translate

Help with a language, no programming needed: open **Configuration mode** in the game, translate the word lists, press **Export** and send
the file to [todi18n/TODi18n-translations](https://github.com/todi18n/TODi18n-translations). How: [docs/TRANSLATING.md](docs/TRANSLATING.md); thanks to
everyone in [TRANSLATORS.md](TRANSLATORS.md).

## Demos

<table>
<tr><td valign="top"><a href="https://vimeo.com/1255978695"><img src="docs/screenshots/demo-overview.jpg" alt="Video: ToDi18n demo"></a><br><b>ToDi18n Demo</b></td><td valign="top"><a href="https://vimeo.com/user265377246/todi18nkeychron"><img src="docs/screenshots/demo-keychron.jpg" alt="Video: ToDi18n on a Keychron C3 Pro 8K"></a><br><b>ToDi18n on a Keychron C3 Pro 8K</b></td></tr>
</table>

## Screenshots

<table>
<tr><td valign="top"><img src="docs/screenshots/config-mode-languages.png" alt="Configuration Mode: pick a language on the film strip"><br><b>Configuration Mode.</b> Choose a language, then edit, import or export its word lists.</td><td valign="top"><img src="docs/screenshots/config-mode-editor.png" alt="Configuration Mode: the dictionary editor"><br><b>Dictionary editor.</b> Word pools, genre dictionaries, quizzes and story banks, with how much of each is translated.</td></tr>
<tr><td valign="top"><img src="docs/screenshots/language-menu.png" alt="Options &gt; Language settings"><br><b>Language settings.</b> All languages in one filterable list (Options &gt; Language settings).</td><td valign="top"><img src="docs/screenshots/tutorial-german.png" alt="Tutorial in German with the German keyboard"><br><b>Tutorial in German.</b> The lesson text is translated and the on-screen keyboard follows your layout (here QWERTZ).</td></tr>
<tr><td valign="top"><img src="docs/screenshots/keyboard-setup.png" alt="Keyboard setup"><br><b>Keyboard setup.</b> Each player's keyboard and layout (detected or chosen); the choice is remembered.</td><td></td></tr>
</table>

## Typing languages and the generated `lang/` atlases

> **Developers: the glyph atlases in [`lang/`](lang/README.md) (`*.atlas`, `names.map`) are generated files.** After changing a language
> profile, a font or the characters allowed in record names, rebuild them with `tools/import_typing_language.py` and
> `tools/build_name_atlas.py`. **How: [`lang/README.md`](lang/README.md)** (requirements, fonts, commands, checks).

## Game data

todi18n contains no game data. It needs an unmodified installation of **The Typing of the Dead** (US release, `Tod_e.exe`, with the folders
`cam coli evt mot pol sound tex word`). Pass that folder as the game directory (`todi18n <game dir>`); the executable is read for its tables
and is not run. The game's data stays untouched.

**Windows installer:** `todi18n.msi` installs the port next to an existing game folder, verifies the original files, builds the bank and keeps the
user's data in `%APPDATA%\todi18n`; it also installs silently (`msiexec /i todi18n.msi /qn GAMEDIR=...`). Details: [docs/PACKAGING.md](docs/PACKAGING.md).

**Linux package:** `sudo apt install ./todi18n_0.3.0_amd64.deb`, then `todi18n`: the first start asks for the game folder, verifies it and prepares your data
in `~/.local/share/todi18n`. Details: [docs/PACKAGING.md](docs/PACKAGING.md#linux-the-deb-package).

Everything the port reads lives in one gitignored folder, `game/` in the repository, and nowhere else: the original files (copied, never
modified), `typing_reference.bank` (generated from them by `tools/import_typing_reference.py`, byte-identical on every run) and the generated
translated voice lines in `game/voice/<language>/`. `tools/setup_game_data.sh PRISTINE_TOD_DIR [VOICE_DIR_DE]` fills it; run from the repository
the port finds `game/Tod_e.exe` by itself.

## Controls

Typing gameplay uses the keyboard to enter the displayed words. The controls below cover shared menus.

| Action | Default control |
| --- | --- |
| Confirm / start | Enter |
| Skip ending credits | Enter |
| Pause / resume | Esc (F9 on Android) |
| Navigate menus | Arrow keys |
| Back | Esc or Backspace |
| Fullscreen on / off | F11 or Alt+Enter |
| Quit | Main menu **Exit** or close the window |

## Display

There is no graphics settings page. The window opens at 2x (1280x960); press **F11** or **Alt+Enter** to switch between the window and fullscreen. The renderer is chosen automatically: Direct3D 11 on Windows; elsewhere SDL GPU (Vulkan) when this machine can present through it, otherwise OpenGL ES 2.0 (Raspberry Pi). The startup log names the choice. `--fullscreen`, `--width`, `--height` and `--renderer d3d11|sdlgpu|gles2` on the command line override the defaults. Volumes are set under **Options > Sound settings**.

## Development

todi18n uses C++20 and SDL3. It renders with Direct3D 11 on Windows and picks SDL GPU or OpenGL ES 2.0 elsewhere (`--renderer d3d11|sdlgpu|gles2` forces one).

- [Build and test guide](docs/DEVELOPMENT.md)

## License and credits

todi18n is an independent fan project. **The Typing of the Dead** and its original game assets belong to Sega.

Original project code is available under the [MIT license](LICENSE). Game assets and other third-party material retain their respective licenses and copyright notices
(see [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt)).

Built with [SDL](https://github.com/libsdl-org/SDL) (zlib license).
