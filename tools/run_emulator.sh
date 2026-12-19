#!/bin/bash
# Rebuild the app for the emulator and open it in your browser.
#   tools/run_emulator.sh
set -e
cd "$(dirname "$0")/../emulator"
./build.sh || echo "(no WebAssembly compiler: using the prebuilt app.wasm)"
# Serve with caching turned off, so the browser always loads the newest app.
# If the port is taken (an older emulator still running), use the next free one.
exec python3 - "$@" <<'PY'
import http.server, socketserver, webbrowser, threading, sys
class NoCache(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()
    def log_message(self, *a): pass
for port in range(8642, 8662):
    try:
        srv = socketserver.TCPServer(("127.0.0.1", port), NoCache)
        break
    except OSError:
        continue
url = f"http://localhost:{port}"
print(f"emulator running at {url}   (Ctrl-C to stop)")
threading.Timer(1.0, lambda: webbrowser.open(url)).start()
try:
    srv.serve_forever()
except KeyboardInterrupt:
    pass
PY
