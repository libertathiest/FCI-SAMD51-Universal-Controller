#!/bin/zsh
# Flash the FCI board through the SEGGER J-Link on J3. Double-click in Finder (or run from a terminal).
# Board powered, J-Link cable on J3 (pin 1, 3p3, top-left).
# 1. If the board is blank (no bootloader), the bootloader is burned first. This erases the whole chip.
# 2. The main firmware (PlatformIO environment fci_uc) is then flashed at 0x4000.
# Build the firmware first in PlatformIO (fci_uc); this script flashes whatever build is already there.
cd "${0:A:h}/.."
BIN="$PWD/.pio/build/fci_uc/firmware.bin"
BOOT_DIR="$PWD/../bootloader"
pause() { read -k 1 "?Press any key to close."; echo; }
if [[ ! -f "$BIN" ]]; then
  echo "No built firmware found: $BIN"
  echo "Build it first in PlatformIO (environment fci_uc), then run this again."
  pause; exit 1
fi
if ! command -v JLinkExe >/dev/null; then
  echo "JLinkExe not found. Install the SEGGER J-Link software first."
  pause; exit 1
fi
CMD=$(mktemp -t fci_flash).jlink
trap 'rm -f "$CMD"' EXIT

# Is there a bootloader? Address 0 holds the initial stack pointer; an erased chip reads all 1s.
printf 'device ATSAMD51G19A\nif SWD\nspeed 4000\nconnect\nmem32 0x0 1\nmem32 0x4000 1\nexit\n' > "$CMD"
PROBE=$(JLinkExe -NoGui 1 -CommandFile "$CMD" 2>&1)
if ! echo "$PROBE" | grep -q "^00000000 = "; then
  echo "$PROBE" | grep -E "Error|Could not|VTref" | head -3
  echo "FAILED: the board did not answer. Check power, and the J-Link cable on J3 (pin 1, 3p3, top-left)."
  pause; exit 1
fi
# Only a board that is blank in BOTH places counts as blank: a bad read must never trigger the chip erase.
if echo "$PROBE" | grep -q "^00000000 = FFFFFFFF" && echo "$PROBE" | grep -q "^00004000 = FFFFFFFF"; then
  echo "Blank board: burning the bootloader first (this erases the chip) ..."
  BURN=$(cd "$BOOT_DIR" && JLinkExe -NoGui 1 -CommandFile burn.jlink 2>&1)
  if echo "$BURN" | grep -q "Error" || ! echo "$BURN" | grep -q "Verify successful"; then
    echo "$BURN" | grep -E "Error|Timeout" | head -3
    echo "FAILED: bootloader burn did not finish. Power-cycle the board (USB) and run this again."
    pause; exit 1
  fi
  echo "Bootloader done."
fi

echo "Flashing $(basename "$BIN") ..."
printf 'device ATSAMD51G19A\nif SWD\nspeed 4000\nconnect\nloadbin %s 0x4000\nr\ng\nexit\n' "$BIN" > "$CMD"
OUT=$(JLinkExe -NoGui 1 -CommandFile "$CMD" 2>&1)
if echo "$OUT" | grep -q "Could not connect\|Error occurred"; then
  echo "$OUT" | grep -E "Error|Could not" | head -3
  echo "FAILED: the flash did not finish."
else
  echo "Done: firmware flashed and started. Power-cycle the board to see the splash."
fi
pause
