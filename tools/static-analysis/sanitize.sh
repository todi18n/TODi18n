#!/usr/bin/env bash
# AddressSanitizer + UndefinedBehaviorSanitizer: a separate instrumented build tree, then ctest over it.
# usage: tools/static-analysis/sanitize.sh <source dir> <sanitizer build dir> <sdl3 source> <harfbuzz source> [ctest regex (default: all)]
# SDL3 / HarfBuzz are reused from the normal build (no second download). Any compiler works (GCC or clang).
set -euo pipefail
src=${1:?source dir}; bld=${2:?sanitizer build dir}; sdl=${3:?sdl3 source}; hb=${4:?harfbuzz source}; re=${5:-}
flags="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
cxxflags=$flags
# clang's constexpr step limit is lower than GCC's (the generated word tables need more); the flag is clang-only
if "${CXX:-c++}" --version 2>/dev/null | grep -qi clang; then cxxflags="$flags -fconstexpr-steps=50000000"; fi
if [ ! -f "$bld/CMakeCache.txt" ]; then
  cmake -S "$src" -B "$bld" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="$cxxflags -O1" -DCMAKE_C_FLAGS="$flags -O1" \
    -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined" \
    -DHOTD2_ALLOW_64BIT=ON -DHOTD2_GLES2=ON -DHOTD2_SDL3=ON -DHOTD2_SDL_GPU=ON \
    -DFETCHCONTENT_SOURCE_DIR_SDL3="$sdl" -DFETCHCONTENT_SOURCE_DIR_HARFBUZZ="$hb"
fi
cmake --build "$bld" -j"$(nproc)" -- -k
cd "$bld"
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1:strict_string_checks=1:abort_on_error=0}
export UBSAN_OPTIONS=${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}
ctest --output-on-failure -j"$(nproc)" ${re:+-R "$re"} 2>&1 | tee "$bld/sanitize.txt"
exit "${PIPESTATUS[0]}"
