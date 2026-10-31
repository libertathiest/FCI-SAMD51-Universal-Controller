# Bioresonator (sound generator) enclosure

Variant of the handheld enclosure in `../../FCI-controller/mechanical/enclosure-handheld/` for the bioresonator
sound-generator build. The generator plays the tuning-fork tones on the audio output and
drives the bioresonance probe in `probe/` through the 3.5 mm jack.

## Files

- `build_bioresonator.py` - copy of `build_handheld.py`. Builds `BioResonator-Handheld.FCStd` in this folder
  (named `FCI-BioRes enclosure.FCStd` until 2026-10-31; a stray FCI build that had this name is in `archive/`).
  It uses the board STEP and logo from `../../FCI-controller/mechanical/enclosure-handheld/`.

## Status

Variant changes made (2026-10-28):
- M12 connector removed (`MDC_ON = 0`).
- RJ12 jack removed (`RJ_ON = 0`). Its shell cuts, collar and lip cut are switched off with it.
- Audio jack (3.5 mm) moved to the centre (`AUX_X = 0`), at the height the M12 was (`AUX_Z_OFFSET = -3.0`).
- Sheet values `AUX_X` 25 and `AUX_Z_OFFSET` 0 are migrated to the new values.
- Logo: not changed yet (the user will send more).

Export (2026-10-31): `export_bioresonator.py` now writes every print part (shells, plunger, rims, logo inlay,
assembly, display coupon), STEP only. All read back as one closed solid each. The front shell is written as
NURBS like the FCI export; its face check reports 634 faces (the FCI front shell reports 528) but it meshes closed.

Display mount (2026-10-31): the snap clips are gone and the display now screws to four bosses with ribs,
the same code and numbers as the FCI handheld (`DISP_SCREW_*`, `DISP_PILOT_*`, `DISP_RIB_*`).

Built headless in FreeCAD 1.x with no errors. Output: `BioResonator-Handheld.FCStd` (95.0 x 169.2 x 33.8 mm).
Not yet checked by eye or printed.

## Still to decide

- Logo (user to send more).
- Display: the generator's screen shows fork, on/off and volume; check the window size.
- Encoder/plunger: keep as-is or change the controls.
- Name and stamp text on the case.
- Export: STEP only at the end, as with the handheld.
