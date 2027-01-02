#!/bin/sh
# Publishes the wasm site to Cloudflare as an assets-only Worker with the custom domain in cloudflare.config.ts (docs/DEPLOY-WASM.md).
#   The script signs in itself (one browser approval with the scopes below) and signs out again when it ends, also after a failure
#   or Ctrl-C, so no token stays on the machine. Set KEEP_LOGIN=1 to skip the sign-out.
#   deploy/cloudflare/deploy.sh [--dry-run]     builds nothing: takes build-wasm/site, so run before:
#       cmake -S . -B build-wasm -DTOD_WASM_PROFILING=OFF && cmake --build build-wasm --target tod todi18n-setup && tools/wasm/make_site.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
[ -f "$root/build-wasm/site/tod.wasm" ] && [ ! -L "$root/build-wasm/site/tod.wasm" ] || { echo "build-wasm/site is missing or a --dev site (symlinks): run tools/wasm/make_site.sh without --dev" >&2; exit 1; }
[ -f "$root/build-wasm/site/manifest.json" ] && { echo "build-wasm/site has a dev manifest.json (the local game folder): run tools/wasm/make_site.sh without --dev" >&2; exit 1; }
cd "$here"
rm -rf site
cp -r "$root/build-wasm/site" site
[ -d node_modules ] || npm install --no-audit --no-fund
[ -n "$KEEP_LOGIN" ] || trap 'cf auth logout >/dev/null 2>&1 || true' EXIT INT TERM
cf auth login --force --scopes account-settings.read page.read page.write workers-scripts.write zone.read dns.write
cf deploy "$@"
