# Bioresonance probe - status

## Concept (2026-10-10)
Replaces the old probe built around a 30 mm surface speaker. The speaker was
fragile and could not take cross (side) force.

New design:
- Off-the-shelf lightweight 6 V solenoid / linear actuator as the moving element.
- Driven directly by an audio generator's amplifier output, below 400 Hz.
- Inertia is accepted; the drive has power to spare.
- The actuator needs a bearing that takes side force. The probe body becomes
  mainly a holder.
- Lightweight shaft with a printed overlay on the end: 8 mm or 12 mm.
  The 8 mm overlay is for attaching tuning forks.

## Decided
- The controller's SAMD51 generates and drives the audio; that part is done.
  The probe itself is passive: actuator, bearing, shaft and holder. No board
  or firmware in the probe.
- Rear connector: 3.5 mm bulkhead jack carrying the drive signal.

## Open questions
- Actuator choice: a plain solenoid pulls one way only (return spring or DC bias
  needed to follow a sine). A voice-coil / bidirectional linear actuator follows
  the waveform directly. Decide which.
- Stroke, coil resistance and current at 6 V.
- Bearing type for the shaft.

## Actuator search (2026-10-10)
No true 6 V audio-band linear actuator with a bearing turned up in a first pass.
- Plain push-pull solenoids (e.g. 6 V, 2-10 mm stroke, ~6 ohm, spring return) are
  cheap but the force goes with current squared: an unbiased sine gives force at
  2x the frequency. Needs a DC bias (or a permanent-magnet type) to follow the wave.
  Many are rated for short duty cycles only (e.g. Fielect JF-0520B, 30 s).
- A voice-coil exciter / shaker follows the waveform directly and is the better
  fit for <400 Hz. Look for small bidirectional voice-coil actuators.
- LRAs are narrowband (single resonance), not suitable for a swept frequency.

## Heat sink thermal analysis (2026-10-28)
`mechanical/fem_thermal.py` now models the real Fischer pin heat sink (45 pins; pins and plate rear get their own air-cooling value `H_PINS` 25 W/m2/K). At 3 W continuous the speaker settles at about 79 C with the sink (17.9 C/W, Fischer says 17.3 K/W free air) and about 251 C without it (75.2 C/W). Drive the probe at about 1.5 to 2 W continuous (3.5 to 4 V RMS into 8 ohm); the firmware or amp gain needs a cap, since the TPA3118 can do 7 to 8 W. Write-up: `docs/heat-sink-analysis.md` and `.pdf` (made by `mechanical/make_thermal_pdf.py`). Still estimates: speaker conductivity and the two air values; a thermocouple test at 1 W for 20 minutes would check them.

## Sweep plan after assembly (2026-10-28)
Once the probe is built: sweep the sine through the TPA3118 (12 V) with an oscilloscope across the speaker (differential or A-B math; the output is bridge-tied, never clip a probe ground to a speaker lead). At each frequency raise the amplitude until the waveform distorts, the shaft rattles or the coil nears its stops (about 3 mm travel total); that amplitude is the maximum for that frequency. Final table = the lower of the sweep limit and the heat limit (about 2 W continuous, 4 V RMS into 8 ohm). Not started: no sweep mode in the firmware yet, module gain unknown. Also a thermocouple check on the speaker at 1 W for 20 minutes (model says 43 C).

## Aluminum plug dropped: printed foot on the speaker's platform (2026-10-28)
The aluminum plug (drill, M5 tap, hacksaw) was too much work and mess. The speaker's own 25 mm moving platform is flush with the M5 stud, so a printed PETG **foot** (25 mm flange 1.6 thick, 1.4 mm cone to an 8 mm hub, 5.9 mm plug 7.5 mm into the tube, about 1.7 g) is glued flat on the platform, and the carbon tube is glued onto its plug. No tapping, no stud thread. In `build_probe.py`: new `PLAT_D` 25, `FOOT_T`, `FOOT_BLEND`, `FOOT_PLUG_L`; `STUD_H` now means the platform top above the rim; removed `STUD_D`, `HUB_BELOW_RIM`, `SHAFT_TAP_DEPTH`, `PLUG_PROUD`, `PLUG_IN`; `SHAFT_GAP` is now the 4.0 mm stroke room above the foot (was 4.5 measured to the shaft's rear face); `R_FRONT` 12 -> 13.5 (the 25 mm platform has to clear it). The head is about 5.2 mm longer (platform 2.65 + foot 3.0 - the old 0.5 plug stand-off). Tube stays 54.9 mm. Scratch build clean: no interference. ASSUMED, to measure: platform height above the rim (2.65) and its exact diameter; the rim ring's inside diameter (must leave 27 mm). Moving mass is about 1.5 g higher than with the aluminum plug (lower resonance, the sweep will show). STEP files, the cutaway renders and `build-instructions.pdf` still show the OLD shaft and are not regenerated. The thermal FEM only models the speaker body, so it is unchanged.

