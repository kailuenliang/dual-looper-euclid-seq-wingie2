#!/bin/bash
# Builds recursive-feedback.html: the plugin's sound engine and screen in one web page.
#   ./build.sh      needs: brew install llvm lld   (or any clang with wasm32 and wasm-ld)
set -e
cd "$(dirname "$0")"
for c in "$(brew --prefix llvm 2>/dev/null || true)/bin/clang++" /opt/homebrew/opt/llvm/bin/clang++ /usr/local/opt/llvm/bin/clang++ clang++; do
  if command -v "$c" >/dev/null 2>&1 && "$c" --print-targets 2>/dev/null | grep -q wasm32; then CLANG="$c"; break; fi
done
[ -n "$CLANG" ] || { echo "No WebAssembly compiler found. Install one with:  brew install llvm lld" >&2; exit 1; }
PATH="$(dirname "$CLANG"):$(brew --prefix lld 2>/dev/null || true)/bin:$PATH"
WASM="$(mktemp)"; trap 'rm -f "$WASM"' EXIT
"$CLANG" --target=wasm32 -nostdlib -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -O2 -std=c++17 -Wall -Ishim \
  -Wl,--no-entry -Wl,-z,stack-size=65536 wasm.cpp -o "$WASM"
python3 - "$WASM" <<'PY'
import base64, sys
page = open('page.html').read()
for mark, text in (('/*FONTS*/', open('fonts.css').read()), ('/*WORKLET*/', open('worklet.js').read()),
                   ('/*WASM*/', base64.b64encode(open(sys.argv[1], 'rb').read()).decode())):
    assert page.count(mark) == 1, mark
    page = page.replace(mark, text)
open('recursive-feedback.html', 'w').write(page)
print('built recursive-feedback.html,', len(page) // 1024, 'KB')
PY
