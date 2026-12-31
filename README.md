# FCI SAMD51 Universal Controller

Shared SAMD51G19A controller platform for the Bio Resonance unit, the FC88/FCI controller, and the FS10 programmer.

## Rev A firmware and Alien Math

<img src="images/alien-math-reva.webp" width="420" alt="Rev A handheld running Alien Math with live frame rate and DMA statistics">

*Rev A on the bench. The monitor shows 15.7 FPS, 64% DMA busy, 61% DMA wait and zero DMA errors in this snapshot.*

Choose the build for your display. Each release includes the UF2 and its corresponding source.

* [SN0005 with ST7789 on J7](https://github.com/libertathiest/FCI-SAMD51-Universal-Controller/releases/tag/reva-sn0005-st7789) uses the fixed ST7789 driver and live performance monitor. Build with `pio run -e fci_uc_st7789` from `firmware/controller`.
* [SPI clock experiment](https://github.com/libertathiest/FCI-SAMD51-Universal-Controller/releases/tag/reva-alien-spi60) contains the pipelined renderer discussed in *Pushing the Limits of the SAMD51*. Check out `reva-alien-spi60` and run `pio run -e fci_uc` from `firmware/controller`. Alien Math starts by requesting 60 MHz. Long press to cycle through 50, 24 and 60 MHz. The readout is calculated from clock settings. Check panel compatibility before testing.

These are complete Rev A application images for the FCIBOOT bootloader at application offset `0x4000`. To install, double-tap RESET and copy the matching UF2 to FCIBOOT. The firmware replaces the current application. Back up saved records first.

## Project areas

- `kicad/` — primary electrical design, including the project-local SAMD51G19A functional symbol.
- `firmware/` — separate firmware applications for Bio Resonance, FC88 controller, and FS10 programming.
- `mechanical/` — Polycase reference model, FreeCAD enclosure work, and front-panel hardware.
- `manufacturing/` — released BOMs, Gerbers, and assembly exports only.
- `docs/` — architecture, data sheets, and approved pin assignments.
- `archive/` — dated historical snapshots; active work does not belong here.

## Locked MCU baseline

- Microchip `ATSAMD51G19A-MU`
- JLCPCB/LCSC part `C1337776`
- 48-pin 7 x 7 mm VQFN with 0.50 mm contact pitch and 5.15 mm exposed pad
- KiCad footprint: `Package_DFN_QFN:VQFN-48-1EP_7x7mm_P0.5mm_EP5.15x5.15mm`
