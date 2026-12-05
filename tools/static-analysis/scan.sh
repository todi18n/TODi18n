#!/usr/bin/env bash
# The clang static analyzer through scan-build: a separate clang build tree, analysed as it compiles.
# usage: tools/static-analysis/scan.sh <source dir> <scan build dir> <reports dir> <sdl3 source> <harfbuzz source> [make target (default: all)]
# SDL3 / HarfBuzz are reused from the normal build (no second download) and excluded from the analysis, like our third_party dirs.
set -euo pipefail
src=${1:?source dir}; bld=${2:?scan build dir}; out=${3:?reports dir}; sdl=${4:?sdl3 source}; hb=${5:?harfbuzz source}; target=${6:-all}
clang=$(command -v clang || ls /usr/lib/llvm-*/bin/clang 2>/dev/null | sort -V | tail -1)
clangxx=$(command -v clang++ || ls /usr/lib/llvm-*/bin/clang++ 2>/dev/null | sort -V | tail -1)
[ -x "${clang:-}" ] && [ -x "${clangxx:-}" ] || { echo "clang / clang++ not found (apt install clang)"; exit 1; }
command -v scan-build >/dev/null || { echo "scan-build not found (apt install clang-tools)"; exit 1; }
sb=(scan-build --use-analyzer="$clang" --use-cc="$clang" --use-c++="$clangxx" -o "$out")
if [ ! -f "$bld/CMakeCache.txt" ]; then
  # clang's constexpr step limit is lower than GCC's; the generated word tables need more
  "${sb[@]}" cmake -S "$src" -B "$bld" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-fconstexpr-steps=50000000 \
    -DHOTD2_ALLOW_64BIT=ON -DHOTD2_GLES2=ON -DHOTD2_SDL3=ON -DHOTD2_SDL_GPU=ON \
    -DFETCHCONTENT_SOURCE_DIR_SDL3="$sdl" -DFETCHCONTENT_SOURCE_DIR_HARFBUZZ="$hb"
fi
excludes=(--exclude "$(dirname "$sdl")" --exclude "$bld/_deps")
while IFS= read -r d; do excludes+=(--exclude "$d"); done < <(find "$src/src" -type d -name third_party)
cd "$bld"
"${sb[@]}" "${excludes[@]}" make -j"$(nproc)" -k "$target"
echo "reports: $out (scan-view <newest subdirectory>)"
