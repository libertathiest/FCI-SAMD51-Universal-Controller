# FCI SAMD51 Universal Controller - export the handheld enclosure for printing
#
# Run this (Macro > Macros... > Execute) once the design is final.  It writes STEP files only,
# next to FCI-Handheld.FCStd:
#   FCI-Handheld.step                  assembly: front shell, back shell, button plunger, clear logo inlay
#   FCI-Handheld-Front_Shell.step       print face-down
#   FCI-Handheld-Back_Shell.step
#   FCI-Handheld-Button_Plunger.step
#   FCI-Handheld-Front_Rim.step / _Back_Rim.step   edge rims in their own colour; fit the shells exactly
#   FCI-Handheld-Logo_Inlay.step        clear PETG logo + back layer; fits the front shell exactly (multicolour)
#   FCI-Handheld-Board_model.step       full-detail board model (all components)
#   FCI-Handheld-Display_coupon.step    head of the front half only - quick display fit test
#   FCI-Handheld-RJ12_coupon_front.step / _back.step   slice of both shells around the RJ12 jack
#   FCI-Handheld-Board_fitcheck.step    simplified board for test prints: real outline,
#                                      holes, edge connectors + SW2, tall parts as blocks

import os
import FreeCAD as App
import Import
import Part

doc = App.ActiveDocument
if doc is None or doc.getObject("Back_Shell") is None:
    try:
        here = os.path.dirname(os.path.abspath(__file__))
    except NameError:
        here = os.path.expanduser("~/Documents/FCI-SAMD51-Universal-Controller/FCI-controller/mechanical/enclosure-handheld")
    doc = App.openDocument(os.path.join(here, "FCI-Handheld.FCStd"))
out = os.path.dirname(doc.FileName)

parts = [doc.getObject(n) for n in ("Front_Shell", "Back_Shell", "Button_Plunger")]
missing = [n for n, o in zip(("Front_Shell", "Back_Shell", "Button_Plunger"), parts) if o is None]
if missing:
    raise RuntimeError(f"run build_handheld.py first - missing {missing}")
for extra in ("Logo_Inlay", "Front_Rim", "Back_Rim"):    # only when LOGO_FRONT_ON / RIM_ON are 1
    o = doc.getObject(extra)
    if o is not None:
        parts.append(o)

openings = doc.getObject("Openings")
if openings is None or len(openings.Group) < 3:
    App.Console.PrintError("WARNING: connector openings missing - run build_handheld.py first\n")

written = []
# Write pcurves and a tight precision: with the defaults the STEP file re-reads with hundreds of faces
# failing a geometry check (invalid curve on surface), though the model itself is fine.
Part.setStaticValue("write.surfacecurve.mode", "1")
Part.setStaticValue("write.precision.mode", "1")
Part.setStaticValue("write.precision.val", "1e-6")
step = os.path.join(out, "FCI-Handheld.step")
Import.export(parts, step)
written.append(step)
def write_step(shape, f):
    """Exact solid (no mesh) - the printer's slicer meshes it."""
    shape.exportStep(f)
    written.append(f)


for o in parts:
    # The front shell used to need toNurbs() here, because the plain STEP re-read with 0 solids.  That was
    # the logo letters' offset crossing itself, fixed in build_handheld.py; the plain shell now round-trips
    # closed and volume-exact, while toNurbs re-fitted every face into a spline and handed the file back
    # with 506 faces failing the geometry check.  Write the exact solid.
    write_step(o.Shape, os.path.join(out, f"FCI-Handheld-{o.Name}.step"))
board = doc.getObject("Board_Solid")
if board is not None:                 # full-detail board, colours kept
    f = os.path.join(out, "FCI-Handheld-Board_model.step")
    Import.export([board], f)
    written.append(f)

