# BioResonator handheld - export the enclosure for printing
#
# Run this (Macro > Macros... > Execute, or freecadcmd) after build_bioresonator.py.  It writes STEP files only,
# next to BioResonator-Handheld.FCStd:
#   BioResonator-Handheld.step                  assembly: front shell, back shell, button plunger, logo inlay, rims
#   BioResonator-Handheld-Front_Shell.step       print face-down
#   BioResonator-Handheld-Back_Shell.step
#   BioResonator-Handheld-Button_Plunger.step
#   BioResonator-Handheld-Front_Rim.step / _Back_Rim.step   edge rims, printed on their own and glued on
#   BioResonator-Handheld-Logo_Inlay.step        logo + clear back layer; fits the front shell exactly
#   BioResonator-Handheld-Display_coupon.step    head of the front half only - quick display fit test
# Same export settings as the FCI export (export_handheld.py).

import os
import FreeCAD as App
import Import
import Part
from FreeCAD import Vector as V

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in dir() else os.path.expanduser(
    "~/Documents/FCI-SAMD51-Universal-Controller/bioresonator/mechanical")
SRC = os.path.join(HERE, "BioResonator-Handheld.FCStd")

doc = App.ActiveDocument
if doc is None or doc.getObject("Back_Shell") is None:
    doc = App.openDocument(SRC)
out = os.path.dirname(doc.FileName)

parts = [doc.getObject(n) for n in ("Front_Shell", "Back_Shell", "Button_Plunger")]
missing = [n for n, o in zip(("Front_Shell", "Back_Shell", "Button_Plunger"), parts) if o is None]
if missing:
    raise RuntimeError(f"run build_bioresonator.py first - missing {missing}")
for extra in ("Logo_Inlay", "Front_Rim", "Back_Rim"):    # only when LOGO_FRONT_ON / RIM_ON are 1
    o = doc.getObject(extra)
    if o is not None:
        parts.append(o)

written = []
# curve and precision modes so the STEP re-reads cleanly
Part.setStaticValue("write.surfacecurve.mode", "1")
Part.setStaticValue("write.precision.mode", "1")
Part.setStaticValue("write.precision.val", "1e-6")
step = os.path.join(out, "BioResonator-Handheld.step")
Import.export(parts, step)
written.append(step)
def write_step(shape, f):
    """Exact solid (no mesh) - the printer's slicer meshes it."""
    shape.exportStep(f)
    written.append(f)


for o in parts:
    # The front shell used to need toNurbs() here, because the plain STEP re-read with 0 solids.  That was
    # the logo letters' offset crossing itself, fixed in build_bioresonator.py (2026-11-03); the plain shell
    # now round-trips as one closed solid, volume-exact to four decimals, with 4 of its 2415 faces failing
    # the per-face check.  toNurbs re-fitted every face into a spline and handed the file back with 631
    # failing faces and 1267 BOP errors on the solid.  Write the exact solid.
    write_step(o.Shape, os.path.join(out, f"BioResonator-Handheld-{o.Name}.step"))

# display test coupon: just the head of the front half - window, bevel, polycarbonate pocket,
# rails and the four display screw bosses.  Prints face-down, quickly.
front = doc.getObject("Front_Shell")
disp = doc.getObject("Disp_PCB")
if disp is None:
    App.Console.PrintError("WARNING: no display model found - display coupon not written\n")
else:
    db, fb = disp.Shape.BoundBox, front.Shape.BoundBox
    cut = Part.makeBox(fb.XLength + 2, fb.YMax - (db.YMin - 6) + 1, fb.ZLength + 2,
                       V(fb.XMin - 1, db.YMin - 6, fb.ZMin - 1))
    coupon = front.Shape.common(cut)
    write_step(coupon, os.path.join(out, "BioResonator-Handheld-Display_coupon.step"))
    App.Console.PrintMessage(f"Bioresonator export: display coupon {coupon.BoundBox.XLength:.0f} x "
                             f"{coupon.BoundBox.YLength:.0f} x {coupon.BoundBox.ZLength:.0f} mm\n")

# read the printed parts back and run the geometry check on them
for o in parts:
    f = os.path.join(out, f"BioResonator-Handheld-{o.Name}.step")
    r = Part.Shape(); r.read(f)
    bad = 0
    for fc in r.Faces:
        try:
            fc.check(True)
        except Exception:
            bad += 1
    msg = (f"Bioresonator export check: {o.Name}: {len(r.Solids)} solid(s), closed {all(x.isClosed() for x in r.Shells)}, "
           f"{bad} face(s) failing the geometry check\n")
    (App.Console.PrintMessage if bad == 0 and len(r.Solids) >= 1 else App.Console.PrintWarning)(msg)

for f in written:
    App.Console.PrintMessage(f"Bioresonator export: {os.path.basename(f)}  ({os.path.getsize(f) / 1e6:.1f} MB)\n")
App.Console.PrintMessage(f"Bioresonator export: done -> {out}\n")
