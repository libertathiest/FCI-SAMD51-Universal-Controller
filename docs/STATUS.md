# Project status (updated 2026-10-10)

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
- **Display layer** (`firmware/common/fb.h`, used by `controller/src/ui.*`): all drawing goes to a 150 KB RAM frame
  buffer; only changed 8-row bands are sent, by transmit-only DMA at the full 24 MHz SPI rate (23.8 Mbit/s measured;
  the library's own transfer manages 9.8). Full screen 51 ms, a text field about 1.6 ms, no flashing. Not yet run on
  the real board: if the screen is blank or garbled, set `tft.dmaBegin()` aside in `ui::begin()` (writePixels fallback).
  **RAM: about 32 KB free on the real chip** (measured on the Grand Central with 64 KB held back): budget new
  buffers against that. Service > System shows the live number.
- **FS10 menu** (turn or push the knob on the monitor): Monitor / Set flow range, relay / Advanced parameters.
  The guided setup sets flow min (#107), flow max (#108), relay point as % of span (#112, written in flow units) and
  relay separation (#113, default 2 %), each step showing the value that will be programmed; one confirm screen, one
  write session (password, set, read back, restore on any mismatch, `*EXIT` saves). Tested against a **simulated FS10**
  on the Grand Central (`controller/src/fs10_sim.cpp`: two jumpers D1-D19, D18-D0), including a refused-write run.
  **Not yet tried on a real FS10**: its reply to a write, and whether it checks min < max itself, are unknown.
- **FS10 manual facts** (06EN003394 Rev M, firmware 4.10; PDF on fluidcomponents.com, not copied here): #107/#108 are
  CUST_FLOW_MIN/MAX in SFPS and are the 4 mA / 20 mA points; relay limit #112 is a flow in FPS and relay hysteresis
  #113 is % of that span (default 2); #114 puts the hysteresis above (1, default) or below; page 28 (Figure 23) shows
  flow 0-100 % against the 4-20 mA output, the hysteresis and the relay delays. The button "capture" stores the live
  flow (#231 FLOW_FINAL, SFPS) as min, max or switch point; the manual lists no serial capture command. Scope decision:
  the on-board setup stays as it is (typed/knob values, no capture screens, no alarm-direction screen); deeper
  settings are the advanced list or the PC software (an HTML guide for it is a later job, like the ST51 one).
- **ST51 / FC88 replacement** (`controller/src/app_st51.cpp`, protocol in `st51_session.*`, `st51_parse.*`): connects to the
  meter's RS-232 port (Serial1, 9600 8N1). Detects the mode: ENTER, else **ESC then ENTER** shows the ST51A `Mode?` menu
  and the controller asks "switch to RS-232 for this session?". Screens: Live flow (T stream + chart), Diagnostics dump
  (D menu read into RAM, scroll, push = CSV over USB in the ST51 page's layout), Flow set-up (Z) and More commands (V, F,
  S, W, N) as a **meter-driven dialog** (menu / Y-N / value / passcode / continue classified from what the meter prints;
  the user answers everything, 357 is only pre-filled; numbers are entered by **spinning the knob**: a flat 0.1 per detent, never below 0 (no speed-up, so values like pipe size stay easy to hit), push sends, hold the knob to type digits instead), Meter info (serial, units, line size, 4-20 mA range via the
  command line, Y then 357). Origin of the protocol: the ST51 browser page (`st51_builder_*.html` in Downloads) and its
  recorded D dumps. Host tests: `controller/tools/test_st51_*.cpp` (compile commands in the file headers); they run the
  session against a simulated meter (`st51_meter_model.*`) that replays a recorded D-menu sample sheet. Bench: the
  same simulated meter answers on Serial2 (jumpers D1-D19, D18-D0); bench USB keys: h = silent (HART) mode, e = reset to
  letter menu, z = print its state. **Not yet tried on a real meter**; the Z screens in the simulator are INVENTED
  (the real Z dialog is not recorded). Open: "commit to USB drive" is CSV over the USB cable for now (option: show up
  as a drive later; the board has no USB-A host port). RAM: the ST51 product adds about 8.5 KB static (about 23 KB free).
- **Knob decoder** (`controller/src/knob_accel.h`, pure C++, host test `tools/test_knob_accel.cpp`): counts whole detents
  and a smoothed turning speed; menus move exactly one row per click, however fast. Fixed the earlier skipping/jumping
  (merged clicks were mishandled). Bench boards also debounce the EC11 in the ISR (`ENC_DEBOUNCE_US`).
- **Fonts**: `ui::put/wrap` draw FreeSans (small to huge, bold, alignment, auto-shorten with "..") on the ST51 and FS10
  screens and the splash (+18 KB flash, 134 KB total). Service and bring-up pages still use the built-in font.
- **PC screenshot previews** (`controller/tools/host/`, see its README): the real UI and app code runs on the Mac against
  a fake display and simulated meter/FS10 and writes PNGs (`preview.sh` ST51, `preview_fs10.sh` FS10), so layouts can be
  checked without a board. Found and fixed clipped text this way.
- Bench-only settings live in `firmware/common/gc_pins.h` (knob debounce, RAM hold-back, no RTC, USB fixed off).
- `firmware/controller/experimental-i2c/`: a time-limited I2C layer, written and never tested against a working
  device, not built. Wire is still used. The bench bus had no pull-ups; the real board has R10/R11 (4.7 kOhm).

## Bring-up log (first real board, 2026-10-12)
- J-Link on J3 connects (Cortex-M4 found, VTref 3.27 V). Bootloader burned and verified; FCIBOOT enumerates once the
  board's USB goes to the Mac. RGB LED not fitted yet.
- `firmware/bringup` flashed (J-Link `loadbin ... 0x4000`) and running. Passing: I2C (0x2E, 0x68), DS3231 RTC (clock
  was stopped, no coin cell?), 16 MHz crystal, RS-485 self-echo, buzzer (heard), TFT (second display works; the first
  showed ID 0x0 and nothing). Readings with nothing connected: VIN 0.08 V, VUSB 5.21 V, loop 0.05 mA.
- Not yet run: audio out (o), RS-232 loop (2), knob/buttons/relays (k), LEDs (no LED fitted).
- **This Mac has no Rosetta**: PlatformIO's x86 gcc/size and bossac do not run (`Bad CPU type`); the old build in
  `.pio` was uploaded as is. To rebuild: install Rosetta or a native arm-none-eabi toolchain. Flash with
  `JLinkExe` (native) meanwhile. SEGGER tools (RTT viewer/logger, Ozone, SystemView, J-Scope) are in /usr/local/bin.
- Pin map checked against the netlist: `docs/pinout/mcu-pin-map.md`.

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
  2026-10-10: M12 moved 3 mm down (`MDC_Z_OFFSET` -3) to clear the TFT's back SD socket; user re-ran the script and saved
  `FCI-Handheld.FCStd`. Brochure renders and an assembly animation (Blender, from the saved model) are in `assets/`.
  2026-10-11: printed display coupon with the real 2.4" TFT in it: fits quite well (even bezel, PCB held by the
  corner clips). The SD socket probably clears the M12 now; if it still touches, just remove the socket. For later
  production runs the plan is to turn the display 180 degrees (the SD socket then sits away from the M12). That
  would need the display orientation in `build_handheld.py` flipped (header end, header pin pockets, pixel offset
  sign): not done yet.
- **Presentation**: 13-slide deck (source in `docs/presentation/`, live copy is a private claude.ai artifact; download
  .pptx/PDF from its page). Pictures and GIFs in `assets/`.

## Bioresonance probe
Separate product on the same SAMD51, in its own top-level folder `bioresonance-probe/` (kicad, mechanical, firmware, docs). Shares the controller's bootloader and `firmware/common`. Skeleton only so far.
