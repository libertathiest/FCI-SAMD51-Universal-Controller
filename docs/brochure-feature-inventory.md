# FCI SAMD51 Universal Controller — brochure feature inventory (draft, 2026-10-05; ST51 section updated 2026-10-21)

Source material for the upcoming brochure. Verified against schematic/BOM v3.
(See also FCI-Universal-Controller-Pitch.md — audio output presented as "function generator".)

## Core
- Microchip ATSAMD51G19A — 120 MHz Arm Cortex-M4F with hardware floating point
- 512 KB flash / 192 KB RAM; DMA-driven display and I/O
- Native USB (USB-B) — firmware updates by drag-and-drop (UF2 bootloader), USB serial
- SWD debug pads for factory programming

## Power (why not an off-the-shelf dev board: industrial 24 V input)
- Wide industrial input: 24 V DC via barrel jack, AP63300 3 A synchronous buck
- Reverse-polarity protection, power switch
- USB-powered operation with resettable PTC fuse and ESD protection; diode-OR power path
- On-board input-voltage monitoring (VIN sense) and current sensing

## Communications
- RS-232 (MAX3232E) — FC88 / ST51-series service ports
- RS-485 (TI THVD2450) — Modbus RTU master and bus tester
- 4–20 mA loop input, 3-point field calibration
- I²C utility header, RJ12 port, spare SPI header

## Timekeeping
- DS3231M precision RTC with coin-cell backup — timestamped logging (BT1 pads for the cell; not fitted on the first boards, so the clock restarts at power-down until a cell is added)

## User interface
- 2.4" 320×240 color TFT (ILI9341) header
- Rotary encoder with push switch + debounced panel button
- RGB status LED, buzzer

## Signal output
- 12-bit DAC → OPA2340 rail-to-rail buffer → TPL0401 digital-pot amplitude control
  ("function generator with amplitude control")

## Field functions (firmware)
- FS10 flow-switch monitor & programmer (trip point, min/max flow) — no Windows PC needed
- ST51 / ST75 service tool (RS-232 service port; replaces the FC88 / the PC for field work). Verified on an ST75 demo unit; the ST51A mode feature is built but not yet tried on an ST51A:
  - Live flow and temperature with a trend chart; meter info (serial, units, line size, 4-20 mA range)
  - Diagnostics dump of every meter parameter (70 on the ST75), read from the meter in seconds
  - **Saved dumps:** every finished dump is stored automatically in the controller's own flash, named by the meter's serial number with a sequence number and time; a ring keeps the latest 21 or more and overwrites the oldest. No SD card or PC needed in the field, and survives power-down and firmware updates. A power failure mid-save never leaves a damaged file
  - **CSV export in the ST51 page's layout** (opens straight in Excel): push to send over USB, or send any saved file later from the Saved dumps list
  - **Pull the saved dumps from a PC over USB:** plug in, open a small web page (Chrome or Edge, nothing to install), press Connect, then save one dump or all of them as `ST51_D-Menu_<serial>_<number>.csv`; the controller answers simple text commands (PING, LIST, GET) on its USB serial port, so no one has to operate the controller while the PC reads it
  - Read-only view of the calibration coefficients (MinFlow, MaxFlow, standard density, C1/C2 coefficients, breakpoint) read through the meter's command line
  - Guided, meter-driven setup screens that follow what the meter actually asks: flow units (Z), output configuration (V), K-factor (F), totalizer menu (S), warm reset; password pick-list; every change is read back from the meter
  - Plain-language recovery guidance when a meter stops answering (what to power-cycle and in what order)
  - Leave the meter in HART or Modbus mode when finished (ST51A with a mode menu)
- Function generator
- Modbus Tester
  - ST80 live readings over Modbus RTU: flow, temperature, totalizer, units, meter status and totalizer state, each with its own staleness check (read-only; no writes to the meter)
  - Reads a meter as it is installed: Modbus unit id (1-247), baud and format are selected on the controller, so no one has to renumber a commissioned instrument to take a reading
  - RS-485 diagnostics: receive monitor with timestamps, port/pin settings, transmit burst, local and external echo tests
  - (not yet verified against a physical ST80)
- Planned: Quansheng radio front-panel controller
- Planned / ideas for the ST51 tool: improvements to the saved-dumps web page (design to be decided; e.g. compare two dumps, show a preview, name files by date), loading new calibration coefficients from the customer's standard calibration file (file format needed from the manual), a USB-drive mode so the saved files appear as a drive on any PC

## Build
- 2-layer, single-sided SMT assembly; JLCPCB Basic/Preferred parts where possible
- Designed by J. Thomas (KO6ADN)
