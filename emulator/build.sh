#!/bin/bash
# Build the app (apps/app_select.h) into emulator/app.wasm.
# Needs a clang that can target WebAssembly plus wasm-ld:
#   macOS:  brew install llvm lld      (Apple's own clang can't link wasm)
#   or:     brew install emscripten
set -e
cd "$(dirname "$0")"
FLAGS="-O2 -std=c++17 -fno-exceptions -fno-rtti -Wall"

BREW_LLVM="$(brew --prefix llvm 2>/dev/null || true)"
BREW_LLD="$(brew --prefix lld 2>/dev/null || true)"
for c in "$BREW_LLVM/bin/clang++" /opt/homebrew/opt/llvm/bin/clang++ /usr/local/opt/llvm/bin/clang++ clang++; do
  if command -v "$c" >/dev/null 2>&1 && "$c" --print-targets 2>/dev/null | grep -q wasm32; then
    CLANG="$c"; break
  fi
done

if [ -n "$CLANG" ] && { command -v wasm-ld >/dev/null || [ -x "$(dirname "$CLANG")/wasm-ld" ] || [ -x "$BREW_LLD/bin/wasm-ld" ]; }; then
  PATH="$(dirname "$CLANG"):$BREW_LLD/bin:$PATH"
  "$CLANG" --target=wasm32 -nostdlib -ffreestanding -DW2_FREESTANDING $FLAGS \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--initial-memory=8388608 -Wl,-z,stack-size=65536 \
    wasm_main.cpp -o app.wasm
elif command -v emcc >/dev/null; then
  emcc $FLAGS --no-entry -sSTANDALONE_WASM -sINITIAL_MEMORY=8388608 -sERROR_ON_UNDEFINED_SYMBOLS=0 \
    wasm_main.cpp -o app.wasm
else
  echo "No WebAssembly compiler found. Install one with:  brew install llvm lld" >&2
  exit 1
fi
echo "built emulator/app.wasm ($(wc -c < app.wasm | tr -d ' ') bytes)"
