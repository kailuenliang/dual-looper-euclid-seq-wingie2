#!/bin/bash
# Compile (and optionally flash) the firmware with arduino-cli.
#   tools/build_firmware.sh                     compile only
#   tools/build_firmware.sh /dev/cu.usbserial-110   compile and flash to that port
# One-time setup:
#   brew install arduino-cli
#   arduino-cli core install esp32:esp32@2.0.4 --additional-urls https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
#   arduino-cli lib install "MIDI Library" "Adafruit AW9523"
set -e
cd "$(dirname "$0")/.."
tools/sync_firmware.sh
FQBN=esp32:esp32:esp32
arduino-cli compile --fqbn $FQBN --output-dir build firmware/Wingie2App
if [ -n "$1" ]; then
  arduino-cli upload --fqbn $FQBN:UploadSpeed=460800 -p "$1" --input-dir build firmware/Wingie2App
  echo "flashed. Open the serial monitor at 115200 and type: info"
fi
