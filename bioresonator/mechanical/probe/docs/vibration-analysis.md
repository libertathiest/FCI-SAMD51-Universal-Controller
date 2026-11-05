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

## What a TPU ring does

A printed TPU ring at the rim, compressed by the lip, adds stiffness **in parallel** with the pad. Because
TPU is three to four orders stiffer than a thermal pad, even a small ring dominates:

| TPU | Ring | Stiffness | Resonance |
| --- | --- | --- | --- |
| 60A (E ~6 MPa) | 2 x 1.0 mm | 999 kN/m | **2554 Hz** |
| 60A | 3 x 1.0 mm | 1442 kN/m | 3011 Hz |
| 85A (E ~20 MPa) | 2 x 1.0 mm | 3330 kN/m | **4462 Hz** |
| 85A | 2 x 0.6 mm | 5550 kN/m | 5715 Hz |
| 95A (E ~45 MPa) | 2 x 1.0 mm | 7493 kN/m | 6620 Hz |

Any of them moves the resonance from inside the band to several times above the top fork. Even the softest,
60A at 2 x 1 mm, puts it at 2554 Hz — 2.7x clear of 963 Hz.

So the ring works two ways at once, and the stiffness is the bigger of them: it **moves the resonance out of
the band**, and TPU's high loss factor damps whatever is left. Preload matters as much as material — a ring
sized to be slightly compressed when the lip closes cannot rattle.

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
