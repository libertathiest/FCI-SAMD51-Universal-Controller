# Enclosure work superseded on 2026-10-06

- `FCI-Enclosure.*`, `build_enclosure.py`, `preview-base-lid.png`, `preview-exploded.png`: first design, a flat
  box with a lid and the display ahead of the board. Replaced by the handheld design.
- `FCI-Board-Vertical.FCStd`, `preview-board-vertical.png`: board stood upright with the connector parts
  highlighted, the starting point for the handheld.
- `preview-handheld-*.png`: early handheld renders (before the display-offset, encoder and grip-width changes).

The current enclosure is `mechanical/enclosure/` (build_handheld.py, export_handheld.py, FCI-Handheld.FCStd).
`build_enclosure.py` expects the board STEP next to it, so copy that in before running it from here.
