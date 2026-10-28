# Shaft: how to build it (carbon tube + printed foot)

The shaft is an 8 x 6 mm carbon tube. It cannot be tapped, and the aluminum plug that used to carry an M5 thread was too much work. Now the
speaker's moving platform (25 mm diameter, flush with the M5 stud top) carries a **printed foot** glued flat on it. The foot has a 5.9 mm plug
that glues into the tube, so the push goes platform -> foot -> tube. No lathe, no drilling, no tapping.

```
  speaker platform (25 mm, flush with the M5 stud)              tip add-on (printed, 8 mm)
        |                                                         |
   +----+-------------------------------------------------+------+-------
   |foot|              carbon tube 8 x 6 x 54.9              | plug |  dome
   +----+-------------------------------------------------+------+-------
   flange 1.6 + cone 1.4 = 3.0 high, plug 7.5 into the tube
```

Overall shaft length 57.9 mm from the foot's underside to the tube's front end (the tube is 54.9 mm, the foot is 3.0 mm high). The foot's
underside is the shaft's rear face, glued to the platform. All sizes come from `build_probe.py` (`PLAT_D`, `FOOT_T`, `FOOT_BLEND`, `FOOT_PLUG_L`, `STUD_H`).

## Parts
| Part | Size | Material |
|---|---|---|
| Tube | 8 mm OD x 6 mm ID x 54.9 mm | carbon fibre |
| Foot (`Shaft_Foot`) | 25 mm flange 1.6 mm thick, cone 1.4 mm up to an 8 mm hub, 5.9 mm plug 7.5 mm long; about 1.7 g | printed PETG, flange down |
| Tip add-on | 8 mm diameter, domed, 10 mm past the tube, 5.9 mm plug 8 mm long | printed |

## Assembly
1. Cut the tube to 54.9 mm with a fine blade or a cut-off wheel, wearing a mask. Carbon dust is a lung irritant, so wet cutting is better.
   Deburr and sand the ends square on flat sandpaper. Check it slides freely through a bushing.
2. Roughen the inside of the tube's rear end with 220 grit on a stick and degrease with alcohol. Lightly roughen the foot's plug too.
3. Coat the foot's plug and the tube bore with a 30-minute structural epoxy. Push the plug in until the tube's end sits on the foot's hub.
   Wipe off any squeeze-out. Stand the tube and foot upright on the flat flange while it cures so the tube is square to the flange.
4. Glue the tip add-on's plug into the front end the same way.
5. When the speaker is in the open half of the case, put a thin film of epoxy or cyanoacrylate on the flange's underside and press it flat on
   the speaker's platform, centred on the stud. Hold it square until it sets.

## Is the glue joint strong enough?
The load is the shaft's mass times its acceleration, about 0.1 to 0.5 N. A 25 mm flange glued to the platform and a plug glued into the tube
have areas of several hundred mm^2, so strength is not the issue. The things to watch are the flange staying flat and the tube staying square.

## Changes you may see
The foot is plastic (about 1.7 g) where the old plug was aluminum (about 0.2 g), so the moving mass is about 1.5 g higher, which lowers the
resonance slightly. The sweep after assembly will show the real value.

## Measured on your speaker (2026-10-11 and 2026-10-28)
- Stud: M5 (4.9 mm), 2.65 mm tall above the springs. The 25 mm platform is flush with the stud top (assumed 2.65 mm above the rim: `STUD_H`).
- Travel: about 3 mm, so the model leaves 4.0 mm of stroke room above the foot.

## Still to measure
- The platform's real height above the rim and its exact diameter (the model uses 2.65 mm and 25 mm).
- The inside diameter of the rim ring, which has to leave room for the 25 mm platform plus a 1 mm clearance (`R_FRONT` 13.5 mm).
