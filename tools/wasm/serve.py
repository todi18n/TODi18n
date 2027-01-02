#!/usr/bin/env python3
"""Static file server for the wasm site with the headers threads need (docs/WASM-PORT.md section 17):
Cross-Origin-Opener-Policy: same-origin and Cross-Origin-Embedder-Policy: require-corp make the page cross-origin isolated, which
SharedArrayBuffer (and so pthreads) requires. Usage: tools/wasm/serve.py [dir] [port]"""
import functools, http.server, sys

class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, '.wasm': 'application/wasm', '.js': 'text/javascript'}
    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()
    def log_message(self, *a): pass

root = sys.argv[1] if len(sys.argv) > 1 else '.'
port = int(sys.argv[2]) if len(sys.argv) > 2 else 8765
http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Handler, directory=root)).serve_forever()
