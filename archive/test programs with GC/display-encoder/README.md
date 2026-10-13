# Grand Central M4: display + encoder test

Tests the same ILI9341 TFT and rotary encoder the FCI board uses, before the boards arrive.
Open `firmware/test programs with GC/display-encoder` in VS Code (PlatformIO), Upload, Monitor.

## Wiring (Grand Central M4 is 3.3 V logic)

| Display / encoder | Grand Central |
|---|---|
| TFT VCC | 3.3 V |
| TFT GND | GND |
| TFT MOSI (SDI) | SPI header MOSI |
| TFT SCK | SPI header SCK |
| TFT MISO (SDO) | SPI header MISO (not needed by this program) |
| TFT CS | D53 |
| TFT D/C | D10 |
| TFT RESET | D9 |
| TFT LED (backlight) | D2 (driven high) |
| Encoder A (CLK) | D31 |
| Encoder B (DT) | D33 |
| Encoder switch | D35 |
| Encoder common (C) and switch other side | GND |

The encoder uses the chip's internal pull-ups here; the FCI board has external ones.
The SPI header is the 6-pin block at the end of the board (MISO/SCK/MOSI/RESET/5V/GND).
Use the MOSI/MISO/SCK pins, not the 5 V pin.

## Pass looks like
- Colour bars, white frame on all four edges, "Grand Central M4", then a live line with the
  knob count and button state, and a small cyan line with raw A/B/S levels and an edge count.
- Turning the knob changes the count by 1 per click (swap A/B in `main.cpp` if it counts
  backwards; `STEPS_PER_CLICK` is 2 for the EC11).
- Button shows DOWN while pressed and counts presses.

## Lessons
- Display pins on this setup: CS D53, DC D10, RST D9, backlight D2. The knob module plugs into
  the header at D31 (A/CLK), D33 (B/DT), D35 (SW).
- `tft.readcommand8()` (the ID read-back) made all later drawing vanish on the Grand Central.
  The FCI bring-up program (`../../bringup`) uses it in its display test; if that screen
  looks blank on the real board, suspect it first.
- `../pin-finder` reports which pins change, for finding where a module is plugged in.
- `grandcentral_jlink` uploads and debugs over the SEGGER; the plain `grandcentral` uses USB.
