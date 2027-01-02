# The browser build of todi18n as a web server (docs/WASM-PORT.md, docs/DEPLOY-WASM.md).
#   docker build -f deploy/wasm/Dockerfile -t todi18n-web .            builds the wasm site from the sources (Emscripten 7.0.5), then serves it
#   docker build -f deploy/wasm/Dockerfile --target web-prebuilt ...   serves a site you built already (tools/wasm/make_site.sh), copied from build-wasm/site
# The image holds the port only: the player's own copy of the game is imported by the page into their browser, never by the server.

FROM emscripten/emsdk:7.0.5 AS build
RUN apt-get update && apt-get install -y --no-install-recommends cmake ninja-build git python3 ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake --preset build-wasm -G Ninja \
 && cmake --build build-wasm --target tod todi18n-setup \
 && tools/wasm/make_site.sh

FROM caddy:2-alpine AS web-base
COPY deploy/wasm/Caddyfile /etc/caddy/Caddyfile

FROM web-base AS web
COPY --from=build /src/build-wasm/site /srv

FROM web-base AS web-prebuilt
COPY build-wasm/site /srv
