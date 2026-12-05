# Static analysis

Needs the LLVM tools: `sudo apt install clang clang-tidy clang-tools`.

| What | How |
|---|---|
| clang-tidy over `src`, `tools`, `tests` | `cmake --build <build dir> --target tidy` (or `tools/static-analysis/tidy.sh <build dir> [file regex]`) |
| clang static analyzer (`scan-build`) | `cmake --build <build dir> --target scan-build`: configures and builds `<build dir>-scan` with clang, reports in `<build dir>-scan-reports/` |
| AddressSanitizer + UBSan | `cmake --build <build dir> --target sanitize` (or `tools/static-analysis/sanitize.sh`): builds `<build dir>-asan` with `-fsanitize=address,undefined`, then runs `ctest` over it; output in `<build dir>-asan/sanitize.txt`. Works with GCC or clang; UB aborts the test. |

* Checks live in `.clang-tidy`. The baseline is clean: **fix a finding, do not add an exception.** A check is only switched off
  after triage, with the reason written next to it (outside the `Checks:` block: in a folded YAML scalar a `#` line becomes part of
  the check list). `src/port/tools/.clang-tidy` turns `DeadStores` off for `play.cpp`'s huge `main` only.
* `tidy.sh` drops findings inside `third_party/` headers (`HeaderFilterRegex` cannot exclude a subdirectory).
* clang's constexpr step limit is lower than GCC's; both scripts pass `-fconstexpr-steps=50000000` for the generated word tables.
* The normal (GCC) build is unchanged; `CMAKE_EXPORT_COMPILE_COMMANDS` only adds `compile_commands.json` to the build directory.
