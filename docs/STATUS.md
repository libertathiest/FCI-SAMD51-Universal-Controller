# Project status (updated 2026-10-09)

## Boards
- 5 assembled rev A boards ordered from JLC, arriving about **2026-10-20**.
  All 85 parts placed, including J3 (SWD).
- Rev A fix to do by hand: 1 kΩ in series at J9.6 (RELAY_NO) and J10.4 (RELAY_NC), plus a
  4.7-10 kΩ pull-up to 3.3 V. Confirm the FS10 relay common goes to COM, never 24 V.
- Rev B list: `docs/design-notes/rev-B-changes.md`.

## Firmware (PlatformIO in VS Code; open `firmware/bringup`)
- `firmware/bootloader/`: custom UF2 bootloader (FCIBOOT, green LED). Burn once per board with
  the J-Link on J3: `JLinkExe -CommandFile burn.jlink`. Pin 1 (3.3 V) is top-left, marked "3p3".
- `firmware/common/`: FCI board definition (33 pins checked against the netlist).
- `firmware/bringup/`: test program. Builds; not yet run on hardware. Menu in its README.
- `firmware/controller/`: main firmware. Product menu (knob + panel 1 s to reselect), FS10 monitor,
  USB bridge and programmer (hold knob), service & bring-up pages incl. 3-point 4-20 mA calibration.
  Builds (87 KB); not yet run on hardware. ST51, Generator, RS-485 are placeholders.
  FS10 checks on hardware: SN item 032 vs #6; value survives FS10 power cycle after *EXIT (bank 0).
- Later: run the clocks from the 16 MHz crystal; get our own USB VID/PID before shipping.

## Grand Central test bench (until the boards arrive)
- `firmware/test programs with GC/`: `display-encoder` (ILI9341 + EC11 knob, works) and `pin-finder`.
  Pins and lessons in its README. **`tft.readcommand8()` stopped all drawing on the GC**; the
  bring-up display test uses it too, so suspect it first if that screen is blank on real hardware.
- PlatformIO cheat sheet: `docs/platformio-cheatsheet.pdf`.

## When the boards arrive
1. Check for solder bridges; measure each rail's resistance to ground; power up with a
   current-limited supply.
2. Burn the bootloader with the J-Link, upload the bring-up program, and go through the menu.
3. Fit the real board into a printed case.

## Enclosures
- **ATmega32U4 / FS10 handheld:** finished. Sent out for printing. Files checked clean.
  This board is retired for this application.
- **SAMD51 handheld** (`mechanical/enclosure/`): script updated (2.7 mm pilots, bosses run into
  the wall, filled rail corners, detailed TFT model with header pockets; your sheet values update
  when you next run `build_handheld.py`). **Open item:** the TFT's back-side SD socket overlaps
  the M12 body by about 1.5 mm. Measure the socket height and how far the M12 reaches in behind
  the wall; fallback `MDC_Z_OFFSET` -2. Then refine and send it out for
  printing. Exports are STEP files only.
