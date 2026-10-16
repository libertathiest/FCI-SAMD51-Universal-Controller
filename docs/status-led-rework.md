# Status LED rework (WS2812B module on the LED1 footprint)

Rev A boards have no RGB LED fitted. The firmware drives one WS2812B (`board::led`, `src/board.cpp`) on the red pad of LED1 (PB10).
The module is 9.4 mm round and sold as a 5 V part; we run it from 3.3 V so the 3.3 V data line meets its input threshold. Fit it with short wires.

| Module pad | Board point | Notes |
|---|---|---|
| VCC | J4 pin 2 (3.3 V) | Not LED1 pad 2: that pad is the +5 V net. |
| DIN | LED1 pad 1 (red, PB10) | 1 k series resistor R25 stays in the data line. |
| GND | J4 pin 1 (GND) | J4 is the I2C header, 5.7 mm from LED1. Pins 1 and 2 are neighbours. |

LED1 pad 2 (+5 V), pads 3 and 4 (green, blue) and J4 pins 3 and 4 (SDA, SCL) stay empty. Wire by the labels on the module, not by pad position.

Supply level: the WS2812B datasheet minimum is 3.5 V, so 3.3 V is out of spec but normally works; the data high (3.3 V) is above 0.7 x VDD (2.3 V).
Blue and green may look dim at 3.3 V (their LED chips need about 3.0 to 3.2 V); raise `LED_LEVEL` if so.
If it misbehaves, a 5 V supply with one series diode (about 4.3 V) or a 74AHCT1G125 level shifter on the data line are the fallbacks.

Brightness: `LED_LEVEL` in `board.cpp` (40 of 255). The colour is sent only when it changes (interrupts are off for about 30 us per send).
Verified on hardware 2026-10-16 (3.3 V supply, red/green/blue/white correct). The send routine re-enables the DWT cycle counter every time, because a J-Link disconnect turns it off.
