# Polycarbonate cut template: a flat frame with a 60 x 42.5 mm opening (the sheet size, PC_W x PC_H in
# build_handheld.py).  Run with freecadcmd.  Writes FCI-Handheld_PC_cut_frame.step next to this script.
import os
import FreeCAD as App
import Part

V = App.Vector
HERE = os.path.dirname(os.path.abspath(__file__))
PC_W, PC_H = 60.0, 42.5          # sheet size (opening)
BORDER = 5.0                     # frame width around the opening
FRAME_T = 3.0                    # frame thickness

outer = Part.makeBox(PC_W + 2 * BORDER, PC_H + 2 * BORDER, FRAME_T, V(-(PC_W / 2 + BORDER), -(PC_H / 2 + BORDER), 0))
hole = Part.makeBox(PC_W, PC_H, FRAME_T + 2, V(-PC_W / 2, -PC_H / 2, -1))
frame = outer.cut(hole).removeSplitter()
path = os.path.join(HERE, "FCI-Handheld_PC_cut_frame.step")
frame.exportStep(path)
back = Part.read(path)
bb = frame.BoundBox
print(f"PC cut frame: {len(frame.Solids)} solid(s) (re-read {len(back.Solids)}), valid={frame.isValid()}, "
      f"{bb.XLength:.1f} x {bb.YLength:.1f} x {bb.ZLength:.1f} mm, opening {PC_W} x {PC_H} -> {path}")
