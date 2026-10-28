# Bioresonance probe (the wand) - build instructions

Version 2026-10-11. Parts list: [BOM.md](BOM.md). Shaft details: [shaft-build.md](shaft-build.md). Design notes and open
items: [STATUS.md](STATUS.md). The model is `../mechanical/BioResonance-Probe.FCStd`, built by `../mechanical/build_probe.py`.

## What you are building
A pistol-grip wand. A 30 mm vibration speaker in the head pushes a light shaft back and forth, about 3 mm of travel. The
shaft slides in two nylon bushings, which take the side force so the speaker's springs do not. A printed 8 mm tip on the end of
the shaft holds a tuning fork. A 3.5 mm jack in the butt of the grip takes the signal from the controller's amplifier, below
400 Hz.

## Before you print: measure these
Open `BioResonance-Probe.FCStd` in FreeCAD, run the `build_probe.py` macro once, then check:
1. **Inside diameter of the speaker's rim ring** (the opening of the thick silver ring). The model assumes the shoulder in the
   printed head covers the ring from 13.5 mm radius outward, which clears the 25 mm moving platform by 1 mm. If the opening is smaller than 27 mm across, lower `R_FRONT` (the platform needs 25 mm plus clearance).
2. **How high the platform stands above the rim.** The model assumes 2.65 mm (`STUD_H`, flush with the stud top). Measure it and set `STUD_H`.
3. Check the report in FreeCAD's Report view: it should say both halves are 1 solid, no INTERFERENCE, the wire path is CLEAR, and the pilot holes keep their wall.

## 1. Print
- Parts, as STEP files in `mechanical/`, already laid flat for printing: `BioResonance-Probe_Half_L_print.step`, `BioResonance-Probe_Half_R_print.step`, `BioResonance-Probe_Shaft_Foot_print.step`, `BioResonance-Probe_Tip_8mm_print.step`. The halves sit on their split face (about 81 x 144 x 24 mm); the tip stands on its plug end. `BioResonance-Probe_assembly.step` is every part in place, for looking only. After any change run `build_probe.py`, then `export_probe.py` to make them again.
- Material: ABS, ASA or PETG. Not PLA.
- Lay each half flat on its split face (the open side up). No supports.
- **Slicer settings for strong bosses:** 4 wall loops (perimeters), 3 or more top and bottom layers, 40 to 50 percent infill (gyroid or cubic),
  and no "thin wall" shortcuts. The screw columns in the grip run through the whole wall, so they print as solid columns standing up
  from the bed. Slow the first layers if the bed grip is poor.
- **Bambu Studio (A1) settings that worked on the ATmega32U4 case:** printer Bambu Lab A1 with the **0.4** nozzle, process `0.20mm Standard @BBL A1`, filament
  PLA Basic for a fit test (PETG for the finished probe), Strength tab: wall loops 6 and sparse infill 15%, Support tab: enable support, type tree(auto).
  Import the `_print.step` files, do not auto-orient, slice, and check the layer slider: supports inside the cavity, nothing floating.
- **Test the bosses before you trust them:** on the first half, run an M3 screw into a grip column and out again three times, then pull on the
  screw with pliers. The column should not move or crack. If a column or a thread gives way, raise the wall loops, lower `PILOT_D` to 2.6 or
  use a longer screw.
- First print one half only, and check the bushings press into their pockets (10.7 mm) and the speaker sits in its pocket
  with the foam on, before you print the second.

## 2. Make the shaft (about 20 minutes, no lathe, no tapping)
Full detail is in [shaft-build.md](shaft-build.md). In short:
1. **Tube:** cut the carbon tube to 54.9 mm (mask on), deburr, sand both ends square. Check it slides freely in a bushing.
2. **Foot:** the printed `Shaft_Foot` has a 25 mm flange that sits flat on the speaker's platform and a 5.9 mm plug that goes 7.5 mm into the tube.
   Glue the plug into the tube's rear end with structural epoxy, with the tube's end resting on the foot's hub. Keep it square. Let it cure fully.
3. Glue the **tip add-on's** 5.9 mm plug into the tube's front end the same way.

## 3. Prepare the heat sink
1. The Fischer pin heat sink needs no machining. Cut the thermal pad to a 28 mm disc.
2. Put a thin layer of thermal foil or adhesive on the plate's flat face (see the BOM). The pins face outward through the cross-shaped window.

## 4. Wire the jack and the speaker
1. Cut two 150 mm wires. Solder one end of each to the speaker's pads.
2. Solder the other ends to the jack's **tip** and **ring** lugs. Leave the **sleeve** lug unwired: the controller's output is a
   bridged amplifier, so nothing may touch ground. Polarity does not matter for a vibration.
3. Fit the jack into the hole in the butt of the left half from the inside, and put the knurled nut on from the outside.
4. Check with a meter across tip and ring: the speaker's coil, about 3 to 8 ohm. Sleeve to tip and ring must read open.

## 5. Assemble
Work with the left half open on the bench.
1. Lay one bushing in each pocket of the open half. Each has a slot for its flange, closed by a thin printed lip (1.2 mm): the front
   bushing's flange faces the nose, the rear bushing's flange faces the speaker. The lips lock each bushing in both directions, so they
   cannot creep out as the shaft slides. When the second half closes it clamps them. A drop of oil on the inside bore is not needed with nylon.
2. **Speaker:** wrap the 1.4 mm foam tape around its side only, one turn with the ends butted (the pocket allows 1.5 mm, so it is lightly squeezed). Leave the corner where the wires leave the pads uncovered. Put the thermal pad
   on its rear face. Glue the **shaft's foot** flat on the 25 mm platform with a thin film of epoxy or cyanoacrylate, centred on the stud, and let it
   cure with the shaft standing straight up (hold it square with the speaker on its back).
3. Lay the shaft through both bushings and the speaker in its pocket, with the pads at the bottom. Drop the **Fischer heat sink** in
   behind it, with its pins through the cross window and its plate under the four corner tabs.
4. Route the wires down the 6 mm hole into the grip, so they lie loose inside it. Leave a little slack.
5. Close the right half. The nose screws go in first (the two M3 x 12), then the ears (M3 x 10), then the four grip screws (M3 x 25).
   The self-tappers cut their own thread in the right half: screw them in snugly, no force. Do not overtighten.

## 6. Test
1. Turn the shaft by hand: it should slide 3 mm without rubbing or catching, and without rattling.
2. Plug into the controller's output at **low level** and sweep from 30 to 400 Hz. The tip should buzz with a clear peak near
   120 Hz. Nothing should rattle or buzz from the body.
3. Run it at your normal level for 5 to 10 minutes, then feel the heat sink pins and the grip. They should be only slightly warm.
   Anything above about 45 °C at the grip means you are driving too hard.

## If something goes wrong
- **The shaft rubs in a bushing:** sand the tube lightly with 400 grit, or the carbon tube is slightly over 8 mm.
- **The shaft sticks at one end of its travel:** the gap behind the rear bushing is `SHAFT_GAP`; check the speaker sits at its rim
  plane and nothing touches the springs.
- **A rattle:** loose wires inside the grip, or the speaker is loose in its pocket. Add foam, or tie the wires to a column.
- **It runs hot:** lower the drive, or add the finned heat sink.
- **The thread loosens:** thread-locker on the stud again; only 2.65 mm of thread is holding it.
