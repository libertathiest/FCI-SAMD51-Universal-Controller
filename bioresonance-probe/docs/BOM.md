# Bioresonance probe (the wand) - bill of materials

Version 2026-10-11, tidied 2026-10-17. Sizes come from the build script (`../mechanical/build_probe.py`); the full build steps are in
[build-instructions.md](build-instructions.md) and the shaft details in [shaft-build.md](shaft-build.md).
"Have" means it's already in your stock.

## To order (checklist)
- [ ] **2 x flanged bushing**, nylon, black: uxcell 24pcs, 8 mm bore x 10.6 mm OD x 12 mm long (measured 12.37), 16 mm flange (measured 15.94) x 1.5 mm (Amazon, bought 2026-10-18, you have 24). Both go in the head.
- [ ] **1 x carbon fibre tube**, 8 mm OD x 6 mm ID, at least 60 mm long (cut to 54.9 mm). Check the 8 x 6 size is in the listing.
- [ ] **1 x Fischer ICK S R 28,5 x 6,5 pin heat sink**, Digikey part number **5496-ICKSR28,5x6,5-ND** ([listing](https://www.digikey.co.uk/en/products/detail/fischer-elektronik/ICK-S-R-28-5-x-6-5/26281969), confirmed the 6,5 version): Ø 28.5 mm, pins 4.5 mm high on a 2 mm plate (6.5 mm overall), 17.3 K/W natural convection, 5 K/W with forced air, 3.46 W at 60 °C, fixed with thermal foil or adhesive. Modelled with its real 45 pins (7 x 7 grid, corners missing, 3.6 mm pitch, 1.5 mm pins, 4.41 g); the printed head holds it with four corner tabs. Datasheet: `datasheets/Home - Fischerelektronik - ICK S R 28,5 x 6,5.pdf`. Why it is needed: [heat-sink-analysis.pdf](heat-sink-analysis.pdf).
- [ ] **1 x silicone thermal pad**, 1.5 mm thick (bought 2026-10-18: AIYUNNI 100 x 100 x 1.5 mm, 12 W/mK listed; plan on about 3 W/mK), cut to a 28 mm disc. It sits in a 1.4 mm gap behind the speaker, so it is squeezed a little.
- [ ] **1 x thermal conductive foil or adhesive** for the heat sink (Fischer WLFT 404 D 28,5 or the adhesive equivalent), sold separately. Check which fits the speaker pad.
- [ ] **1 x 30-minute structural epoxy**, only if you don't have one.
- [ ] **1 x medium (blue) thread-locker**, only if you don't have one.

## From stock (check before you order)
- [ ] **1 x vibration speaker**, Qian Yin 30 mm, 8 ohm 5 W, M5 centre stud, spiral spring. Keep the drive at about 1.5 to 2 W continuous (3.5 to 4 V RMS) because of heat, see [heat-sink-analysis.pdf](heat-sink-analysis.pdf); the TPA3118 at 12 V can push about 7 to 8 W, so cap it in firmware or gain.
- [ ] **1 x 35PRM3 3.5 mm jack** with its knurled nut.
- [ ] **M3 self-tapping screws**: 2 x 12 mm (nose), 2 x 10 mm (ears; 8 also works), 4 x 25 mm (grip columns; 20 also works).
- [ ] **Foam tape**, 1.4 mm thick: one wrap around the speaker's side only (about 15 mm wide, ends butted, not overlapped). The 3M tape (0.36 mm with liner) is too thin and is the spare option (`SOFT` 0.6).
- [ ] **Thin silicone wire**, two colours, 2 x 150 mm.
- [ ] **Solder**.

## Printed (4 parts, in the 3D model)
| Qty | Part | Notes |
|----:|------|-------|
| 1 | Body half, left (`Probe_Half_L`) | print flat on its split face, no supports; PETG, or ABS/ASA with an enclosure (not PLA; the speaker can get warm) |
| 1 | Body half, right (`Probe_Half_R`) | same; this is the smooth side with no visible screw holes |
| 1 | Shaft foot (`Shaft_Foot`) | 25 mm flange glued flat on the speaker's platform, 5.9 mm plug that glues 7.5 mm into the tube's rear end; PETG, flange down, about 1.7 g |
| 1 | Tip add-on (`Tip_Overlay_8mm`) | 8 mm diameter, domed, 10 mm past the tube end, with a 5.9 mm plug that glues into the tube; the tuning fork attaches here |

## Tools
Hand drill is not needed any more. You need: hacksaw or cut-off wheel for the carbon tube, files, fine sandpaper (220 and 400 grit), calipers, mask for cutting carbon, soldering iron, small screwdriver.

## Options and alternatives
- **Bronze bushings** (Uxcell 8 x 12 x 8 sintered bronze) were the first choice; dropped for nylon (quieter, no oil) after the noise complaint.
