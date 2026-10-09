# FCI SAMD51 Universal Controller

Shared SAMD51G19A controller platform for the Bio Resonance unit, the FC88/FCI controller, and the FS10 programmer.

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
