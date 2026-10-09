# FCI Universal Controller - main firmware

One firmware for every product. PlatformIO project; board definition in `../common`.

- **Start-up:** two chirps, splash, then the product chosen last time (saved in flash).
  First start: the product menu.
- **Change product:** hold the **knob and the panel button together for 1 s**.
- **Bottom line:** firmware version and the RTC date and time.

| Product | State |
|---|---|
| FS10 monitor | port of the ATmega32U4 FS10 firmware (stand-alone monitor + USB bridge), 4-20 mA loop reading, and a programmer (hold the knob, stand-alone only) |
| ST51 (FC88) | placeholder |
| Generator | placeholder |
| RS-485 tester | placeholder |
| Service & bring-up | inputs and supplies, LEDs and buzzer, serial ports (RS-232 / RS-485 monitor and test), I2C and clock (set the RTC), **4-20 mA 3-point calibration**, audio output, display test, system (crystal, chip serial, reset cause) |

Knob: quadrature decoded in the pin interrupt (Gray-code table cancels bounce),
acceleration x1 / x2 / x4 / x8 by speed. Push = short press, hold 0.7 s = long press.

Burn the bootloader once per board (Project Tasks > Custom > Burn bootloader), then Upload.

## FS10 programmer

Stand-alone mode only (USB unplugged: with USB in, the PC software owns the
FS10). Hold the knob to open the list; every item is read fresh from the FS10.
Push an item to edit it, turn to change it, push to confirm, push again to write.
Panel button = back.

Items: switch point #112, hysteresis #113/#114, relay polarity #115, on/off
delay #116/#117, input filter #119, flow min/max #107/#108, temperature units #49.

Each write follows the FS10 manual (06EN003394 Rev M, Tables 8 and 9):
`*PASSWD 19113` (level 2 field password, published in the manual), `*NNN=value`,
read back `*NNN` and compare, then `*EXIT`, which saves the active set to bank 0.
If the read-back does not match, `*RCL 0` restores the last saved set first, so a
half-done change is never kept. The relay and 4-20 mA output are not safety rated
while a value is being changed (manual, SIS section).
