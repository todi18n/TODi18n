# Development

## Requirements

- Git, CMake 3.24 or newer, a C++20 compiler (MSVC 2022, GCC or Clang)
- Windows builds: Visual Studio 2022 with **Desktop development with C++** and a Windows SDK
- Python for the test scripts and asset tools (Pillow, numpy and pefile for the importers)

## Build

```sh
cmake -S . -B build
cmake --build build --target tod --parallel          # console build, used by the tools and tests
cmake --build build --target todi18n --parallel      # Windows only: the GUI executable
ctest --test-dir build
```

On Windows add `-A Win32` or `-A x64` to the configure step and `--config Release` to the build. CMake downloads a pinned SDL3 release; for an offline
build add `-DFETCHCONTENT_SOURCE_DIR_SDL3=<path>` pointing to an extracted copy of that source.
A single-language build: `-DTOD_ONLY_LANGUAGE=de`. Cross builds for the Pi: `tools/pi/aarch64-pi.cmake`, `tools/pi/armv6-pi.cmake`
(never compile on a Pi 1, see `docs/RASPBERRY-PI-1-PORT.md`).

## Game data

Point the program at an unmodified US installation of The Typing of the Dead:

```text
game/
  Tod_e.exe
  cam/ coli/ evt/ mot/ pol/ sound/ tex/ word/
```

`Tod_e.exe` supplies table data and is not executed. The game directory is the first argument (`tod <game dir>`) or the `game` folder beside or above
the executable. Run from the repository root so `scenes/` and `lang/` are found. Tests that load levels need this data.

The typing reference bank is built from the same folder: `python tools/import_typing_reference.py <game dir> typing_reference.bank`
(format notes: `docs/tod-parity/phase3/BANK-FORMAT-CHANGES.md`).

## Tests

`ctest` runs the unit tests of the typing code (dictionaries, languages, configuration editor, VS CPU, tables). The `lang/` directory is passed to
tests that need it by CMake. Parity checks against the original are done by hand and by the scripts under `tools/` and `docs/tod-parity/`.
