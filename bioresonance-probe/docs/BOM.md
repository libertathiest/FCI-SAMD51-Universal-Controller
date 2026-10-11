# Bioresonance probe - bill of materials (2026-10-10)

Build: see `STATUS.md` for the design and `../mechanical/build_probe.py` for the body.

| Qty | Part | Spec | Source / status | Notes |
|----:|------|------|-----------------|-------|
| 2 | Printed body halves (left, right) | Probe_Half_L / Probe_Half_R | print | each half flat on its split face, no supports; material TBD |
| 1 | Vibration speaker | Qian Yin 30 mm, spiral spring, M5 centre stud (4.9 mm measured) | in stock (15) | the photographed unit is labelled 4 ohm 8 W; 8 ohm 5 W version also in stock; stud tip about 2.5 mm above the rim |
| 1 | Shaft (hollow) | 8 mm rod, 50.0 mm long; drill a 6 mm bore 34 mm deep from the tip (1 mm wall), leave the rear 16 mm solid and tap it M5 x 4 deep; sticks out 12 mm at the nose | turn on the lathe | about 4 g in aluminum (6061, hard-anodized or polished), 11.7 g in stainless; a solid rod would be 6.8 / 19.9 g. Aluminum against bronze bushings can wear or gall: smooth finish, a little oil, or stainless if it does |
| 2 | Flanged bushing | 8 mm bore x 12 mm OD x 8 mm long, flange 16 mm x 2 mm, sintered bronze, self-lubricating | [Uxcell 8x12x8 mm, 2-pack](https://www.walmart.com/ip/402853900) | decided 2026-10-10; length includes the flange; press into the printed pockets (pocket 12.1 mm) |
| 1 | 3.5 mm jack | Switchcraft 35PRM3, panel mount | in stock | butt of the grip, 1.5 mm wall; tip/ring only (bridged amplifier output, nothing on the sleeve) |
| 2 | M3 self-tapping screw | 16 mm | stock | nose, through the solid plug |
| 2 | M3 self-tapping screw | 8 mm | stock | ears on top of the head |
| 4 | M3 self-tapping screw | 25 mm | stock | columns in the grip |
| 1 | Heat-sink cap (optional) | aluminum, 31.2 mm dia x 10 mm body, 21.6 mm boss sticking out 3 mm past the printed lip, two ring grooves turned in the back as fins, half-round wire notch at the bottom; about 24 g | turn on the lathe | set `HEATSINK_ON` to 0 in the sheet to remove it and the printed rear wall returns |
| 1 | Thermal pad (with the cap) | silicone, 1.5 mm, cut to a 28 mm disc with the wire notch | buy | sits between the speaker's back face and the cap; this is the `SPK_BACK_PAD` gap |
| 1 | Foam tape | about 1.5 mm, closed cell | stock | wrap around the speaker's side only (not behind it, with the cap); thickness is `SOFT` in the sheet |
| 1 | Thread-locker | for M5 | stock | shaft onto the stud: only about 3.5 mm of stud to hold |
| 2 | Wire | thin silicone, about 150 mm each | stock | speaker pads (bottom) to the jack lugs, straight down the 6 mm wire hole and along the grip |

Not bought: the nylon / igus options (iglidur GFM-0810-10, GFM-0812-06) were considered and
dropped in favour of the 8 x 12 x 8 bronze bushings, which match the 12 mm pockets.
