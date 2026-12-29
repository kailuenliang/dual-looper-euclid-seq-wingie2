#!/bin/bash
# Installs Recursive Feedback for the current user.  Run it from the folder that holds the plugin.
set -e
cd "$(dirname "$0")"
[ -d "Recursive Feedback.vst3" ] || cd dist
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
