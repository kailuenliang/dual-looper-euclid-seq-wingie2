#!/bin/bash
# Installs Recursive Feedback for the current user.  Run it from the folder that holds the plugin.
set -e
cd "$(dirname "$0")"
if [ ! -d "Recursive Feedback.vst3" ]; then
  if [ -d "dist/Recursive Feedback.vst3" ]; then cd dist   # built here with pack_mac.sh
  else
    echo "The app and plugin are not in this folder: this is the source code."
    echo "Use the install.sh inside the downloaded \"Recursive Feedback\" folder instead."
    exit 1
  fi
fi
P="$HOME/Library/Audio/Plug-Ins"
mkdir -p "$P/VST3" "$P/Components" "$HOME/Applications"
put() {   # replace an older copy, and clear the "downloaded from the internet" mark
  rm -rf "$2/$1"; cp -R "$1" "$2/"; xattr -dr com.apple.quarantine "$2/$1" 2>/dev/null || true
  echo "installed $2/$1"
}
put "Recursive Feedback.vst3" "$P/VST3"
put "Recursive Feedback.component" "$P/Components"
put "Recursive Feedback.app" "$HOME/Applications"
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "Done. Restart Ableton Live."
