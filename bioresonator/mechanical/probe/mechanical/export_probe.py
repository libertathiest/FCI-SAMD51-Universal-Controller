# Bioresonance probe - STEP export (STEP only, no STL)
#
# Writes, next to this script:
#   BioResonance-Probe_Half_L_print.step   left half, split face on the bed
#   BioResonance-Probe_Half_R_print.step   right half, split face on the bed
#   BioResonance-Probe_Shaft_Foot_print.step  printed shaft foot, flange on the bed
#   BioResonance-Probe_Tip_8mm_print.step  printed tip add-on, plug end on the bed
#   BioResonance-Probe_assembly.step       every part in its place (for looking, not printing)
# Each printed file is checked: the right number of valid closed solids (one, unless the job says
# otherwise - the damper is four pads) with the model's volume, and read back
# from the file to confirm it.
#
# Run it in FreeCAD with BioResonance-Probe.FCStd open (Macro > Macros > Execute) AFTER running
# build_probe.py, so the model is current.  From a terminal it reads the saved .FCStd instead
# (a copy: your file is never changed).  Optional environment variables for the terminal:
#   PROBE_FCSTD  the model file to read      EXPORT_OUT  the folder to write to

import os
import sys
import shutil
import FreeCAD as App
import Part
from FreeCAD import Vector as V

if getattr(App, "_probe_export_ran", False):          # freecadcmd runs a script file twice; do the work once
    sys.exit(0)
App._probe_export_ran = True

try:
    HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:
    _ad = App.ActiveDocument
    HERE = (os.path.dirname(_ad.FileName) if _ad is not None and _ad.FileName
            else os.path.expanduser("~/Documents/FCI-SAMD51-Universal-Controller/bioresonator/mechanical/probe/mechanical"))
SRC = os.environ.get("PROBE_FCSTD", os.path.join(HERE, "BioResonance-Probe.FCStd"))
OUT = os.environ.get("EXPORT_OUT", HERE)
os.makedirs(OUT, exist_ok=True)

doc = App.ActiveDocument
opened = None
if doc is None or doc.getObject("Probe_Half_L") is None:
    tmp = os.path.join(OUT, "zz_export_src_copy.FCStd")
    shutil.copy(SRC, tmp)
    doc = opened = App.openDocument(tmp)
App.Console.PrintMessage("Probe export: reading " + (doc.FileName or "the open document") + "\n")


def shape(name):
    o = doc.getObject(name)
    if o is None or o.Shape.isNull():
        raise RuntimeError(f"{name} is missing from the document: run build_probe.py first")
    return o.Shape.copy()


def lay_flat(sh, axis_angle):
    """Rotate about Y by axis_angle degrees, then centre on X/Y and put the lowest point on Z = 0."""
    if axis_angle:
        sh.rotate(V(0, 0, 0), V(0, 1, 0), axis_angle)
    bb = sh.BoundBox
    sh.translate(V(-(bb.XMin + bb.XMax) / 2, -(bb.YMin + bb.YMax) / 2, -bb.ZMin))
    return sh


JOBS = [("Probe_Half_L", "BioResonance-Probe_Half_L_print.step", 90.0),     # split face normal +X -> down
        ("Probe_Half_R", "BioResonance-Probe_Half_R_print.step", -90.0),    # split face normal -X -> down
        ("Shaft_Foot", "BioResonance-Probe_Shaft_Foot_print.step", 0.0),     # flange already lowest
        ("Tip_Overlay_8mm", "BioResonance-Probe_Tip_8mm_print.step", 0.0),  # plug end already lowest
        ("Damper_Pads_TPU", "BioResonance-Probe_Damper_Pads_print.step", 0.0, 4)]  # four flat pads, print as they lie
ok = True
for job in JOBS:
    name, fname, ang = job[:3]
    want = job[3] if len(job) > 3 else 1          # how many separate pieces this part is meant to be
    src = shape(name)
    vol0 = src.Volume
    sh = lay_flat(src.copy(), ang)
    problems = []
    if not sh.isValid():
        problems.append("not valid")
    if len(sh.Solids) != want:
        problems.append(f"{len(sh.Solids)} solids, expected {want}")
    if not all(s.isClosed() for s in sh.Shells):
        problems.append("open shell")
    if abs(sh.Volume - vol0) > 1e-6 * vol0:
        problems.append("volume changed")
    path = os.path.join(OUT, fname)
    sh.exportStep(path)
    back = Part.read(path)                                   # read it back from the file
    if len(back.Solids) != want or abs(back.Volume - vol0) > 1e-4 * vol0 or not back.isValid():
        problems.append(f"file read back: {len(back.Solids)} solids, volume {back.Volume:.1f} vs {vol0:.1f}")
    bb = sh.BoundBox
    flag = "OK" if not problems else "PROBLEM: " + ", ".join(problems)
    ok = ok and not problems
    print(f"{fname}: {flag}  size {bb.XLength:.1f} x {bb.YLength:.1f} x {bb.ZLength:.1f} mm, "
          f"volume {vol0 / 1000:.2f} cm^3, {os.path.getsize(path) / 1024:.0f} kB")

parts = [o for o in doc.Objects if o.TypeId == "Part::Feature" and not o.Shape.isNull()]
asm = Part.makeCompound([o.Shape.copy() for o in parts])
asm_path = os.path.join(OUT, "BioResonance-Probe_assembly.step")
asm.exportStep(asm_path)
print(f"BioResonance-Probe_assembly.step: {len(parts)} parts, {os.path.getsize(asm_path) / 1024:.0f} kB")
if opened is not None:
    App.closeDocument(opened.Name)
    try:
        os.remove(os.path.join(OUT, "zz_export_src_copy.FCStd"))
    except OSError:
        pass
print("EXPORT " + ("DONE, all printed parts checked" if ok else "FINISHED WITH PROBLEMS: see above"))
