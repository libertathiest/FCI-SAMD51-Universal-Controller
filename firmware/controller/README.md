# FCI Universal Controller - main firmware

One firmware for every product. PlatformIO project; board definition in `../common`.

- **Start-up:** two chirps, splash, then the product chosen last time (saved in flash).
  First start: the product menu.
- **Change product:** hold the **knob and the panel button together for 1 s**.
- **Bottom line:** firmware version and the RTC date and time.

| Product | State |
|---|---|
| FS10 monitor | working port of the ATmega32U4 FS10 firmware (stand-alone monitor + USB bridge), plus 4-20 mA loop reading |
| ST51 (FC88) | placeholder |
| Generator | placeholder |
| RS-485 tester | placeholder |
| Service & bring-up | inputs and supplies, LEDs and buzzer, serial ports (RS-232 / RS-485 monitor and test), I2C and clock (set the RTC), **4-20 mA 3-point calibration**, audio output, display test, system (crystal, chip serial, reset cause) |

Knob: quadrature decoded in the pin interrupt (Gray-code table cancels bounce),
acceleration x1 / x2 / x4 / x8 by speed. Push = short press, hold 0.7 s = long press.

Burn the bootloader once per board (Project Tasks > Custom > Burn bootloader), then Upload.