## First print: heat-sink window too tight (2026-10-31)
The user printed both halves on the open-frame A1; they warped a little (gap at the grip end) and the heat sink did
not fit the rear window. `PIN_CLEAR` 0.3 -> 0.6 (window 0.3 mm wider on every side; the corner tabs still hold the
plate). Model rebuilt and the print STEP files re-exported. The rebuild also applied the pending `SPK_BACK_PAD`
1.5 -> 1.4 (the Oct 28 thermal pad decision; the printed halves still had 1.5). Next print: brim, clean plate,
no draft on the A1. If the grip end still opens, add a screw near the butt or a tongue-and-groove on the seam.

## Seam chamfer, pillar bases and head/grip blend (2026-10-31)
From a printed test: the halves did not close at the butt end (first-layer "elephant foot" flare plus warp), and the screw pillars showed a gap at their base. In `build_probe.py`: `SEAM_CHAMFER` 0.4 mm trims the outside edge of each half's split face (done as two printing layers, because the CAD chamfer tool fails on this shape); `BOSS_COLLAR` 1.6 / `BOSS_COLLAR_H` 2.5 flare each grip pillar where it meets the wall; `BLEND_R` rounds the crease where the grip meets the head: the front (6 mm) and back/underside (3 mm) creases are rounded, the two side creases (about 21 mm each, one on each half's outer face) could NOT be rounded (fillet fails at every radius; a swept wedge produced invalid solids), so they are still sharp. Sand or fill them by hand if wanted. The CAD model showed solid material across the seam at all eight screw positions, so the standoff gap in the print comes from printing (flare, warp): if the pillars still do not meet after the chamfer, stand one half's pillar ends 0.1 to 0.2 mm proud of the split face. STEP files not re-exported.

## The seam chamfer was holding the halves 0.8 mm apart (2026-11-01)
**The user spotted it in the 3D view: the two halves never touched.** Measured on the model: neither half had a single
face in the split plane, there was no material at all between x = 0.05 and 0.15 on either side, and the closest approach
between them was **0.800 mm** = 2 x `SEAM_CHAMFER`. Each half was cut back the full 0.4 mm over its whole split face, so
screwing the case together could only flex it or bottom out on the pillars.
**Cause:** `seam_chamfer` subtracted `slab.cut(body_in)` where `body_in = outer.makeOffsetShape(-inset, 1e-4)`. On this
shape that 3D solid offset collapses - it returns a valid solid of about a seventh of the source volume - so the
subtracted shape was essentially the whole 0.4 mm slab. The acceptance test only asked for 98..100 % of the original
volume and the seam is about 1.5 % of it, so it passed and printed "done". Note the sense of the old message: "FAILED"
left the half whole and the seam correct; "done" opened the gap.
**Fix:** the chamfer now offsets the split face itself in 2D (`makeOffset2D`) and trims the half to it over the first
0.4 mm; the body's 3D offset is not used (comment in the code says why). The guard now also requires the surviving face
at x = 0 to be at least 80 % of the original split-face area, which is the test the volume check missed, and the build
report gained a permanent `Halves meet:` line measuring the closest approach and the seating area - `Halves overlap:
0.000 mm^3` reads the same whether the halves touch or are held apart, which is how this got through.
**State:** the gap is gone - halves meet at 0.000 mm with about 1830 mm^2 of seating face, both one valid solid, volumes
back up to 39.1 / 39.9 cm^3 (the 0.7 cm^3 per half the chamfer was eating). **But the 2D offset itself fails on this
geometry** ("result of offsetting is null", probably the small faces in the split plane vanishing when pulled in 0.3 mm),
so it falls back to no chamfer and there is currently NO elephant-foot relief on the seam. That fallback is the safe
direction.
**DECISION (user, 2026-11-01): the elephant foot is the slicer's job, not the CAD's.** `SEAM_CHAMFER` default is now 0
and the sheet migration carries an existing 0.4 row to 0; Bambu Studio's elephant-foot compensation (about 0.2 mm) does
the same work at slice time on any geometry, with none of this fragility. Turning it off changes no geometry - the
chamfer was already falling back to off - so no rebuild or re-export was needed for it. `seam_chamfer()` stays in the
script, off, with the warning above, in case a future seam detail wants it.
Affected files: everything exported between the Oct 31 chamfer work and this fix carried the gap, including the STEP
files committed the morning of 2026-11-01. Re-exported after the fix. The halves printed on Oct 31 predate the chamfer
and do not have it.

