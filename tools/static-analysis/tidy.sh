#!/usr/bin/env bash
# clang-tidy over our own sources only (not SDL / HarfBuzz fetched into the build tree).
# usage: tools/static-analysis/tidy.sh <build-dir with compile_commands.json> [file regex] [extra run-clang-tidy args]
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:?build dir}; re=${2:-"^$root/(src|tools|tests)/.*\.(cpp|c)\$"}; shift $(( $# > 1 ? 2 : 1 ))
out=${TIDY_OUT:-$build/tidy.txt}
run-clang-tidy -p "$build" -quiet -extra-arg=-fconstexpr-steps=50000000 -j"$(nproc)" "$@" "$re" | awk '
    # clang-tidy 19 still reports analyzer findings inside third_party headers (HeaderFilterRegex cannot exclude a subdirectory): drop those blocks
    /^[^ ].*:[0-9]+:[0-9]+: (warning|error):/ { skip = ($0 ~ /\/third_party\//) }
    !skip' > "$out"
count=$(grep -cE '^[^ ].*:[0-9]+:[0-9]+: (warning|error):' "$out" || true)
if [ "$count" -gt 0 ]; then
  grep -E '^[^ ].*:[0-9]+:[0-9]+: (warning|error):' "$out" | sed -E 's/.*\[(.*)\]$/\1/' | sort | uniq -c | sort -rn
  echo "$count findings, full output: $out"
  exit 1
fi
echo "clang-tidy: clean ($out)"
