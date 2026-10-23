# Bioresonance probe (the wand) - bill of materials

Version 2026-10-11, tidied 2026-10-17. Sizes come from the build script (`../mechanical/build_probe.py`); the full build steps are in
[build-instructions.md](build-instructions.md) and the shaft details in [shaft-build.md](shaft-build.md).
"Have" means it's already in your stock.

## To order (checklist)
- [ ] **2 x flanged bushing**, nylon, black: uxcell 24pcs, 8 mm bore x 10.6 mm OD x 12 mm long (measured 12.37), 16 mm flange (measured 15.94) x 1.5 mm (Amazon, bought 2026-10-18, you have 24). Both go in the head.
- [ ] **1 x carbon fibre tube**, 8 mm OD x 6 mm ID, at least 60 mm long (cut to 54.9 mm). Check the 8 x 6 size is in the listing.
- [ ] **1 x round rod**, 6 mm aluminum or brass, about 100 mm (only an 8 mm piece is used, for the plug).
- [ ] **1 x Fischer ICK S R 28,5 x 6,5 pin heat sink**, Digikey part number **5496-ICKSR28,5x6,5-ND** ([listing](https://www.digikey.co.uk/en/products/detail/fischer-elektronik/ICK-S-R-28-5-x-6-5/26281969), confirmed the 6,5 version): Ø 28.5 mm, pins 4.5 mm high on a 2 mm plate (6.5 mm overall), 17.3 K/W natural convection, 5 K/W with forced air, 3.46 W at 60 °C, fixed with thermal foil or adhesive. Replaces the 30 mm bar disc. [Fischer datasheet](https://www.fischerelektronik.de/web_fischer/en_GB/VA/ICKSR28.5x6.5/datasheet.xhtml) (pin layout; download the PDF).
- [ ] **1 x thermal conductive foil or adhesive** for the heat sink (Fischer WLFT 404 D 28,5 or the adhesive equivalent), sold separately. Check which fits the speaker pad.
- [ ] **1 x M5 x 0.8 tap** (a taper and plug set is fine, with a tap handle) **and a 4.2 mm drill bit**, if the old tap does not turn up. The plug is tapped straight through, so no bottoming tap is needed.
- [ ] **1 x 30-minute structural epoxy**, only if you don't have one.
- [ ] **1 x medium (blue) thread-locker**, only if you don't have one.

## From stock (check before you order)
- [ ] **1 x vibration speaker**, Qian Yin 30 mm, 8 ohm 5 W, M5 centre stud, spiral spring. Limit the drive to under 5 W (the TPA3118 at 12 V can push about 7 to 8 W).
- [ ] **1 x 35PRM3 3.5 mm jack** with its knurled nut.
- [ ] **M3 self-tapping screws**: 2 x 12 mm (nose), 2 x 10 mm (ears; 8 also works), 4 x 25 mm (grip columns; 20 also works).
- [ ] **Foam tape**, 1.4 mm thick: one wrap around the speaker's side only (about 15 mm wide, ends butted, not overlapped). The 3M tape (0.36 mm with liner) is too thin and is the spare option (`SOFT` 0.6).
- [ ] **Thin silicone wire**, two colours, 2 x 150 mm.
- [ ] **Solder**.

## Printed (3 parts, in the 3D model)
| Qty | Part | Notes |
|----:|------|-------|
| 1 | Body half, left (`Probe_Half_L`) | print flat on its split face, no supports; PETG, or ABS/ASA with an enclosure (not PLA; the speaker can get warm) |
| 1 | Body half, right (`Probe_Half_R`) | same; this is the smooth side with no visible screw holes |
| 1 | Tip add-on (`Tip_Overlay_8mm`) | 8 mm diameter, domed, 10 mm past the tube end, with a 5.9 mm plug that glues into the tube; the tuning fork attaches here |

## Tools
M5 x 0.8 tap and tap handle (have), 4.2 mm drill bit, hand drill or drill press, small vise, hacksaw, files, fine sandpaper (220 and
400 grit), calipers, mask for cutting carbon, soldering iron, small screwdriver, 0.5 mm shim or feeler gauge.

## Options and alternatives
- **Without the heat sink:** set `HEATSINK_ON` to 0; skip the disc and the thermal pad.
- **Finned heat sink:** a turned finned cap runs cooler (34 °C per watt against 43 °C for the plain disc) but needs a lathe; a
  round pin-fin heat sink such as the Fischer ICK S R 28.5 x 12.5 would also work but is not modelled.
- **Bronze bushings** (Uxcell 8 x 12 x 8 sintered bronze) were the first choice; dropped for nylon (quieter, no oil) after the noise complaint.
