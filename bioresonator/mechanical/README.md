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

Export: `export_bioresonator.py` writes every print part (shells, plunger, rims, logo inlay, assembly,
display coupon), STEP only. All read back as one closed solid each.

The front shell is no longer converted with `toNurbs()` (2026-11-03). That was a workaround for the plain
STEP re-reading with 0 solids, and the cause of that was the logo letters' self-crossing offset, fixed in the
build the same day. Writing the exact solid instead: 4 of its 2415 faces fail the per-face check, where
toNurbs gave 631 failing faces and 1267 BOP errors on the solid, and the file came down from 14.0 to 12.7 MB.
The round trip is volume-exact to four decimals (52534.0 mm3) and meshes as one closed shell with no
self-intersections. The FCI export dropped the same workaround for the same reason.

Display mount (2026-10-31): the snap clips are gone and the display now screws to four bosses with ribs,
the same code and numbers as the FCI handheld (`DISP_SCREW_*`, `DISP_PILOT_*`, `DISP_RIB_*`).

Checks from the FCI build ported in (2026-11-03), which this copy predated:
- `CHECK_GEOM` - BOP-checks every printed solid at the end of the build. A shell whose own faces cross each
  other passes `isValid()`, `isClosed()` and "1 solid"; only the BOP check sees it, and it is what caught the
  FCI logo's self-intersecting letter offsets before they reached the slicer. Reports 0 errors here.
- `FIT_EPS` (0.01 mm) - text scaled to exactly its box lands ON the limit, so the old strict `<` fired on
  floating-point noise. The build stamp tripped it at one build time and not the next.
- `LOGO_FRONT_MIN_W` (0.42 mm, one nozzle line) - drops logo glyphs too thin to print. This artwork's 20
  glyphs run 0.59-1.05 mm with one 3.47 mm block, so nothing is dropped; the FCI logo lost 18 of 52. It
  stands guard if the artwork changes.
- `RIM_FIT` (0.2 mm) - the rim and its recess were modelled to meet exactly, which only works in something
  that gives; a rigid 2 mm PLA ring has to be forced in and cracks. Taken off the inner wall and the depth
  shoulder only, never the outer skin. Reports 15.3% off the front band and 17.1% off the back.
- The front logo is now polygonised in its FINAL frame, not before the transform. The old order left each
  wire only approximately closed, which is what made the FCI letter offsets cross themselves.

Built headless in FreeCAD 1.x with no errors. Output: `BioResonator-Handheld.FCStd` (95.0 x 169.2 x 33.8 mm).
Not yet checked by eye or printed.

Bambu plates (2026-11-03): `export_bambu_plates.py`, the FCI exporter with this case's part list - three
plates (shells, rims, clear inlay) written as real Studio project files, so they open with the A1 profile
instead of "invalid config, load geometry data only". REF_PROJECT points at the FCI project, since there is
no BioResonator project saved out of Studio yet and the profile is the same either way.

All three plates write and every part passes the exporter's mesh check as a closed solid with no
self-intersections. Headless check: `BambuStudio --export-settings` pulls 583 config keys and
`printer_model = 'Bambu Lab A1'` out of the shells plate, where a plain model gives an empty one.

Getting there took a fix to the build stamp (2026-11-03). On one line the stamp read
"BioResonator-Handheld  2026-11-03 10:25" - 39 characters where the FCI case's is 30 - and in 52 mm it
scaled down to about 2.2 mm tall with its glyphs crowding each other close enough that the front shell
meshed with 7 self-intersecting pairs. The exporter refused the plate, which is what it is for; a 0.4 mm
nozzle would have printed those glyphs as a blob anyway. All 7 sat inside the stamp's band on the left wall
of the head, cutting the stamp off gave 0 pairs and cutting the name off the other side still gave 7, and
the crossings grew with tessellation (0 at angular 0.5, 7 at 0.15, 442 at 0.05) - faces that nearly touch,
not a broken solid, which is why the build's BOP check passed.

Widening `STAMP_LEN` does not work: the flat band on the side of the head runs Y 56..110, so 54 mm is all
there is, and 70 mm hung the end glyphs over the corner round and broke the front shell into 8 loose pieces.
The fix is `STAMP_LINES = 2` - file name on one line, date and time on the next, `STAMP_H` 7.0 for the pair
(the band allows 14.4). The longest line is 21 characters instead of 39, so the text sets at full height
with room between the glyphs and the file name stays legible. Set `STAMP_LINES = 1` for the old one-liner.

## Still to decide

- Logo (user to send more).
- Display: the generator's screen shows fork, on/off and volume; check the window size.
- Encoder/plunger: keep as-is or change the controls.
- Name and stamp text on the case.
- Bambu plates: no `export_bambu_plates.py` equivalent here yet (the FCI one writes real Studio project
  files, so plates open with the A1 profile instead of "invalid config, load geometry data only").
