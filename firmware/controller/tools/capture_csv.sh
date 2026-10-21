#!/bin/zsh
# Record what the board sends over its USB serial port (CDC), e.g. the ST51 diagnostics CSV.
# usage: tools/capture_csv.sh [seconds] [output file]     default 40 s, /tmp/fci_csv_capture.txt
# Waits for /dev/cu.usbmodem*, opens it (which raises DTR: the board only sends while a host has the port open) and
# copies everything to the file.  Start it BEFORE pressing "send CSV" on the board.
SECS=${1:-40}; OUT=${2:-/tmp/fci_csv_capture.txt}
PORT=""; for i in {1..60}; do PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -1); [ -n "$PORT" ] && break; sleep 0.5; done
[ -z "$PORT" ] && { echo "no USB serial port found (is the board's USB plugged into the Mac?)"; exit 1; }
echo "capturing $PORT for $SECS s -> $OUT"
stty -f "$PORT" 115200 raw -echo 2>/dev/null
: > "$OUT"
( cat "$PORT" >> "$OUT" ) &
CPID=$!
sleep "$SECS"; kill $CPID 2>/dev/null
echo "captured $(wc -c < "$OUT") bytes"