## multiFuse wrecked both halves; wire pocket and no-stub rebuilt and exported (2026-11-01)
The Oct 31 edits had replaced the per-shape `half.fuse(a)` loop in `build_half` with one `base.multiFuse(adds)` call over all 22 added
shapes (screw pillars, collars, fins, ears). It silently produced garbage: the left half came out **0.4 cm^3** instead of about 39, and the
right half looked plausible at 39.5 cm^3 but was an **invalid** solid and 354 mm^3 short. Both halves' add-shapes were themselves fine
(22 valid single solids, identical on both sides), and a sequential fuse of the same list gave 40375 mm^3, valid, on both sides.
Fixed by going back to fusing one at a time. The `SEAM_CHAMFER` "FAILED on both halves" message was a knock-on of the wrecked
geometry, not a separate bug: it reports `done` on both halves now, so the Oct 31 note's "the CAD chamfer tool fails on this shape"
refers only to the fillet approach the two-layer method replaced.
**Rebuilt clean:** left 38.4 cm^3 / right 39.2 cm^3, one solid each (the 0.8 cm^3 difference is the M3 clearance holes and 6.2 mm head
counterbores in one half against the 2.7 mm pilots in the other), halves overlap 0.000 mm^3, wire path CLEAR, pilot holes 1.20 mm from
the outside, no interference. Both Oct 31 wire changes are in and parametric: `POCKET_DEPTH` 1.5 cuts the hand-drawn seam rectangle
(x = 0.4, 0.75 mm each side; y -23..-13.2755, z -50.6972..-47.2991) and `WIRE_CANAL` 0 drops the old straight wire hole with its external
duct stub. **STEP files re-exported** (the first re-export since Oct 31 06:19), each checked as one closed solid against the model volume.
A separate ChatGPT/Codex session the same evening produced the same two changes as hand-baked shapes in
`~/Documents/Codex/2026-10-31/.../outputs/BioResonance-Probe-Wire-Passage-1p5mm{,-Cleaned,-No-Stub}.FCStd`; those overwrite
`Probe_Half_*.Shape` directly and carry no spreadsheet rows, so they are reference only, superseded by this build.

## Files
- `mechanical/BioResonance-Probe.FCStd` (model, built by `build_probe.py`), `BioResonance-Probe-Thermal.FCStd` (heat FEM), the `_print.step` / `_assembly.step` exports, and `docs/datasheets/` (Fischer heat sink).
- 2026-10-28: heat sink modelled from the Fischer plan view (45 pins, 1.5 mm, 3.6 pitch, 4.41 g = datasheet); the rear lip window is now a cross with four corner tabs holding the plate. `BioResonance-Probe.FCStd` rebuilt; STEP files NOT re-exported yet (still the Oct 22 ones). Old heat-sink placeholders deleted.
- Cleaned up 2026-10-28: the old placeholder heat-sink models, the June cartridge STL and stale backups were deleted (the tracked ones are still in git history).

