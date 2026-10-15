# Status LED rework (WS2812B module on the LED1 footprint)

Rev A boards have no RGB LED fitted. The firmware drives one WS2812B (`board::led`, `src/board.cpp`) on the red pad of LED1 (PB10).
The module is 9.4 mm round, 5 V supply; fit it with short wires.

| Module pad | Board point | Notes |
|---|---|---|
| VCC | LED1 pad 2 (+5 V) | 5 V net, the common anode pad. Pad 1 is next to it: keep solder off pad 1. |
| DIN | LED1 pad 1 (red, PB10) | 1 k series resistor R25 stays in the data line. |
| GND | J4 pin 1 (GND) | J4 is the I2C header, 5.7 mm from LED1. |

LED1 pads 3 and 4 (green, blue) and J4 pins 2 to 4 stay empty. Wire by the labels on the module, not by pad position.

Data level: the GPIO is 3.3 V. A 5 V WS2812B wants 0.7 x VDD = 3.5 V for a high, so this is out of spec and usually works.
If the LED flickers or shows wrong colours, drop its supply with one series diode (about 4.3 V, threshold about 3.0 V),
or put a 74AHCT1G125 level shifter in the data line, or run the module from 3.3 V instead (J4 pin 2; dimmer blue and green).

Brightness: `LED_LEVEL` in `board.cpp` (40 of 255). The colour is sent only when it changes (interrupts are off for about 30 us per send).
Not yet tried on hardware.