# fit-check board: the real board outline + holes, the edge connectors and SW2
# exactly as modelled, every other tall part as a clean block, nothing below the
# board - prints face-up flat on the bed with no supports.
if board is not None:
    import Part
    from FreeCAD import Vector as V
    solids = board.Shape.Solids
    pcb = max((x for x in solids if abs(x.BoundBox.ZLength - 1.6) < 0.2), key=lambda x: x.Volume)
    pb = pcb.BoundBox
    btn = None
    sp = doc.getObject("Button_Plunger")
    if sp is not None:
        btn = sp.Shape.BoundBox.Center
    keep = [pcb]
    for x in solids:
        if x.isSame(pcb):
            continue
        b = x.BoundBox
        edge = b.YMin < pb.YMin - 0.05                    # USB, DC jack, power switch
        is_sw2 = btn is not None and abs(b.Center.x - btn.x) < 4 and abs(b.Center.y - btn.y) < 4
        if edge:                                          # front profile through the wall + body inside
            pts = [q for q in x.tessellate(0.1)[0] if q.y < pb.YMin]
            if pts:
                xs, zs = [q.x for q in pts], [q.z for q in pts]
                keep.append(Part.makeBox(max(xs) - min(xs), pb.YMin - b.YMin, max(zs) - max(min(zs), pb.ZMin),
                                         V(min(xs), b.YMin, max(min(zs), pb.ZMin))))
            keep.append(Part.makeBox(b.XLength, b.YMax - pb.YMin, b.ZMax - pb.ZMax, V(b.XMin, pb.YMin, pb.ZMax)))
        elif is_sw2 or b.ZMax > pb.ZMax + 2.5:            # SW2 / tall part: clean block of its outline
            keep.append(Part.makeBox(b.XLength, b.YLength, b.ZMax - pb.ZMax,
                                     V(b.XMin, b.YMin, pb.ZMax)))
    fit = keep[0]
    for x in keep[1:]:
        try:
            fit = fit.fuse(x)
        except Exception:
            fit = Part.makeCompound([fit, x])
    fit = fit.common(Part.makeBox(400, 400, 100, V(-200, -200, pb.ZMin)))   # nothing below the board
    fit = fit.removeSplitter()
    write_step(fit, os.path.join(out, "FCI-Handheld-Board_fitcheck.step"))
    App.Console.PrintMessage(f"FCI export: fit-check board from {len(keep)} parts, "
                             f"{fit.BoundBox.XLength:.1f} x {fit.BoundBox.YLength:.1f} x {fit.BoundBox.ZLength:.1f} mm\n")

# display test coupon: just the head of the front half - window, bevel,
# polycarbonate pocket, rails and snap clips.  Prints face-down, quickly.
front = doc.getObject("Front_Shell")
disp = doc.getObject("Disp_PCB") or doc.getObject("Display_reference")   # display board outline
if disp is None:
    App.Console.PrintError("WARNING: no display model found - display coupon not written\n")
if front is not None and disp is not None:
    import Part
    from FreeCAD import Vector as V
    db, fb = disp.Shape.BoundBox, front.Shape.BoundBox
    cut = Part.makeBox(fb.XLength + 2, fb.YMax - (db.YMin - 6) + 1, fb.ZLength + 2,
                       V(fb.XMin - 1, db.YMin - 6, fb.ZMin - 1))
    coupon = front.Shape.common(cut)
    write_step(coupon, os.path.join(out, "FCI-Handheld-Display_coupon.step"))
    App.Console.PrintMessage(f"FCI export: display coupon {coupon.BoundBox.XLength:.0f} x "
                             f"{coupon.BoundBox.YLength:.0f} x {coupon.BoundBox.ZLength:.0f} mm\n")

# RJ12 test coupon: a slice of both shells around the jack (the wall pad and slot that sit in the jack's groove, half in each shell).
# Two small parts, front and back, that mate at the parting line like the real case.
rjref = doc.getObject("RJ12_Jack_reference")
back = doc.getObject("Back_Shell")
if rjref is None or front is None or back is None:
    App.Console.PrintError("WARNING: no RJ12 jack model - RJ12 coupon not written\n")
else:
    import Part
    from FreeCAD import Vector as V
    jb = rjref.Shape.BoundBox
    mx, my_back, my_front = 9.0, 6.0, 1.0              # margins: cradle walls + stops behind, a little outside the wall
    for nm, shp in (("front", front.Shape), ("back", back.Shape)):
        sb = shp.BoundBox
        cut = Part.makeBox(jb.XLength + 2 * mx, jb.YLength + my_back + my_front, sb.ZLength + 2,
                           V(jb.XMin - mx, jb.YMin - my_back, sb.ZMin - 1))
        piece = shp.common(cut)
        write_step(piece, os.path.join(out, f"FCI-Handheld-RJ12_coupon_{nm}.step"))
        App.Console.PrintMessage(f"FCI export: RJ12 coupon {nm}: {piece.BoundBox.XLength:.1f} x "
                                 f"{piece.BoundBox.YLength:.1f} x {piece.BoundBox.ZLength:.1f} mm, {len(piece.Solids)} solid(s)\n")

# read the printed parts back and run the geometry check on them
for nm in ("Front_Shell", "Back_Shell", "Button_Plunger"):
    f = os.path.join(out, f"FCI-Handheld-{nm}.step")
    r = Part.Shape(); r.read(f)
    bad = 0
    for fc in r.Faces:
        try:
            fc.check(True)
        except Exception:
            bad += 1
    msg = (f"FCI export check: {nm}: {len(r.Solids)} solid(s), closed {all(x.isClosed() for x in r.Shells)}, "
           f"{bad} face(s) failing the geometry check\n")
    (App.Console.PrintMessage if bad == 0 and len(r.Solids) == 1 else App.Console.PrintWarning)(msg)

for f in written:
    App.Console.PrintMessage(f"FCI export: {os.path.basename(f)}  ({os.path.getsize(f) / 1e6:.1f} MB)\n")
App.Console.PrintMessage(f"FCI export: done -> {out}\n")
