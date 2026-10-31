# Bioresonance probe

Handheld probe that holds a lightweight 6 V linear actuator (replacing the old
30 mm surface speaker). It is driven below 400 Hz by the Universal Controller's
SAMD51 audio output, through a 3.5 mm bulkhead jack at the rear. The probe itself
is passive: no board or firmware.

## Relationship to the controller

Separate product with its own enclosure, driven by the controller in the parent
project (`../firmware/`).

## Layout

- `kicad/` - unused unless a board is added
- `mechanical/` - enclosure and nozzle
- `firmware/` - unused (the controller drives the probe)
- `docs/` - notes, datasheets, status
