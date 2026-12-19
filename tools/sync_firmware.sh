#!/bin/bash
# Copy core/ and apps/ into the Arduino sketch (Arduino only compiles files inside the sketch folder).
set -e
cd "$(dirname "$0")/.."
DST=firmware/Wingie2App/src
rm -rf "$DST"; mkdir -p "$DST"
cp -R core apps "$DST/"
echo "synced core/ and apps/ into $DST"
