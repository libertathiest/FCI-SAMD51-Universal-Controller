# FCI logo coupon: two plates, one raised logo and one engraved logo, for a single-colour print test.
# Run with freecadcmd.  Writes STEP files next to this script:
#   FCI-Logo-Coupon-raised.step   logo stands 0.4 mm proud of the plate
#   FCI-Logo-Coupon-engraved.step logo cut 0.4 mm into the plate
# The logo is FCI_logo_emboss.brep, sized to the handheld's front logo (64 mm across, as LOGO_FRONT_LEN).

import os
import FreeCAD as App
import Part

V = App.Vector
HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in dir() else os.path.expanduser(
    "~/Documents/FCI-SAMD51-Universal-Controller/FCI-controller/mechanical/enclosure-handheld")
LOGO = os.path.join(HERE, "FCI_logo_emboss.brep")

PLATE_X, PLATE_Y, PLATE_T = 80.0, 30.0, 3.0   # coupon plate
LOGO_ACROSS = 64.0                              # logo width along the plate (X)
EMBOSS = 0.4                                    # raised height / engraved depth

art = Part.Shape()
art.read(LOGO)
bb = art.BoundBox
sy = LOGO_ACROSS / bb.YLength                   # in-plane scale (keeps the letters' proportions)
sx = EMBOSS / bb.XLength                        # thickness scale: the logo's 0.262 mm becomes EMBOSS
# art (x = thickness, y = along, z = up)  ->  plate (x = along, y = up, z = out)
logo = art.transformGeometry(App.Matrix(0, sy, 0, 0,  0, 0, sy, 0,  sx, 0, 0, 0))
logo = logo.translate(V(-bb.Center.y * sy, -bb.Center.z * sy, 0))   # centre the logo on the plate

def plate(z0):
    return Part.makeBox(PLATE_X, PLATE_Y, PLATE_T).translate(V(-PLATE_X / 2, -PLATE_Y / 2, z0))

# raised: logo sits on the plate top
raised = plate(0).fuse(logo.translated(V(0, 0, PLATE_T))).removeSplitter()

# engraved: logo volume cut into the top surface (translated() copies; translate() would move the logo above)
cut_tool = logo.translated(V(0, 0, PLATE_T - EMBOSS))
engraved = plate(0).cut(cut_tool).removeSplitter()

for name, shape in (("raised", raised), ("engraved", engraved)):
    shape = shape.removeSplitter()
    path = os.path.join(HERE, f"FCI-Logo-Coupon-{name}.step")
    shape.exportStep(path)
    back = Part.read(path)
    print(f"FCI coupon {name}: {len(back.Solids)} solid(s), volume {shape.Volume:.1f} mm^3 -> {path}")
