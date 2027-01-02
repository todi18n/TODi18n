#!/bin/sh
# Assemble the static site (docs/WASM-PORT.md): build-wasm/site with index.html, tod.js/.wasm, setup.js/.wasm, and the port's own
# lang/ and scenes/ with an index.json each (the page fetches them at start). The original game data is never part of it.
#   tools/wasm/make_site.sh          copies the files (what gets deployed)
#   tools/wasm/make_site.sh --dev    symlinks them, and adds manifest.json listing the local game/ folder so that
#                                    http://localhost:8765/?devimport=1 imports it without the folder picker (test only)
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
b="$root/build-wasm"
site="$b/site"
rm -rf "$site"; mkdir -p "$site"
put() { if [ "$1" = dev ]; then ln -s "$2" "$3"; else cp -r "$2" "$3"; fi; }
mode=copy; [ "$1" = --dev ] && mode=dev
put $mode "$root/src/wasm/index.html" "$site/index.html"
put $mode "$root/src/wasm/keychron.js" "$site/keychron.js"
for f in "$b/src/port/tod.js" "$b/src/port/tod.wasm" "$b/setup.js" "$b/setup.wasm"; do put $mode "$f" "$site/$(basename "$f")"; done
for d in lang scenes; do
  put $mode "$root/$d" "$site/$d"
  (cd "$root/$d" && find . -type f | sed 's#^\./##' | sort | python3 -c 'import sys,json; print(json.dumps([l.strip() for l in sys.stdin]))') > "$b/$d.index.json"
  cp "$b/$d.index.json" "$site/$d.index.json"
done
# the directory may be a symlink in dev mode: keep the index beside it and serve it as <dir>/index.json
for d in lang scenes; do
  if [ $mode = dev ]; then rm "$site/$d"; mkdir "$site/$d"; for f in "$root/$d"/*; do ln -s "$f" "$site/$d/$(basename "$f")"; done; fi
  cp "$b/$d.index.json" "$site/$d/index.json"; rm "$site/$d.index.json"
done
if [ $mode = dev ]; then
  mkdir -p "$site/files"; ln -s "$root/game" "$site/files/data"
  (cd "$root/game" && find . -type f ! -name '*.dec7' ! -name report.json | sed 's#^\./##' | sort | python3 -c '
import sys,json
print(json.dumps([{"url":"files/data/"+l.strip(),"path":"data/"+l.strip()} for l in sys.stdin]))') > "$site/manifest.json"
fi
# Translated tutorial voice lines (docs/VOICE-TRANSLATION.md): generated files, not in git, not part of the original game. VOICE_DIR (default game/voice)
# holds one folder per language; each goes to voice/<lang>/ with an index.json, and the page fetches the folder of the selected language into
# /lang/<lang>/voice when it is chosen (where the game looks for them).
voice="${VOICE_DIR:-$root/game/voice}"
if [ -d "$voice" ]; then
  for d in "$voice"/*/; do
    [ -d "$d" ] || continue
    l=$(basename "$d"); mkdir -p "$site/voice"; cp -r "$d" "$site/voice/$l"
    (cd "$site/voice/$l" && find . -type f ! -name index.json | sed 's#^\./##' | sort | python3 -c 'import sys,json; print(json.dumps([l.strip() for l in sys.stdin]))') > "$b/voice.$l.index.json"
    mv "$b/voice.$l.index.json" "$site/voice/$l/index.json"
  done
fi
# Hosts that read a _headers file (Cloudflare Pages, Netlify) get the two cross-origin isolation headers the page needs
# (docs/DEPLOY-WASM.md); other servers ignore the file and set them in their own configuration.
cat > "$site/_headers" <<'H'
/*
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  X-Content-Type-Options: nosniff
  Referrer-Policy: no-referrer
  Cache-Control: no-cache
H
echo "site: $site ($mode)"
