#!/bin/bash
# Run the Wingie2 -> OSC bridge in the background, all the time (macOS launchd agent).
#
#   tools/osc_bridge_autostart.sh install     # start now and at every login
#   tools/osc_bridge_autostart.sh stop        # free the USB port (to flash, or to use miniterm)
#   tools/osc_bridge_autostart.sh start       # run it again
#   tools/osc_bridge_autostart.sh log         # watch the console: keys, switches, MIDI (Ctrl-C stops watching)
#   tools/osc_bridge_autostart.sh uninstall   # remove it
#
# It finds the Wingie2 by itself, waits while it is unplugged and reconnects after an unplug or
# a reboot, sending OSC to 127.0.0.1:7000.  Options for the bridge (e.g. --port 7001) can follow
# "install".  The script is copied to ~/Library/Application Support/wingie2 because background
# programs may not read the Desktop; run install again after changing the bridge.
set -e
LABEL=com.wingie2.oscbridge
PLIST="$HOME/Library/LaunchAgents/$LABEL.plist"
DIR="$HOME/Library/Application Support/wingie2"
LOG="$HOME/Library/Logs/wingie_osc_bridge.log"
HERE="$(cd "$(dirname "$0")" && pwd)"
DOMAIN="gui/$(id -u)"

stop() { launchctl bootout "$DOMAIN/$LABEL" 2>/dev/null || true; }
start() { launchctl bootstrap "$DOMAIN" "$PLIST" 2>/dev/null || launchctl kickstart -k "$DOMAIN/$LABEL"; }

case "$1" in
  install)
    shift
    PY="$(brew --prefix esptool)/libexec/bin/python"
    "$PY" -c "import serial" || { echo "pyserial missing: brew install esptool"; exit 1; }
    mkdir -p "$DIR" "$HOME/Library/LaunchAgents" "$(dirname "$LOG")"
    cp "$HERE/wingie_osc_bridge.py" "$DIR/"
    ARGS=""
    for x in "$@"; do ARGS="$ARGS<string>$x</string>"; done
    cat > "$PLIST" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>$LABEL</string>
  <key>ProgramArguments</key><array><string>$PY</string><string>-u</string><string>$DIR/wingie_osc_bridge.py</string>$ARGS</array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>StandardOutPath</key><string>$LOG</string>
  <key>StandardErrorPath</key><string>$LOG</string>
</dict></plist>
PL
    stop; start
    echo "bridge running in the background (log: $LOG)";;
  start) start; echo "bridge started";;
  stop) stop; echo "bridge stopped, the USB port is free";;
  log) tail -n 30 -f "$HOME/Library/Logs/wingie2_console.log";;
  uninstall) stop; rm -f "$PLIST"; echo "bridge removed";;
  *) sed -n 2,13p "$0"; exit 1;;
esac
