# Front-label MOCKUP for the handheld: a thin rounded plate (58 x 34 mm) on the front face, below the knob.
# Run it from FreeCAD (Macro > Macros, pick this file) with FCI-Handheld open. It adds an object named
# Label_Mockup and does NOT change Front_Shell, so the build macro stays as it is. Re-run it after a rebuild.
# Sizes are in mm, centred on the front face (x = across, y = along the grip; the knob is at y 24.9).
import FreeCAD as App
import Part
from FreeCAD import Vector as V

LABEL_W, LABEL_H = 58.0, 34.0         # the handheld label (same size as the reference label in assets/)
LABEL_X, LABEL_Y = 0.0, -3.0          # centre: below the knob (knob skirt reaches y 15.9), above the ears (y -35.5)
LABEL_R = 2.2                         # corner radius
LABEL_T = 0.4                         # mockup thickness (raised on the face; the real label is about 0.2 mm)
NAME = "Label_Mockup"

doc = App.ActiveDocument
if doc is None:
    raise SystemExit("open FCI-Handheld first")
front = next((o for o in doc.Objects if o.Label.startswith("Front_Shell")), None)
if front is None:
    raise SystemExit("no Front_Shell object in this document")

old = doc.getObject(NAME)
if old is not None:
    doc.removeObject(NAME)

z_top = front.Shape.BoundBox.ZMax    # the face the label sits on
plate = Part.makeBox(LABEL_W, LABEL_H, LABEL_T)
vertical = [e for e in plate.Edges if abs(e.Vertexes[0].Point.z - e.Vertexes[1].Point.z) > 1e-6]
plate = plate.makeFillet(LABEL_R, vertical)
plate.translate(V(LABEL_X - LABEL_W / 2, LABEL_Y - LABEL_H / 2, z_top))

obj = doc.addObject("Part::Feature", NAME)
obj.Shape = plate
obj.Label = NAME
if App.GuiUp:
    obj.ViewObject.ShapeColor = (1.0, 1.0, 1.0)
doc.recompute()
App.Console.PrintMessage(f"label mockup: {LABEL_W} x {LABEL_H} mm on the face at z {z_top:.2f}\n")
