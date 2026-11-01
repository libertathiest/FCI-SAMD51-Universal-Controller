# FCI logo snap coupon: a small piece of the front shell around the logo window, and the clear logo insert
# that snaps into it.  Test print: fit the insert into the shell piece before printing the whole front.
# Run with freecadcmd.  Reads FCI-Handheld.FCStd (run build_handheld.py first).  Writes STEP files next to it:
#   FCI-Logo-Snap-Shell-Coupon.step    front shell piece around the logo window (print face-down)
#   FCI-Logo-Snap-Insert-Coupon.step   the clear logo insert (plate, bead, letters)

import os
import FreeCAD as App
import Part

V = App.Vector
HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in dir() else os.path.expanduser(
    "~/Documents/FCI-SAMD51-Universal-Controller/FCI-controller/mechanical/enclosure-handheld")
doc = App.openDocument(os.path.join(HERE, "FCI-Handheld.FCStd"))

shell = doc.getObject("Front_Shell").Shape
insert = doc.getObject("Logo_Inlay").Shape

# window around the logo: the insert's footprint plus a 6 mm rim of shell on every side
ib = insert.BoundBox
M = 6.0
box = Part.makeBox(ib.XLength + 2 * M, ib.YLength + 2 * M, 10.0,
                   V(ib.XMin - M, ib.YMin - M, ib.ZMin - 3.0))
shell_piece = shell.common(box).removeSplitter()
insert_piece = insert.common(box).removeSplitter()

for name, shape in (("Shell", shell_piece), ("Insert", insert_piece)):
    if name == "Shell":
        shape = shape.toNurbs()          # the plain STEP re-reads with 0 solids (open shells), as for the front shell
    solids = len(shape.Solids)
    path = os.path.join(HERE, f"FCI-Logo-Snap-{name}-Coupon.step")
    shape.exportStep(path)
    back = Part.read(path)
    print(f"FCI snap coupon {name}: {solids} solid(s) (re-read {len(back.Solids)}), "
          f"{shape.BoundBox.XLength:.1f} x {shape.BoundBox.YLength:.1f} x {shape.BoundBox.ZLength:.1f} mm -> {path}")
