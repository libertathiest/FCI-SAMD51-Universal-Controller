# Bring-up test program (PlatformIO)

Open `firmware/bringup` in VS Code (PlatformIO). Board: **FCI SAMD51 Universal Controller (rev A)**,
defined in `firmware/common/` (boards/fci_uc.json and variants/fci_uc, checked against the KiCad netlist).

1. Burn the bootloader once: J-Link on J3, then Project Tasks > fci_uc > Custom > **Burn bootloader (J-Link)**
   (details in `../bootloader/README.md`). It erases the whole chip.
2. PlatformIO: **Upload** (USB, through FCIBOOT), then **Monitor**.
3. On start-up it runs the quick tests, then shows a menu:

| Key | Test | Pass looks like |
|---|---|---|
| a | all quick tests | everything below in one go |
| l | LEDs | red, green, blue, white, off |
| b | buzzer | three beeps (2.7, 1, 4 kHz) |
| v | supplies + 4-20 mA | VIN about 24 V, VUSB about 5 V (if the ST51 is on J5), loop mA |
| i | I2C scan | 0x2E (TPL0401A) and 0x68 (DS3231) found |
| r | RTC | date, time, temperature |
| x | 16 MHz crystal | "running after … us" |
| d | display | colour bars, white frame on all 4 edges, text; ID byte read back |
| o | audio | 1 kHz tone at J2 in 4 rising levels |
| 5 | RS-485 | self-echo OK (no wiring needed) |
| 2 | RS-232 | jumper J5 pins 3-4 (or J9 7-8), loopback OK |
| k | knob, buttons, relays | count changes, button and relay-contact changes printed |

Debug: J-Link on J3, press F5 in VS Code.
