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

## Files
- `mechanical/BioResonance-Probe-cartridge.stl` - cartridge from the earlier probe.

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
30 mm unit dimensions from the supplier drawing: 30 mm top disc (1.5 mm thick, 22 mm
cap), 28 mm body, 17 mm total height (7 mm + 7.5 mm).
Spiral-spring suspension with a threaded centre stud and a screw-on cap. Cap/stud
thread is M8 (measured by user).
Plan: keep this as the motor; the shaft rides in two nylon bushings; a thin stiff-axial,
flexible-lateral link (stinger, e.g. music wire) from the stud to the shaft so the
spiral spring never sees side force. Head about 30-35 mm on an ergonomic handle,
actuator soft-mounted. Use the 8 ohm 5 W version on the TPA3118; limit drive to about
5 W and filter out very low frequencies so the stroke does not bottom out.
Open: resonance frequency, stroke, which part moves most.

## Body CAD (2026-10-10)
`mechanical/build_probe.py` builds `mechanical/BioResonance-Probe.FCStd` from its
"Parameters" spreadsheet (same workflow as the handheld: edit column B, run the macro,
clear a cell to restore the default). Preview: `docs/probe-preview-cutaway.png`.
- Pistol-style clamshell, two mirror halves split on the shaft axis (print each half flat on
  its split face, no supports). M3 self-tappers: 2 through the nose, 2 ears on top of the head,
  4 columns in the grip.
- Stack from the tip: shaft out 12 mm, front bushing, 24 mm to the rear bushing, M8 coupling
  nut on the speaker stud, speaker in a foam-lined pocket held by a front shoulder.
- Grip: oval section, about 124 mm round at the palm swell, 6 deg lean + 10 deg curve back,
  hollow, wire hole from the speaker chamber, 35PRM3 jack in the butt (1.5 mm wall).
- Checked: each half is one solid, and the speaker, nut, shaft, bushings and jack do not
  collide with the shell. Not yet printed or exported (STEP export macro comes when final).
- Guesses to measure: STUD_H (stud above the speaker rim), the nut and bushing sizes, the
  speaker's actual height, the stroke (NUT_CLEAR).
