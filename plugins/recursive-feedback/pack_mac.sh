#!/bin/bash
# Collect the built plugin into dist/, sign it for local use and zip it.  Usage: pack_mac.sh [build folder]
set -e
cd "$(dirname "$0")"
ART="${1:-build}/RecursiveFeedback_artefacts/Release"
rm -rf dist && mkdir -p dist/zip
cp -R "$ART/VST3/Recursive Feedback.vst3" "$ART/AU/Recursive Feedback.component" "$ART/Standalone/Recursive Feedback.app" dist/
for x in dist/Recursive\ Feedback.*; do
  codesign --force --deep --sign - "$x"
  codesign --verify --deep --strict "$x"
done
lipo -archs "dist/Recursive Feedback.vst3/Contents/MacOS/Recursive Feedback"
cp -R dist/Recursive\ Feedback.* dist/zip/
grep -v '^!\[' INSTALL.md > dist/zip/INSTALL.md
cp install.sh dist/zip/
mv dist/zip "dist/Recursive Feedback"
(cd dist && ditto -c -k --keepParent "Recursive Feedback" Recursive-Feedback-macOS.zip)
rm -rf "dist/Recursive Feedback"
ls -la dist
