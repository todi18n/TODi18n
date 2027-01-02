# Hosting the browser build with Docker

`deploy/wasm/` builds the WebAssembly port (docs/WASM-PORT.md) into a small web server image: Caddy serving the static site with what the build needs.
The image contains the port only. **It never contains the game**: each player picks their own install folder in the page, and the files are copied into that
browser's storage (docs/WASM-PORT.md section 14).

## Run it

    docker compose -f deploy/wasm/docker-compose.yml up -d --build      # builds from source (Emscripten 7.0.5, about 10 minutes the first time)
    # then https://localhost/ (accept or trust Caddy's local certificate)

Settings (environment or a `.env` file next to the compose file):

| Variable | Default | Meaning |
|---|---|---|
| `SITE_ADDRESS` | `localhost` | `localhost`: Caddy's own local certificate. A public host name: a Let's Encrypt certificate, fetched on the first request (ports 80 and 443 must reach the container). `:80`: plain HTTP for your own TLS proxy in front. |
| `HTTP_PORT`, `HTTPS_PORT` | 80, 443 | host ports |
| `TARGET` | `web` | `web-prebuilt` serves `build-wasm/site` from the laptop (`cmake --build build-wasm --target tod todi18n-setup; tools/wasm/make_site.sh`) without building in Docker: seconds instead of minutes |

## What the server must do (and why)

- **HTTPS, or `localhost`.** The page needs a secure context. Over plain `http://192.168.x.y/` the browser hides `SharedArrayBuffer`, and the game (threads,
  the audio worklet, the network code panel) does not start. For a LAN without a domain use `https://` with Caddy's internal certificate and accept the warning on each device, or put a
  real name in `SITE_ADDRESS`.
- **`Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`** on every response (the Caddyfile sets them; a proxy in front must keep them).
  The page is then cross-origin isolated, which is what `SharedArrayBuffer` needs. Nothing on the page may load from another origin (nothing does).
- `application/wasm` for `.wasm` (Caddy's default), compression (`encode zstd gzip`: `tod.wasm` is 8.7 MB, about 2.8 MB gzipped), `Cache-Control: no-cache` so that a new build is picked up (the browser still revalidates with the ETag).

## Network play behind it

The server only hands out the page. Two players connect browser to browser (WebRTC data channels) by pasting one code each way (docs/NETWORK-WASM.md), and the game traffic does not pass through
this server. The page asks Cloudflare's free STUN server (`?stun=none` turns it off), which lets most home networks connect across the internet; networks that need a TURN relay still fail. A room-code signalling service could be
added to this compose file as a second service; it does not exist yet.

## Checked (2027-01-02)

- `TARGET=web-prebuilt`: built and run; headers, `application/wasm`, gzip, HTTP/2; Chromium reaches the page with `crossOriginIsolated` true and a secure context.
- `web` (source build in `emscripten/emsdk:7.0.5`, Ninja, the `build-wasm` preset): built in a few minutes here, the container serves `tod.wasm` (8.2 MB; the laptop's development build is 8.7 MB because it keeps function names for the profiler),
  `tod.js`, `setup.wasm`, `lang/index.json`, and Chromium again sees an isolated page. The build takes the working tree (`COPY . .`, minus `.dockerignore`), so uncommitted changes are included.
- Not checked: a public name with Let's Encrypt, a reverse proxy in front (`:80`), Firefox against the container (Firefox ran fine against the development server), Docker on another machine than this laptop.

## Public site: play.todi18n.com on Cloudflare (2027-01-02)

The site is published by `deploy/cloudflare/deploy.sh`: the files of `build-wasm/site` go to Cloudflare as an **assets-only Worker** named `todi18n` (free for static files), with the custom domain
`play.todi18n.com` in `cloudflare.config.ts` (Cloudflare creates the DNS record and the certificate; the bare `todi18n.com` keeps redirecting to GitHub). The `_headers` file that `tools/wasm/make_site.sh` writes
sets the two cross-origin isolation headers. `workers.dev` and preview URLs are off, so the only address is `https://play.todi18n.com/`. (Cloudflare Pages was the first idea; the `cf` command line deploys
a prebuilt folder as a Worker with static assets, which costs the same and supports the same `_headers` file and custom domains.)

To publish a new version: `cmake -S . -B build-wasm -DTOD_WASM_PROFILING=OFF && cmake --build build-wasm --target tod todi18n-setup && tools/wasm/make_site.sh && deploy/cloudflare/deploy.sh`
(add `--dry-run` to check first). deploy.sh signs in itself (one browser approval) and signs out again at the end; the approval page lists: Workers Scripts write, Pages read/write (not used any more, harmless), Account Settings read, Zone read, DNS write.

Checked after the first deploy: `https://play.todi18n.com/` answers 200 with `Cross-Origin-Opener-Policy: same-origin`, `Cross-Origin-Embedder-Policy: require-corp`, `tod.wasm` as `application/wasm`
(2.6 MB over the wire with brotli), and headless Chromium sees `crossOriginIsolated` true in a secure context and the folder-picker page. Not yet checked from the live address: an import and a game
(Firefox played the same build from the Docker image), and network play between two players on different networks.
