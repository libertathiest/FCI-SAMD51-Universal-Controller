# FCI handheld -> Bambu Studio plates.  Writes three 3MF files next to FCI-Handheld.FCStd:
#   FCI-Handheld-Shells-Black-PLA.3mf   front shell (face-down) + back shell (floor-down)
#   FCI-Handheld-Rims-Yellow-PLA.3mf    front rim + back rim, laid the same way up as their shells
#   FCI-Handheld-Inlay-Clear-PETG.3mf   the logo insert, bars up (clear PETG over the status LED)
# No plunger.  The first two are PLA (black in AMS 3, yellow silk in AMS 1) and the third is a
# different material again, but they would stay on separate plates regardless: two objects of
# different filaments on one plate means a tool change on every layer they share, and the purge
# costs more than the rims weigh.
# Each part is rotated print-side-down, dropped to z = 0 and spread out on the bed.

import os
import FreeCAD as App
import Mesh
import MeshPart

V = App.Vector
DEV = 0.02                      # mesh deviation, mm
SPECK = 10                      # drop loose shells smaller than this many facets (tessellation crumbs)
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
          ("Rims-Yellow-PLA",   (("Front_Rim", True),   ("Back_Rim", False))),
          # The inlay is the one part that does NOT print face-down.  Flipped, its only contact with
          # the bed would be the three 9.3 x 1.5 mm bars, with the whole 1.5 mm plate bridging off
          # them.  As modelled every face is supported: the retaining bead shares the first layer
          # with the plate, and the step at the top of the bead faces inward, so nothing overhangs.
          # The cost is that the bars' outer faces are top layers rather than plate-smooth - polish
          # them if the light looks cloudy.
          ("Inlay-Clear-PETG",  (("Logo_Inlay", False),)))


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
        msh = MeshPart.meshFromShape(Shape=s, LinearDeflection=DEV, AngularDeflection=0.15, Relative=False)
        # The tessellator leaves duplicate points and the odd non-manifold edge along a seam, which is what
        # Bambu Studio puts a warning triangle on.  Clean it here rather than letting the slicer repair it,
        # and say whether the result is actually a closed solid - a slicer cannot be trusted to guess.
        before = (msh.CountFacets, msh.hasNonManifolds(), msh.hasSelfIntersections())
        msh.removeDuplicatedPoints()
        msh.removeDuplicatedFacets()
        # No fixDegenerations()/fixSelfIntersections() here, on purpose.  Both were tried and both made
        # things worse: fixDegenerations turned a closed shell non-manifold and the following
        # removeNonManifolds then punched holes in it, and fixSelfIntersections cleared the crossings by
        # deleting 12% of the volume.  A mesh that needs either of them has a CAD bug behind it, so this
        # refuses the plate rather than repairing it.
        msh.removeNonManifolds()
        msh.removeNonManifoldPoints()
        msh.removeComponents(SPECK)
        msh.harmonizeNormals()
        # Drop on to the bed from the MESH, not the shape: OCC's bounding box disagreed with the
        # tessellation and left the front shell floating 0.5 mm over the plate.
        msh.translate(0, 0, -msh.BoundBox.ZMin)
        m = doc.addObject("Mesh::Feature", f"plate_{n}")
        m.Mesh = msh
        b = msh.BoundBox
        state = "solid" if msh.isSolid() else "NOT a closed solid"
        print(f"PLATE {plate}: {n:12s} {b.XLength:6.1f} x {b.YLength:6.1f} x {b.ZLength:5.1f} mm, "
              f"{before[0]} -> {msh.CountFacets} facets, non-manifold {before[1]} -> "
              f"{msh.hasNonManifolds()}, self-intersecting {before[2]} -> "
              f"{msh.hasSelfIntersections()}, {msh.countComponents()} shell(s), {state}", flush=True)
        # A plate that is not a closed solid slices into guesswork.  Never write one.
        if not msh.isSolid() or msh.hasSelfIntersections():
            raise RuntimeError(f"{n}: {state}, {len(msh.getSelfIntersections())} self-intersecting pairs, "
                               f"{msh.countComponents()} shell(s) - refusing to export")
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
