# Heat sink thermal analysis (2026-10-28)

Why the pin heat sink is needed, and how much power the probe can take. Computed by `mechanical/fem_thermal.py`
(FreeCAD FEM with CalculiX, steady state). A PDF version with a chart is `heat-sink-analysis.pdf`
(made by `mechanical/make_thermal_pdf.py`).

## The question
The 30 mm vibration speaker turns nearly all the electrical power it is fed into heat. How hot does it get when it is driven
continuously, with and without the Fischer ICK S R 28,5 x 6,5 pin heat sink?

## The model
- Printed head and top of the grip (both halves), the speaker body, a 1.5 mm silicone thermal pad, and the heat sink with its 45 pins
  (1.5 mm diameter, 4.5 mm long, 3.6 mm pitch, 2 mm plate; 4.41 g, as the datasheet).
- Heat source: the whole drive power inside the speaker. Steady state (the temperatures after many minutes, the worst case).
- Materials (conductivity): ABS/PETG shell 0.17 W/m/K, aluminum 167, pad 3.0, speaker body 15 (an estimate for steel can, magnet, coil and air).
- Air: 25 C. Outside surfaces 10 W/m2/K. Heat sink pins and rear plate 25 W/m2/K (the datasheet's 17.3 K/W in free air works out to about 36;
  derated because the pins stand recessed in the head). Surfaces facing the closed cavity are insulated.
- Mesh: 16,560 nodes, 56,687 tetrahedra.

## Results at 3 W continuous
| | With heat sink | Without |
|---|---|---|
| Speaker, hottest point | 79 C | 251 C |
| Rise per watt | 17.9 C/W | 75.2 C/W |
| Heat sink plate / pin tip | 75 C / 75 C | n/a |
| Shell, top rear | 50 C | 33 C |

The model's own 17.9 C/W matches Fischer's 17.3 K/W for the part in free air, which is a useful check. With the sink the speaker is only
3 C hotter than the pins: the limit is the air, not the aluminum.

Temperature scales with power (rise per watt x watts + 25 C):

| Drive power | With sink | Without sink |
|---|---|---|
| 0.5 W | 34 C | 63 C |
| 1.0 W | 43 C | 100 C |
| 1.5 W | 52 C | 138 C |
| 2.0 W | 61 C | 175 C |
| 3.0 W | 79 C | 250 C |
| 5.0 W | 115 C | 400 C (not real: the speaker fails first) |

## What it means
- **The sink is required** above about 0.5 W. Without it the printed plastic is the only way out and the speaker overheats.
- **Limit the drive to about 1.5 to 2 W continuous** (3.5 to 4 V RMS into the 8 ohm speaker): 52 to 61 C at steady state. Short bursts above that are fine.
- The BOM's 5 W speaker rating is a mechanical limit, not a continuous one in this housing. The TPA3118 at 12 V can reach 7 to 8 W, so the
  firmware or the gain needs a cap.
- More fins would help little, the air is the limit. Forced air (about 5 K/W) is not practical in a hand-held probe.

## Confidence
Estimates, not measurements: speaker internal conductivity, the 10 and 25 W/m2/K air-cooling values. Holding the probe also cools the grip,
which the model ignores. A real test (thermocouple taped to the speaker, 1 W for 20 minutes) would show how close this is.

## Re-running
```
PATH=/Applications/FreeCAD.app/Contents/Resources/bin:$PATH FEM_POWER=3 freecadcmd /absolute/path/to/bioresonator/mechanical/probe/mechanical/fem_thermal.py
```
Set `HEATSINK_ON` to 0 in the Parameters sheet and rebuild (`build_probe.py`) for the no-sink case.
