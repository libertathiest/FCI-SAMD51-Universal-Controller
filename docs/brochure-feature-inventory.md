# FCI SAMD51 Universal Controller — brochure feature inventory (draft, 2026-10-05)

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
- RS-485 (TI THVD2450) — bus tester / Modbus-ready
- 4–20 mA loop input, 3-point field calibration
- I²C utility header, RJ12 port, spare SPI header

## Timekeeping
- DS3231M precision RTC with coin-cell backup — timestamped logging

## User interface
- 2.4" 320×240 color TFT (ILI9341) header
- Rotary encoder with push switch + debounced panel button
- RGB status LED, buzzer

## Signal output
- 12-bit DAC → OPA2340 rail-to-rail buffer → TPL0401 digital-pot amplitude control
  ("function generator with amplitude control")

## Field functions (firmware)
- FS10 flow-switch monitor & programmer (trip point, min/max flow) — no Windows PC needed
- ST51 / ST75 series controller (RS-232 service port)
- Function generator
- RS-485 tester with timestamps
- Planned: Quansheng radio front-panel controller

## Build
- 2-layer, single-sided SMT assembly; JLCPCB Basic/Preferred parts where possible
- Designed by J. Thomas (KO6ADN)
