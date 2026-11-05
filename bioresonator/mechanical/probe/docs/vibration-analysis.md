# Heat sink vibration — why it rings, and what a TPU ring does

2026-11-04. Written after the user reported that the heat sink is taking a toll from vibration, and that
**touching it drastically reduces the vibration** — the tell that it is resonating rather than coming loose.

The same user report notes the sink is thermally over-delivering: it cannot be made hot at full output,
against the 2 W cap in [probe sweep limits]. That margin is what pays for everything below.

## What is vibrating

| Part | Volume | Mass | Size |
| --- | --- | --- | --- |
| Heatsink_Cap_Al (Fischer ICK S R 28,5 x 6,5) | 1633.7 mm3 | **4.41 g** | 28.5 x 28.5 x 6.5 |
| Speaker_30mm | 11308.6 mm3 | ~22.6 g | 30.0 x 30.9 x 17.65 |
| Shaft_Foot (PETG) | 1316.3 mm3 | 1.67 g | 25 x 25 x 10.5 |
| Tip_Overlay_8mm | 654.4 mm3 | 0.83 g | 8 x 8 x 18 |
| Probe half, each | ~39.5 cm3 | ~50 g | 19 x 143.45 x 81.23 |

The cap is held by the printed lip (`CAP_LIP_T` 4.5 mm) against a 1.4 mm thermal pad. Mechanically that is a
4.41 g mass on a soft spring — the classic recipe for a resonator.

Drive band, from `gen_titles.h`: **128, 174, 285, 396, 417, 528, 639, 741, 852, 963 Hz**.

## Which mode it is

**Not the disc bending.** Treating the 2 mm aluminium base plate as a free circular plate, with
D = Eh3/12(1-v2) = 51.6 N.m, the first flexural mode is about **12.7 kHz**. The pins lower that, but nowhere
near the top fork at 963 Hz. The cap is not drumming.

**It is the cap bouncing on the pad.** One degree of freedom, k = EA/t over the 638 mm2 face:

| Pad modulus | Stiffness | Resonance |
| --- | --- | --- |
| 50 kPa | 22.8 kN/m | **362 Hz** |
| 100 kPa | 45.6 kN/m | **512 Hz** |
| 300 kPa | 136.7 kN/m | **886 Hz** |
| 500 kPa | 227.8 kN/m | 1144 Hz |
| 1000 kPa | 455.7 kN/m | 1618 Hz |

Thermal pads are soft — tens to a few hundred kPa is the usual range — so this resonance lands **inside or
just above the drive band**. Three of the ten presets (396, 417, 528) sit in the middle of it and 852 and 963
sit at the top. That is consistent with the sink misbehaving on some notes and not others, and with a hand
killing it: a hand adds mass and a great deal of loss to a lightly damped 1-DOF system.

The pad modulus is not known here. It is the one number worth measuring, and the band above is wide because
of it.

## What TPU at the rim does

TPU added behind the cap's rim acts **in parallel** with the pad. TPU is three to four orders stiffer than a
thermal pad, so even a little of it dominates the stiffness and moves the resonance up.

A full annulus is not available, though. The pin grid is 7 x 7 with the corners missing, and the outermost
pins — the (3,2) positions — sit at radius 12.98 against the cap's 14.25. A ring at the rim fouls them; the
first attempt did, by 11 mm3. Only the diagonals are clear, which is also where the lip's four tabs are.

So it is **four pads, 2.6 mm diameter on a 12.9 mm diagonal radius**, spanning 11.6 to 14.2 and clearing
those pins by 0.5 mm. Total area 21.2 mm2, against the 151 mm2 a full ring would have had — so the effect is
real but smaller, and the choice of TPU now matters:

| TPU | Pad thickness | Stiffness | Resonance |
| --- | --- | --- | --- |
| 60A (E ~6 MPa) | 1.0 mm | 264 kN/m | 1232 Hz |
| 60A | 0.6 mm | 349 kN/m | 1416 Hz |
| 85A (E ~20 MPa) | 1.0 mm | 561 kN/m | **1796 Hz** |
| 85A | 0.6 mm | 845 kN/m | 2203 Hz |
| 95A (E ~45 MPa) | 1.0 mm | 1092 kN/m | 2505 Hz |
| 95A | 0.6 mm | 1729 kN/m | 3152 Hz |

Against a top fork of 963 Hz, soft 60A at 1 mm leaves only 1.3x of margin — not enough, given that a printed
pad is softer than solid TPU and the pad modulus is a guess. **85A or harder**, and thinner rather than
thicker, is the way: 85A at 1 mm gives 1.9x and 95A at 0.6 mm gives 3.3x.

Thinner is stiffer, so if the first print still rings, reduce `DAMP_T` before reaching for anything else.

## Recommendation

1. **Prove it with tape first.** VHB or similar between the cap's rim and the lip, before anything is
   modelled. Viscoelastic between two stiff faces is constrained-layer damping and kills ringing hard. If a
   tape shim fixes it, the diagnosis above is right and the ring is worth cutting into the model.
2. **Then the ring**, as a pocket behind the cap's rim with its own parameter beside `CAP_LIP_T`, sized for
   slight compression. Stiffer TPU is better here, not softer — the goal is to raise the resonance, not to
   isolate the cap.
3. **Do not soften the drive path.** The PETG foot is stiff and well bonded on purpose: the actuator's motion
   is meant to reach the tube. TPU anywhere between speaker and tube costs output at the tip.

## Caveats

One-degree-of-freedom hand calculations, not FEA. The pad's modulus is assumed across a range rather than
measured, and TPU moduli vary with shore hardness, infill and print direction — a printed ring is not solid
TPU and will be softer than the table says. The disc calculation treats the base plate as free and uniform,
ignoring the pins. Treat the numbers as showing which mechanism and which direction, not as predictions.
