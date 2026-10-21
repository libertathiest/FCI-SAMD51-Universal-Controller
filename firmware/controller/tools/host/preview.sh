#!/bin/sh
# PC preview of the screens: builds tools/host/render.cpp with the real ui.cpp / fb.h / app_st51.cpp and writes
# PNG screenshots into the given folder (default /tmp/fci_preview).
set -e
cd "$(dirname "$0")/../.."                               # firmware/controller
OUT="${1:-/tmp/fci_preview}"; mkdir -p "$OUT"
GFX="$(ls -d .pio/libdeps/*/"Adafruit GFX Library" | head -1)"
c++ -std=c++11 -O1 -w -DARDUINO=100 -DFB_HOST -DDUMP_STORE_HOST -DPIN_TFT_CS=53 -DPIN_TFT_DC=10 -DPIN_TFT_RST=9 -Itools/host -Isrc -I"$GFX" \
  tools/host/render.cpp tools/host/host_board.cpp src/ui.cpp src/app_st51.cpp src/st51_session.cpp src/st51_parse.cpp \
  src/st51_meter_model.cpp src/dump_store.cpp src/fetch_proto.cpp "$GFX/Adafruit_GFX.cpp" -o /tmp/fci_render -lm
/tmp/fci_render "$OUT" $2
for f in "$OUT"/*.bmp; do sips -s format png "$f" --out "${f%.bmp}.png" >/dev/null 2>&1 && rm "$f"; done
ls "$OUT"
