# Shaft: how to build it (carbon tube + aluminum plug)

Why a plug: the carbon tube (8 mm OD, 6 mm ID, 1 mm wall) cannot be tapped. An M5 thread needs a
4.2 mm hole, which leaves no wall, and threads cut in carbon crush and delaminate. So the tube only
carries the push, and a small turned aluminum plug carries the M5 thread.

```
 speaker stud (M5, 2.65 mm above the springs)                                     tip add-on (printed, 8 mm)
        |                                                              |
   +----+---------------------------------------------------------+----+--------
   |plug|                    carbon tube 8 x 6 x 48                |plug|  dome
   +----+---------------------------------------------------------+----+--------
   <-8->                                                           <-8->
   M5 tapped 3.5 deep                                              5.9 mm plug, glued
```

Overall shaft length 48.5 mm: the tube is 48 mm and the plug stands 0.5 mm out of its rear end. The
plug's end face sits on the speaker's hub, and the tip add-on adds 10 mm beyond the tube end. All sizes come from the build script
(`SHAFT_BORE_D`, `SHAFT_BORE_DEPTH`, `SHAFT_TAP_DEPTH`, `STUD_H`, `TIP_LEN`, `TIP_PLUG_L`).

## Parts
| Part | Size | Material |
|---|---|---|
| Tube | 8 mm OD x 6 mm ID x 48 mm (full length) | carbon fibre |
| Plug | 5.95 mm diameter x 8 mm long: 7.5 mm glued inside the tube, 0.5 mm stands out the rear (see below) | aluminum 6061 (brass also fine) |
| Tip add-on | 8 mm diameter, domed, 10 mm past the tube, 5.9 mm plug 8 mm long | printed |

## The plug (no lathe: hacksaw, drill and your M5 tap)
Buy 6 mm round rod, aluminum or brass (a metric 6 mm round; 1/4 inch = 6.35 mm is too big for the 6.0 mm bore).
1. Check the rod fits the tube bore. If it is a hair too big, polish it with 400 grit wrapped around it until it
   slides in with a very small gap (a glue line up to about 0.1 mm is fine for epoxy).
2. While the rod is still long, clamp it in a vise (soft jaws, or wrap it in a rag) with 20 mm sticking up. Drill 4.2 mm
   down the end, about 5 mm deep (tape on the drill bit as a depth flag), then tap M5 x 0.8, 3.5 mm deep. The long rod
   makes it easy to keep everything straight. Lightly countersink the mouth with a larger drill by hand.
3. Hacksaw the plug off at 8 mm long, file the cut end flat and square, and chamfer the end that goes into the tube.
4. Optional: two or three light file or hacksaw nicks around the plug give the epoxy something to grip. They are not needed.

## Assembly
1. Cut the tube to 48 mm with a fine blade or a cut-off wheel, wearing a mask. Carbon dust is a lung
   irritant, so wet cutting is better. Deburr and sand the ends square on flat sandpaper.
2. Roughen the inside of the tube end with 220 grit on a stick, then degrease with alcohol. Do the
   same to the plug.
3. Mix a structural epoxy (30 minute type, not the 5 minute type) and coat the plug and the tube bore.
   Push the plug in until it stands 0.5 mm out of the tube end (use a 0.5 mm shim or a feeler gauge against a flat
   surface). Wipe off any squeeze-out and keep epoxy out
   of the thread. Let it cure fully.
4. Check that the finished shaft slides freely through both bushings.
5. Screw it onto the speaker stud with a drop of medium (blue) thread-locker. Hold the tube by hand
   and turn until the face seats on the hub, then stop. Do not overtighten.
6. Glue the tip add-on's plug into the front end of the tube the same way.

## Is the glue joint strong enough?
My estimates: the epoxy area is about 150 mm^2 (the plug's wall area), which should hold well over
1 kN. The thread shear area is about 19 mm^2 for the 2.65 mm of engagement, which is still thousands of newtons in aluminum. The
actual load is the shaft's mass times its acceleration, about 0.1 to 0.5 N. So strength is not the
issue. The real risk is thread loosening from vibration, which is why the thread-locker matters, and
the stud is only 2.65 mm tall, about three thread pitches, which is not much to hold on to.

## Measured on your speaker (2026-10-11)
- Stud: M5 (4.9 mm), 2.65 mm tall above the springs.
- Hub: the flat disc around the stud's base is 8 mm across, the same as the tube. The tube can sit on the stud
  without going into the spring cut. Even so, the plug stands 0.5 mm proud, so only the 6 mm plug touches the hub
  and the tube's edge can never catch the spring arms.
- Travel: about 3 mm, so the model leaves 4.5 mm between the rear bushing and the shaft's rear face.

## Still to measure
- **Spring depth below the rim.** The model assumes the springs are level with the rim (`HUB_BELOW_RIM` 0), because
  your 2.65 mm from the springs matches the 2.5-3 mm you saw above the rim. Measure the depth from the rim down to
  the spring surface and set `HUB_BELOW_RIM`.
- **Removing the shaft.** With thread-locker on, it can still be unscrewed by hand-twisting the tube,
  but it takes some force. A drop of blue locker is meant to allow that.
