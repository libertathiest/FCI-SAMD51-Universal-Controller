# FCI-Handheld: display mounting session notes

Date: 2026-10-25. Upload this file with `Display_From_Drawing.FCMacro`, the MSP2401 drawing PDF
and `FCI-Handheld.FCStd` to continue in a new session.

## Goal
Replace the clip + glue display retention in `Front_Shell` with screw bosses (M3x6 self-tapping),
add a 0.2 mm soft-PLA gasket, and drop the polycarbonate window. Display module: MSP2401 2.4" SPI TFT.

## State at end of session
- `Display_From_Drawing.FCMacro` is the deliverable. Run it on the ORIGINAL `FCI-Handheld.FCStd`
  (Macro > Macros... > Execute). It creates new objects and hides the old ones; nothing is overwritten.
  To undo: delete the new objects, unhide `Front_Shell`, `Display_TFT`, `PC_Window_reference`.
- The user ran it in FreeCAD 1.1.4 and said the display "looks very good" and "it all appears very good".
- Coupon STLs exported (display area of the shell, face-down, plus the gasket). The coupon has NOT been
  printed yet. Results of the print are the next input.
- Tested headless in FreeCAD 26.3 (conda-forge): all new parts valid, no interference with anything else.
- No git repository exists; nothing was committed.

## What the macro creates
| Object | What |
|---|---|
| `Display_MSP2401` (group) | MSP_PCB, MSP_Tape, MSP_LCD, MSP_Active_Area, MSP_FPC, MSP_J2_Body, MSP_J2_Pins, MSP_SD_Socket, built from the drawing |
| `Display_Gasket` | 0.2 mm frame: LCD outline inset 0.3 mm, minus the window opening, from glass front to face underside |
| `Front_Shell_ScrewMount` | Front_Shell with the two bar clips removed, PC pocket filled flat, four bosses + blind pilot holes, two corner nubs trimmed |
| `Display_Screw_Bosses` | the four bosses alone, orange, for checking |

## Drawing dimensions (MSP2401 "LCM OUTLINE" V1.0, vector data read from the PDF)
Module coordinates: u along the module from the J2 header end (0) to the far end (77.18); w across
from the image-left edge of the front view (0 to 42.72). In the model the header end is at min-x and
y = PCB y-max - w.
- PCB 77.18 x 42.72 x 1.60. LCD BL 60.26 x 42.72, u 10.41 to 70.67. LCD 2.20, tape 0.50. Total 4.30 excl. header.
- Active area 48.96 x 36.72, u 18.96 to 67.92, w 3.00 to 39.72.
- Mounting holes d3.20 (land d4.70): u = 6.92 and 74.18, w = 3.00 and 39.72.
  (The old model had the header-end holes at 3.00 from the header end. The drawing says 6.92.)
- J2: 14 pins, 2.54 pitch, u = 2.00, first pin w = 4.85. Plastic body 2.54 x 35.56. Pin tail 8.38 below the PCB, 11.17 total.
- J4: 4 holes d0.9, u = 75.01 (2.17 from far end), first w = 17.23.
- SD socket on the back: u 34.96 to 60.76, w 1.09 to 17.69, max SMD height 3.00.

## Design choices (in the macro header, easy to change)
- Glass front 0.2 mm below the face underside (gasket). With the 4.30 stack the PCB underside is at z = 17.50
  (the old model had 17.03; the old model also used a 4.97 stack, i.e. 3.37 above the PCB top, vs 2.70 in the drawing).
- Boss d 5.4, pilot d 2.7, pilot top z = 23.3 (1.2 mm skin; M3x6 tip reaches about z 23.5).
- PCB outline x/y unchanged (x -42.99 to 34.19, y 62.00 to 104.72) so the L corner walls still locate it.
- The L-shaped corner walls stay (they locate, they do not clip).
- Model holes at x = -36.07 / 31.19, y = 65.00 / 101.72.

## Open items
- Print the coupon. Check: display seats flat, screws bite about 4.4 mm and do not show on the face, gasket does not cover the screen.
- The active area sits 0.45 mm off the window centre (drawing vs the old model's 4.4 mm offset). Window margin is 1.0, so it fits.
  Fix would be in the user's generator (SCREEN_X), not the macro.
- The user's generator macro (builds the whole model) was never shared. Bosses live in a patch macro, so a rebuild of Front_Shell
  would drop them. Fold them into the generator if it turns up.
- Pilot depth may need tuning after the print.
- Only the SD socket is modelled on the back of the display; small SMD parts are not.

## Lessons from the session
- Run macros headless before sending (micromamba + conda-forge `freecad`; freecadcmd script.py).
- The first `.FCStd` attempts failed in FreeCAD (a stray `DBRep_DrawableShape` header line in the BREP). The user prefers
  a script that builds the part, not a generated FCStd.
- FreeCAD `Part.Cylinder.Center` gives the true hole axis; face centre-of-mass is wrong for holes cut by neighbouring features.
- The user's model header body and pin pads did not match their real part; trust the drawing and the user's photos.
