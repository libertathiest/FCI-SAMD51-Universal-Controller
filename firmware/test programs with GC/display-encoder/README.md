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
| TFT MISO (SDO) | SPI header MISO (for the ID read-back) |
| TFT CS | D53 |
| TFT D/C | D10 |
| TFT RESET | D9 |
| TFT LED (backlight) | D2 (driven high) |
| Encoder A | D3 |
| Encoder B | D4 |
| Encoder switch | D5 |
| Encoder common (C) and switch other side | GND |

The encoder uses the chip's internal pull-ups here; the FCI board has external ones.
The SPI header is the 6-pin block at the end of the board (MISO/SCK/MOSI/RESET/5V/GND).
Use the MOSI/MISO/SCK pins, not the 5 V pin.

## Pass looks like
- Colour bars, white frame on all four edges, text, and "ID byte 0x.." (0x00 or 0x93 is
  typical for ILI9341 modules; 0xFF means MISO isn't wired or the module has no read path).
- Turning the knob changes the count by 1 per click (swap A/B if it counts backwards).
- Button shows DOWN while pressed and counts presses.