## Voice-coil candidates (2026-10-10, datasheets not yet checked)
Priority: robust under side force; amplitude not critical.
- Moticont GVCM series: shaft and bearing built in, plain bearing rated for side load
  (GVCM-095-089 up to 13.5 N, stroke 12.7 mm). GVCM-019-016-02 is the small one
  (19 mm dia, 6.4 mm stroke); side-load rating and voltage unconfirmed.
- BEI Kimco flexure types (e.g. LAH13-11-000A): no sliding friction, but flexures
  are less happy with side load than a plain bearing.
- Lab/test shakers (B&K 4810, Modal Shop 2004E, PASCO SF-9324 discontinued): proven
  with rods and stingers but expensive; PASCO's rod mount took up to 12 mm.
- Fallback: any small voice-coil driver plus our own shaft and a printed holder
  with a bushing, which takes the side force instead of the coil.

## Drive (2026-10-10)
Driver is a TPA3118 module at 12 V (TPA3118D2: 4.5-26 V supply, min 4 ohm BTL load).
- Pick a coil of 4-8 ohm. Not below 4 ohm.
- Roughly 7-8 W per channel into 8 ohm at 12 V (calculated, not datasheet).
- Outputs are bridge-tied: neither output pin is ground. A 3.5 mm jack's sleeve must
  not touch chassis ground, and a stereo plug must not short the two outputs.
- Nylon bushings (off the shelf) for the shaft; shaft size not limited to 8 mm.

## Driver candidates for the bushing route (2026-10-10, specs not yet confirmed)
- Small 8 ohm full-range drivers (cone removed or shaft on the cone apex):
  Dayton CE36-8 (36 mm, 3 W), Visaton 37 mm (5 W). Cheap to test.
- Exciters (8 ohm, built to push a rigid object): Tectonic TEAX25C10-8/HS (25.4 mm coil,
  Re 7.9, fs ~202 Hz, 85 g); Dayton DAEX32Q-8 (32 mm, Re 6.5, dual spring; Fs given as
  both 580 and 324 Hz by different sellers). Check which part moves before choosing.
- Not suitable: Dayton TT25 puck (mass-loaded, no shaft), 4 ohm bulk Alibaba drivers.

