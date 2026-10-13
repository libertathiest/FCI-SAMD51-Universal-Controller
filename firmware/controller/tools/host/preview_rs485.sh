#!/bin/sh
# PC preview of the RS-485 tester screens (real ui.cpp / fb.h / app_rs485.cpp): PNG screenshots into the given folder.
set -e
cd "$(dirname "$0")/../.."
OUT="${1:-/tmp/fci_preview_rs485}"; mkdir -p "$OUT"
GFX="$(ls -d .pio/libdeps/*/"Adafruit GFX Library" | head -1)"
c++ -std=c++11 -O1 -w -DARDUINO=100 -DFB_HOST -DPIN_TFT_CS=53 -DPIN_TFT_DC=10 -DPIN_TFT_RST=9 -DPIN_RELAY_NO=36 -DPIN_RELAY_NC=38 \
  -Itools/host -Isrc -I"$GFX" tools/host/render_rs485.cpp tools/host/host_board.cpp src/ui.cpp src/app_rs485.cpp \
  "$GFX/Adafruit_GFX.cpp" -o /tmp/fci_render_rs485 -lm
/tmp/fci_render_rs485 "$OUT"
for f in "$OUT"/*.bmp; do sips -s format png "$f" --out "${f%.bmp}.png" >/dev/null 2>&1 && rm "$f"; done
ls "$OUT"
