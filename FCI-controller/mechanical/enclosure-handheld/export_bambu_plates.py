# FCI handheld -> Bambu Studio plates.  Writes two 3MF files next to FCI-Handheld.FCStd:
#   FCI-Handheld-Shells-Black-PLA.3mf   front shell (face-down) + back shell (floor-down)
#   FCI-Handheld-Rims-Yellow-PLA.3mf    front rim + back rim, laid the same way up as their shells
# No plunger.  Both are PLA (black in AMS 3, yellow silk in AMS 1), but they stay on separate plates:
# two objects of different filaments on one plate means a tool change on every layer they share,
# and the purge costs more than the rims weigh.
# Each part is rotated print-side-down, dropped to z = 0 and spread out on the bed.

import os
import FreeCAD as App
import Mesh
import MeshPart

V = App.Vector
DEV = 0.02                      # mesh deviation, mm
GAP = 12.0                      # space between parts on the bed

doc = App.ActiveDocument
if doc is None or doc.getObject("Back_Shell") is None:
    try:
        here = os.path.dirname(os.path.abspath(__file__))
    except NameError:
        here = os.path.expanduser(
            "~/Documents/FCI-SAMD51-Universal-Controller/FCI-controller/mechanical/enclosure-handheld")
    doc = App.openDocument(os.path.join(here, "FCI-Handheld.FCStd"))
out = os.path.dirname(doc.FileName)

# (object, flip): flip = turn 180 degrees about X so the printed-down face ends up on the bed.
# The front shell and its rim print face-down; the back shell and its rim sit floor-down as modelled.
PLATES = (("Shells-Black-PLA",  (("Front_Shell", True), ("Back_Shell", False))),
          ("Rims-Yellow-PLA",   (("Front_Rim", True),   ("Back_Rim", False))))


def ready(name, flip):
    """Shape rotated print-side-down and dropped onto z = 0, centred on the origin in XY."""
    o = doc.getObject(name)
    if o is None:
        raise RuntimeError(f"{name} missing - run build_handheld.py first")
    s = o.Shape.copy()
    if flip:
        s.rotate(s.BoundBox.Center, V(1, 0, 0), 180)
    b = s.BoundBox
    s.translate(V(-b.Center.x, -b.Center.y, -b.ZMin))
    return s


for plate, items in PLATES:
    shapes = [(n, ready(n, f)) for n, f in items]
    widths = [s.BoundBox.XLength for _, s in shapes]
    total = sum(widths) + GAP * (len(shapes) - 1)
    x = -total / 2
    meshes = []
    for n, s in shapes:
        s.translate(V(x + s.BoundBox.XLength / 2, 0, 0))      # left to right, centred on the bed
        x += s.BoundBox.XLength + GAP
        m = doc.addObject("Mesh::Feature", f"plate_{n}")
        m.Mesh = MeshPart.meshFromShape(Shape=s, LinearDeflection=DEV, AngularDeflection=0.15, Relative=False)
        b = s.BoundBox
        print(f"PLATE {plate}: {n:12s} {b.XLength:6.1f} x {b.YLength:6.1f} x {b.ZLength:5.1f} mm, "
              f"{m.Mesh.CountFacets} facets", flush=True)
        meshes.append(m)
    f = os.path.join(out, f"FCI-Handheld-{plate}.3mf")
    Mesh.export(meshes, f)
    for m in meshes:
        doc.removeObject(m.Name)
    bb = [s.BoundBox for _, s in shapes]
    print(f"PLATE {plate}: footprint {max(b.XMax for b in bb) - min(b.XMin for b in bb):.0f} x "
          f"{max(b.YMax for b in bb) - min(b.YMin for b in bb):.0f} mm -> {f} "
          f"({os.path.getsize(f) / 1e6:.1f} MB)", flush=True)
print("PLATE done", flush=True)
