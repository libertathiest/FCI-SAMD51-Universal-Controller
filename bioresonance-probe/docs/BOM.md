# Bioresonance probe (the wand) - bill of materials

Version 2026-10-11. Sizes come from the build script (`../mechanical/build_probe.py`); the full build steps are in
[build-instructions.md](build-instructions.md) and the shaft details in [shaft-build.md](shaft-build.md).
"Have" means it's already in your stock.

## Printed (3 parts)
| Qty | Part | Notes |
|----:|------|-------|
| 1 | Body half, left (`Probe_Half_L`) | print flat on its split face, no supports; ABS, ASA or PETG, not PLA (the speaker can get warm) |
| 1 | Body half, right (`Probe_Half_R`) | same; this is the smooth side with no visible screw holes |
| 1 | Tip add-on (`Tip_Overlay_8mm`) | 8 mm diameter, domed, 10 mm past the tube end, with a 5.9 mm plug that glues into the tube; the tuning fork attaches here |

## Buy
| Qty | Part | Spec | Source | Status |
|----:|------|------|--------|--------|
| 2 | Flanged bushing | 8 mm bore x 12 mm OD x 8 mm long (flange 16 x 2 mm included in the length), sintered bronze | [Uxcell 8x12x8 mm, 2-pack](https://www.walmart.com/ip/402853900) | buy |
| 1 | Carbon fibre tube | 8 mm OD x 6 mm ID, cut to 48 mm | [Ready Made RC, 1 m for $13.82](https://www.readymaderc.com/collections/airplanes/build-and-repair-parts/carbon-fiber-strips-tubes-spars/carbon-fiber-tubes) (check the 8 x 6 size is listed); aluminum alternative: [goBilda 4100 tube 6 x 8 mm](https://www.gobilda.com/4100-series-aluminum-tube-6mm-id-x-8mm-od-200mm-length/) | buy |
| 1 | Round rod for the plug | 6 mm diameter, aluminum or brass, about 100 mm (you need an 8 mm piece) | [Motedis 6 mm aluminum](https://www.motedis.es/en/Round-bar-Aluminium-6mm) or [RS PRO 6 mm brass](https://uk.rs-online.com/web/p/metal-bars-metal-rods/0682630) | buy |
| 1 | Aluminum disc (heat sink) | 30 mm diameter x 10 mm thick, about 19 g | 30 mm round aluminum bar, hacksaw a 10 mm slice; or [Edmund Optics 30 mm blank, part 85704](https://www.edmundoptics.com.tw/document/download/379192) | buy (optional) |
| 1 | Thermal pad | silicone, 1.5 mm thick, cut to a 28 mm disc | any 1.5 mm silicone pad | buy (with the disc) |
| 1 | Structural epoxy | 30 minute type (not 5 minute) | hardware store | have or buy |
| 1 | Thread-locker | medium strength (blue) | hardware store | have or buy |

## From your stock
| Qty | Part | Spec | Notes |
|----:|------|------|-------|
| 1 | Vibration speaker | Qian Yin 30 mm, spiral spring, M5 centre stud (4.9 mm, 2.65 mm tall above the springs), travel about 3 mm; labelled 4 ohm 8 W or 8 ohm 5 W | have (15); the TPA3118 can drive 4 ohm, but limit the drive level |
| 1 | 3.5 mm jack | Switchcraft 35PRM3 panel jack with its knurled nut | have; wire tip and ring only, nothing on the sleeve |
| 2 | M3 self-tapping screw | 16 mm | nose |
| 2 | M3 self-tapping screw | 8 mm | ears on top of the head |
| 4 | M3 self-tapping screw | 20 mm | grip columns |
| 1 | Foam tape | about 1.5 mm, closed cell | around the speaker's side only |
| 2 | Wire | thin silicone, about 150 mm each, two colours | speaker to jack |
| - | Solder | | jack lugs and speaker pads |

## Tools
M5 x 0.8 tap and tap handle (have), 4.2 mm drill bit, hand drill or drill press, small vise, hacksaw, files, fine sandpaper (220 and
400 grit), calipers, mask for cutting carbon, soldering iron, small screwdriver, 0.5 mm shim or feeler gauge.

## Options and alternatives
- **Without the heat sink:** set `HEATSINK_ON` to 0; skip the disc and the thermal pad.
- **Finned heat sink:** a turned finned cap runs cooler (34 °C per watt against 43 °C for the plain disc) but needs a lathe; a
  round pin-fin heat sink such as the Fischer ICK S R 28.5 x 12.5 would also work but is not modelled.
- **Plastic bushings** (igus iglidur GFM-0810-10 or GFM-0812-06) were considered and dropped for the 8 x 12 x 8 bronze ones.
