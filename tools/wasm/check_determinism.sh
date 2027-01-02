#!/bin/sh
# The determinism replay (docs/NETWORK-DETERMINISM.md) in the wasm build: the recording made by the native tod on this machine is replayed
# in headless Chromium and its per-frame state digests are compared, line by line, with the native run's.
#   tools/wasm/check_determinism.sh      (needs build-native/, build-wasm/ with make_site.sh --dev, game/, and tools/wasm/serve.py build-wasm/site 8765 running)
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
d=$(mktemp -d /tmp/tod-wdet.XXXXXX)
cd "$root"
TOD_AUTOTYPE=2 TOD_INPUT_LOG=$d/inputs.txt TOD_STATE_LOG=$d/record.txt build-native/src/port/tod game --renderer gles2 --arcade 1 --seed 7 \
  --screenshot $d/shot.png --frame 20000 --width 640 --height 480 >/dev/null 2>&1
echo "recorded $(wc -l < $d/record.txt) frames natively"
cp $d/inputs.txt $d/record.txt build-wasm/site/
cat > $d/cmp.js <<'J'
(() => { const a = Module.FS.readFile('/record.txt', {encoding:'utf8'}).split('\n'), b = Module.FS.readFile('/state.txt', {encoding:'utf8'}).split('\n'); let i = 0; while (i < a.length && i < b.length && a[i] === b[i]) i++; return JSON.stringify({native: a.length - 1, wasm: b.length - 1, firstDiffLine: i < Math.max(a.length, b.length) ? i + 1 : 0, native_line: a[i], wasm_line: b[i]}); })()
J
PROFILE=${PROFILE:-/tmp/chrome-prof} WASM_GPU=gl EVAL="$(cat $d/cmp.js)" node tools/wasm/browser_run.mjs \
  "http://localhost:8765/?autostart=1&fetch=inputs.txt:/inputs.txt,record.txt:/record.txt&env=TOD_INPUT_REPLAY=/inputs.txt,TOD_STATE_LOG=/state.txt&args=--renderer,gles2,--arcade,1,--seed,7,--screenshot,/shot.png,--frame,20000,--width,640,--height,480" \
  150 $d/page.png | tail -1
rm -f build-wasm/site/inputs.txt build-wasm/site/record.txt
echo "files in $d"
