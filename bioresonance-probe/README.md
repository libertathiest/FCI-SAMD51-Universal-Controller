# Bioresonance probe

Handheld probe with a custom nozzle, built on the same SAMD51 (SAMD51G19A) as the
Universal Controller in the parent project.

## Relationship to the controller

This is a separate product with its own board, enclosure and bring-up. It shares
the controller's firmware base, not its hardware:

- UF2 bootloader: `../firmware/bootloader`
- Shared code: `../firmware/common`
- Toolchain: PlatformIO (VS Code), same as the controller

## Layout

- `kicad/` - schematic and PCB
- `mechanical/` - enclosure and nozzle
- `firmware/` - probe firmware
- `docs/` - notes, datasheets, status