## Inventory part: Qian Yin vibration speaker (2026-10-10)
Invoice 2023-08-10 (Dongguan Qian Yin Electroacoustic): 26 mm 4 ohm 3 W and 8 ohm 3 W
(5 each), plus 30 mm 4 ohm 5 W and 8 ohm 5 W (free samples). User reports 15 of the 30 mm in stock.
Body measured by the user (2026-10-10), not counting the stud: 15 mm tall, front half
(stud end) 7.5 mm at exactly 30 mm diameter, rear half 7.5 mm at 28 mm. The model
(SPK_D_F/H_F, SPK_D_R/H_R) uses this stepped shape; the pocket steps to match, so the
step also locates the speaker. (The supplier drawing's 17 mm height included the cap.)
Spiral-spring suspension with a threaded centre stud and a screw-on cap. Cap/stud
stud is M5 (4.9 mm measured, 2026-10-10; earlier "M8" was wrong). Stud tip about 2.5 mm above the rim in the photo.
Plan: keep this as the motor; the shaft rides in two nylon bushings. Because the stud is
only M5 and short, the shaft is a turned 8 mm rod with its rear end tapped M5 that screws
straight onto the stud (thread-locker), seated on the hub. No coupling nut. Head about 30-35 mm on an ergonomic handle,
actuator soft-mounted. Use the 8 ohm 5 W version on the TPA3118; limit drive to about
5 W and filter out very low frequencies so the stroke does not bottom out.
Open: stroke, resonance frequency, stroke, which part moves most.

## Body CAD (2026-10-10)
`mechanical/build_probe.py` builds `mechanical/BioResonance-Probe.FCStd` from its
"Parameters" spreadsheet (same workflow as the handheld: edit column B, run the macro,
clear a cell to restore the default). Preview: `docs/probe-preview-cutaway.png`.
- Pistol-style clamshell, two mirror halves split on the shaft axis (print each half flat on
  its split face, no supports). M3 self-tappers: 2 through the nose, 2 ears on top of the head,
  4 columns in the grip.
- Stack from the tip: shaft out 12 mm, front bushing, 24 mm to the rear bushing, then the shaft
  screws onto the M5 stud of the speaker, which sits in a foam-lined pocket held by a front shoulder.
  (No coupling nut after the stud measurement.) Head is about 62 mm long plus the 12 mm shaft.
- Grip: oval section, about 124 mm round at the palm swell, 6 deg lean + 10 deg curve back,
  hollow, wire hole from the speaker chamber, 35PRM3 jack in the butt (1.5 mm wall).
- Checked: each half is one solid, and the speaker, shaft, bushings and jack do not
  collide with the shell. Not yet printed or exported (STEP export macro comes when final).
- Guesses to measure: HUB_BELOW_RIM (hub depth below the rim, assumed 1 mm), the bushing sizes,
  the speaker's actual height, the stroke (SHAFT_GAP, 6 mm room).
- Speaker label on the unit photographed: 4 ohm 8 W. TPA3118 min load is 4 ohm, so limit the drive.

## Bushings (2026-10-18: nylon, uxcell 24pcs 8 x 10.6 x 12 mm, chosen for quiet running; earlier bronze choice superseded)
Uxcell flanged sintered-bronze bushings, 8 mm bore x 12 mm OD x 8 mm long (flange 16 x 2 mm,
length includes the flange), 2 per probe. Model: BUSH_L 8, FLANGE_T 2; the front flange
sits in a recess in the nose face, the rear flange sits behind the wall in the chamber.
The plastic options (igus iglidur GFM, plain nylon) were dropped: no exact nylon 8 x 12 x 8.
Screws from the model: nose 2 x M3x16, ears 2 x M3x8, grip columns 4 x M3x25. Shaft 50 mm.
Bill of materials: `BOM.md`.

## Wire path (checked 2026-10-10)
Speaker solder pads are on the rear face at the edge. Fit the speaker with the pads at the
bottom (6 o'clock). A 6 mm hole (WIRE_D, centred WIRE_Z = -0.75 from the speaker back face,
i.e. in the foam pad zone) drops straight into the hollow grip; the grip is one open cavity
down to the 35PRM3 jack in the butt. The build script runs a check: a 2 mm bundle from the
pads, down the hole, along the grip to the inner end of the jack must stay inside the void.
Result: CLEAR. Keep foam off the pad corner so the wires can drop. Wire length needed:
about 150 mm each. No strain relief yet.

## Jack placeholder (2026-10-10)
The 35PRM3 reference part now follows the Switchcraft drawing (docs/datasheets): M6 x 0.75 thread
3.5 long through the 1.5 mm butt wall, flange 9.5 x 2.1 in a 2.3 mm recess, body 7.9 x 14.2,
three solder lugs 6.3 past the body (ring, tip, sleeve; lug shapes approximate), knurled nut
9.5 x 2.0 outside the butt, 3.6 mm plug bore. Lug orientation around the axis is not fixed.

## Heat (2026-10-10)
Vibration speakers turn most of the drive into heat at low frequency, and the foam and printed shell
insulate the can. Plan: (1) cap the drive level first (firmware), (2) optional aluminum heat-sink cap
behind the speaker with a 1.5 mm silicone thermal pad, (3) print the head in ASA/ABS/PETG, not PLA.
Cap: 31.2 x 10 mm body (about 24 g), finned boss through a printed retaining lip, captured by the two
halves. Switch: `HEATSINK_ON` in the sheet (1 on, 0 removes the cap, the lip and the window, and the
original solid rear wall returns). With the cap the head is 9 mm longer. The cap is near the web of the
hand: keep it under about 45 C or guard it. Test first: run the speaker at the intended power in free
air for 10 minutes and measure the can temperature.

## Hollow shaft (2026-10-10)
Moving mass matters, so the shaft is hollow: 8 mm OD, 6 mm bore drilled 34 mm from the tip
(`SHAFT_BORE_D`, `SHAFT_BORE_DEPTH`; set the depth to 0 for a solid rod), rear 16 mm left solid and
tapped M5 x 4. About 4 g in aluminum or 11.7 g in stainless (solid: 6.8 / 19.9 g). The open tip
needs a plug or the tuning-fork overlay: a 1 mm wall will not take a set screw.

## Thermal FEM (2026-10-10)
`mechanical/fem_thermal.py` builds `mechanical/BioResonance-Probe-Thermal.FCStd` (FreeCAD FEM, CalculiX,
steady state; reads the probe model, never changes it). Speaker, thermal pad, aluminum cap and the printed
head are meshed together; the speaker dissipates POWER_W as heat; outside surfaces convect at 10 W/m2/K;
the closed cavity is insulated; air gaps stay as voids. Run with FreeCAD's own gmsh and ccx on the path:
`PATH=/Applications/FreeCAD.app/Contents/Resources/bin:$PATH freecadcmd .../fem_thermal.py`
(about 30 seconds). Open the .FCStd in the FEM workbench to change material, film coefficient, power, mesh.
Results at 1 W continuous, ambient 25 C: cap ON speaker about 59 C (34 C per watt), cap OFF about 95 C
(70 C per watt). Time constant roughly 30 minutes, so a few minutes of use warms it only a little.
Rough, from guesses: effective speaker conductivity, convection coefficient, insulated cavity, shaft
and bushing conduction ignored, coil hot spot hotter than the can. Mesh is first order (second order
gave bad elements); the script guards against freecadcmd running it twice (that was most of the delay).

## Shaft: M5 stud confirmed, light rod (2026-10-11)
Stud confirmed on the thread gauge: M5, 3 mm out (plus about 1 mm of hub below the rim = about 4 mm of
thread). Priorities: (1) a light rod that screws onto the stud, (2) keep the bushings where they are,
(3) the 8 mm tuning-fork piece is added by printing.
Choice: an 8 x 6 mm carbon fibre tube (42 mm) with a turned aluminum plug (6 mm, 8 mm long, tapped M5 x 4.5)
glued into its rear end. Same 50 mm length and same bushing positions as before. About 1.9 g
(1.5 + 0.4), against 4 g for the hollow aluminum rod it replaces. Resonance with 3 g of tip hardware:
about 123 Hz (drive_calc.py). `SHAFT_BORE_DEPTH` is now 42 and `STUD_H` is 3.0 in the build script.
Tip: modelled 2026-10-11 as a printed 8 mm domed add-on (10 mm long, 8 mm plug into the tube); the open
tube end is no longer shown. Fork-clamp details are not designed yet. Round F-F aluminum M5 standoffs (8 mm OD, Lyntron AA5073-5080) were considered: not in
stock, 11 week lead time, so dropped; hex M5 standoffs do not fit the 8 mm bushings.

## Renders (2026-10-11)
Presentation renders are in `docs/renders/`. Chosen colour: teal (`wand_assembled_teal.png`, shown from the smooth right-half side so no screw holes are visible). Also there: pearl white version, and the earlier orange hero, cutaway and exploded views. Rendered in Blender from STL exports of the probe model.

## Stud measurement (2026-10-11)
Stud extends 2.65 mm from the speaker's springs (user, calipers). The model now has STUD_H 2.65 with the
springs level with the rim (HUB_BELOW_RIM 0, a guess that fits the earlier 2.5-3 mm above the rim), and the
plug is tapped M5 x 3.5 deep. That is only about three thread pitches of engagement, so thread-locker is
needed. Open: measure the rim-to-spring depth and the flat hub diameter (see `shaft-build.md`).

## Shaft corrected, hub and travel measured (2026-10-11)
Correction: the earlier model put the plug as an extra 8 mm segment behind a 42 mm tube. In reality the tube runs the
full length and the plug glues inside its rear end. Now: carbon tube 8 x 6 x 48 mm, plug 5.95 x 8 mm (7.5 inside,
0.5 proud), overall 48.5 mm, about 2.1 g (1.7 + 0.4). Measured: the hub disc is 8 mm across (same as the tube) and
travel is about 3 mm. `SHAFT_GAP` is now 4.5 (travel plus 1.5), so the head is 1.5 mm shorter. `SHAFT_BORE_DEPTH`
is gone from the sheet. New rows: `PLUG_PROUD`, `PLUG_IN`. Build steps: `shaft-build.md`.

## Heat sink: plain disc chosen (2026-10-11)
No machine shop, so the cap is a bought 30 x 10 mm aluminum disc (from 30 mm bar, or a 30 mm blank), not the turned finned
cap. FEM at 1 W continuous, 25 C room: no cap about 95 C (70 C per watt); plain disc about 68 C (43 C per watt); turned
finned cap about 59 C (34 C per watt). The model default is now `CAP_BOSS` 0, `CAP_D` 30, `CAP_WIN_D` 26 (your sheet's
old 31.2 / 22 values move to these when you re-run the macro). The disc sits behind the thermal pad and is held by the
printed lip; its rear face shows through the 26 mm window, recessed 2 mm. A round pin-fin heatsink (Fischer ICK S R
28.5 x 12.5) would run cooler but needs a different mount: not modelled.

## Design check (2026-10-11)
Automatic checks in `build_probe.py`: halves single solid and not overlapping; no part inside another or inside the shell
(the 13 mm^3 shown for plug x speaker is the M5 stud in the 4.2 mm tap-drill hole, i.e. the thread); wire path clear;
blind pilots keep at least 1.2 mm of wall (found 0.16 mm before: pilot depth now follows the curved wall). Defaults changed:
`R_FRONT` 12 (the rim ring becomes the seat for the speaker; measure the rim's inside diameter), `HEAD_FILLET` 3
(thicker lip behind the heat sink). Screw room is now 16.9 (nose), 9.5 (ears), 24.6-26.6 (grip columns), so the screws are
M3 x 16 (nose), x 8 (ears) and x 20 (grip columns).

## Documents and script (2026-10-11)
`docs/BOM.md` (parts, sources, tools) and `docs/build-instructions.md` (print, shaft, heat sink, wiring, assembly, test) are
the build package; `docs/shaft-build.md` has the shaft details. `mechanical/build_probe.py` header and report now describe
the final design and end with a BUILD LIST (print parts, bushings, tube, plug, heat sink, screws, jack/wire) taken from the
current sheet, so the numbers in the BOM can be re-checked after any parameter change.

## Bushing measured, sheet migration fixed (2026-10-22)
Parts arrived. The nylon bushing (uxcell 24pcs, 8 x 10.6 x 12, bought 2026-10-18): length measured 12.37 mm (listing 12), flange
15.94 mm (model 16). `BUSH_L` is now 12.4. The saved model file was still from 2026-10-11 with the bronze-bushing and 30 mm
disc values, and its migration list pointed the wrong way for some rows, so re-running the macro would have kept old values.
The migration now maps every old default to the current design (bushing OD 10.6, flange 1.5, heat sink 28.5 x 2 mm with a
4.5 mm lip, plug tapped through, `R_FRONT` 12, `HEAD_FILLET` 3, stud 2.65). With the longer bushings the carbon tube is
52.4 mm (was 48) and the overall shaft 52.9 mm; the nose screws are M3 x 12. BOM, instructions and shaft guide updated.

2026-10-22 fit checks on the real parts: carbon tube slides perfectly in the nylon bushing; the 6 mm aluminum rod is 0.01 mm too big for the tube bore, so it is sanded down (light, round, leave 0.02-0.05 mm for the epoxy). Bushing barrel OD 10.59 (model 10.6), flange 15.94 (16), length 12.37 (12.4).

## Boss anchoring (2026-10-22)
The ATmega32U4 enclosures lost bosses. In this design the grip screw columns used to stop 0.8 mm inside the side wall (stub
joined only at the middle of its end, as little as 37 mm^3 of column inside the wall). They now run through the whole wall to the
outer skin (clipped to the outer surface, nothing pokes out): at least 106 mm^3 inside the wall, about three times as much. The nose
screws go through the solid nose plug (no boss at all). Only the two ears on top are lugs on the outside. Both halves are still single
solids. Print: 4 wall loops, 40-50 percent infill; test one column with a screw in and out three times and a pull. Also on the BOM:
the M5 x 0.8 tap and 4.2 mm drill, if the old tap is not found.

## Bushing retention fixed (2026-10-22)
Found by the user in the FreeCAD view: a flange only stops a bushing going further IN, so the rear bushing could slide back into the
chamber and the front one forward out of the nose (held by friction only, with the shaft dragging them 3 mm each way). Now each
flange sits in a slot closed by a 1.2 mm printed lip (`BUSH_LIP`): one lip behind the rear flange and one in front of the front flange
(the nose face is now the lip; the bushings sit 1.2 mm in). Shaft hole through the lips 9 mm. Both bushings are locked in both
directions; no extra parts. Cost: the stack is longer, so the carbon tube is **54.9 mm** (shaft 55.4 overall). Checks unchanged: both
halves single solids, no overlap, wire path clear, pilot walls 1.2 mm, grip columns anchored.

## Speaker tape allowance (2026-10-22)
The pocket allowed 1.5 mm of foam around the speaker (1.8 mm radial gap with the fit), which made the head 38.6 mm across. The user's 3M tape
measures 0.36 mm with its liner (about 0.3 mm of tape), so `SOFT` is now 0.6 (two wraps) and the head is 36.8 mm across, speaker pocket
31.8 mm front / 29.8 mm rear. The tape is thin: it stops rattles but does not isolate vibration. No other dimension depended on it.

## Speaker tape chosen (2026-10-22)
The user's other foam tape is 1.4 mm thick (3M, 0.36 mm with liner, is the thin spare). `SOFT` is now 1.2 (pocket gap 1.2 + 0.3 fit = 1.5 mm, tape lightly
squeezed). Head 38.0 mm across, speaker pocket 33.0 mm front / 31.0 mm rear. Nothing else depends on it; tube still 54.9 mm.

## Interference sweep (2026-10-22)
Every pair of parts checked at 0.000001 mm^3 on a clean build and on a copy of the saved file: no overlaps left. Found and removed: the M5 stud
showing as 13.3 mm^3 inside the plug's hole (the plug is now drawn with the 4.9 mm thread size; you still drill 4.2 and tap), the tube and
the bushing bore drawn at exactly the same size (bushing bore drawn 0.05 larger, real running clearance), and a 0.07 mm^3 sliver between the jack
flange and the butt (the recess now runs 0.6 mm past the cavity end plane; `JACK_RECESS` 2.5). Surfaces that only TOUCH on purpose: the two halves at
the split plane, bushing ends on their pocket shoulders, the speaker rim on its shoulder, the heat sink against its lip, the tip against the tube end,
the plug face on the hub. The macro now reports any overlap above 0.01 mm^3.

## STEP export (2026-10-22)
`mechanical/export_probe.py` (STEP only) writes `BioResonance-Probe_Half_L_print.step`, `_Half_R_print.step`, `_Tip_8mm_print.step` (each laid flat on its split
face / plug end, checked as one valid closed solid and read back from the file) and `BioResonance-Probe_assembly.step`. First export made from the final model
(script on a copy of the saved file, so it matches what the macro gives): halves 81.3 x 143.5 x 23.7 mm, 36.5 and 37.5 cm^3; tip 8 x 8 x 18 mm, 0.65 cm^3.
Run it in FreeCAD after `build_probe.py`; re-export after any parameter change.

## Weak pillars fixed, with triangle fins (2026-10-22)
The user's first printed half showed a grip pillar cracking away at its base. Cause (my error): the screw-head recess was cut 3.0 mm deep from the outside but the
wall is only 2.5 mm, so it cut 0.5 mm into the pillar and left a ring only 0.4 mm thick (8.3 mm^2) joining the pillar to the wall. Fixed two ways:
(1) `CB_DEPTH` 2.0 mm (recess stays inside the wall; the script warns if it is deeper than the wall); (2) three triangular fins per grip pillar (along the grip both
ways and outward, never toward the wires and jack): `GUSSET_L` 6, `GUSSET_H` 8, `GUSSET_T` 1.2 (slope under 45 degrees, so no supports). Pillar neck at the wall is now
51 mm^2 (was 8.3). Screws: nose M3 x 12, ears M3 x 10 (8 ok), grip M3 x 25 (20 ok). Checked: single solids, no overlaps, wire path clear. STEP files re-exported.
The user's tree(auto) supports looked like barnacles (about 30 hollow towers under the arched ceiling): see the print notes.
