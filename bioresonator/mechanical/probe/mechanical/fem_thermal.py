# Bioresonance probe - steady-state thermal analysis (FreeCAD FEM, CalculiX)
#
# Question: how hot does the speaker get when it is driven at POWER_W continuously, with and
# without the Fischer ICK S R 28,5 x 6,5 pin heat sink?  The speaker is a black box that dissipates
# all of POWER_W as heat; heat leaves through (a) the thermal pad into the heat sink's plate and out
# of its 45 pins (they stand in the cross-shaped window in the rear of the head), and (b) the
# shoulder contact into the printed head, then by natural convection to the air.
# Air gaps (the foam/air ring around the speaker) are left as voids = insulators.
#
# Run (from a terminal, so FreeCAD's own gmsh and ccx are found):
#   PATH=/Applications/FreeCAD.app/Contents/Resources/bin:$PATH \
#   freecadcmd /absolute/path/to/fem_thermal.py
# Optional environment: PROBE_FCSTD (model to read, never modified), FEM_OUT (file to write),
# FEM_POWER (watts).  The probe model must have been built by build_probe.py.
#
# Open the output file in FreeCAD, switch to the FEM workbench, and play: change the material
# or the film coefficients, the power, the mesh size, then re-run the solver from the GUI.

import os
import sys
import math
import shutil
import FreeCAD as App

if getattr(App, "_probe_fem_ran", False):      # freecadcmd runs a script file twice; do the work once
    sys.exit(0)
App._probe_fem_ran = True
import Part
import ObjectsFem
from FreeCAD import Vector as V
from BOPTools import SplitFeatures

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else os.getcwd()
SRC = os.environ.get("PROBE_FCSTD", os.path.join(HERE, "BioResonance-Probe.FCStd"))
OUT = os.environ.get("FEM_OUT", os.path.join(HERE, "BioResonance-Probe-Thermal.FCStd"))

# ---------------------------------------------------------------- what you can change
POWER_W = float(os.environ.get("FEM_POWER", "1.0"))   # heat in the speaker, watts (temperature rise scales linearly)
AMBIENT_C = 25.0
H_OUTER = 10.0       # W/m2/K, outside surfaces (natural convection plus radiation)
H_INNER = 0.0        # W/m2/K, surfaces facing the closed cavity; 0 = insulated (fast). Try 2 for still air (slow to set up)
MESH_MAX, MESH_MIN = 2.5, 0.6                       # mm (the 1.5 mm pins need the finer minimum)
H_PINS = 25.0        # W/m2/K, the heat sink's pins and rear plate face.  The datasheet's 17.3 K/W in free air over about
                     # 1590 mm2 of surface works out to about 36; derated here because the pins stand in a window in the head
PAD_K = 3.0          # W/m/K, silicone thermal pad
SPEAKER_K = 15.0     # W/m/K, effective: steel can, magnet, coil, air gaps (a guess)
SHELL_K = 0.17       # W/m/K, ABS/ASA (PLA is similar)
CAP_K = 167.0        # W/m/K, aluminum 6061
PAD_R = 14.0         # thermal pad radius, mm (the speaker's rear half)

MATERIALS = {        # name: (k W/mK, density kg/m3, specific heat J/kgK)
    "Shell": ("ABS", SHELL_K, 1050.0, 1300.0),
    "Cap": ("Aluminum 6061", CAP_K, 2700.0, 896.0),
    "Pad": ("Silicone thermal pad", PAD_K, 2500.0, 1000.0),
    "Speaker": ("Speaker (effective)", SPEAKER_K, 5000.0, 600.0),
}

# ---------------------------------------------------------------- read the probe model
work = os.path.join(os.path.dirname(OUT), "zz_fem_src_copy.FCStd")
shutil.copy(SRC, work)
src = App.openDocument(work)
sheet = src.getObject("Parameters")
P = {}
for r in range(2, 400):                       # rows can have gaps where old parameters were removed
    name = sheet.getContents(f"A{r}").lstrip("'")
    if not name:
        continue
    try:
        v = sheet.get(f"B{r}")
        P[name] = float(getattr(v, "Value", v))
    except Exception:
        pass
objs = {o.Name: o.Shape.copy() for o in src.Objects if o.TypeId == "Part::Feature"}
App.closeDocument(src.Name)
os.remove(work)

have_cap = "Heatsink_Cap_Al" in objs
shell = objs["Probe_Half_L"].fuse(objs["Probe_Half_R"]).removeSplitter()
shell = shell.common(Part.makeBox(300, 60, 300, V(-150, -30.0, -150)))      # head and the top of the grip
spk_all = objs["Speaker_30mm"]
z_spk_f = spk_all.BoundBox.ZMax - P["STUD_H"]
speaker = spk_all.common(Part.makeBox(100, 100, 100, V(-50, -50, z_spk_f - 99.999)))     # body only, no stud
z_spk_b = speaker.BoundBox.ZMin
pad = Part.makeCylinder(PAD_R, P["SPK_BACK_PAD"], V(0, 0, z_spk_b - P["SPK_BACK_PAD"]))
parts = [("Shell", shell), ("Speaker", speaker)]
if have_cap:
    parts += [("Pad", pad), ("Cap", objs["Heatsink_Cap_Al"])]
print(f"Model: cap {'ON' if have_cap else 'OFF'}, {POWER_W:.1f} W, ambient {AMBIENT_C:.0f} C")

# ---------------------------------------------------------------- document, fragments
doc = App.newDocument("Probe_Thermal")
feats = []
for nm, sh in parts:
    o = doc.addObject("Part::Feature", nm + "_Part")
    o.Shape = sh
    feats.append(o)
frag = SplitFeatures.makeBooleanFragments(name="Fragments")
frag.Objects = feats
print("Fragments modes:", frag.getEnumerationsOfProperty("Mode"))
frag.Mode = "CompSolid"
doc.recompute()
fs = frag.Shape
solids = fs.Solids
print(f"Fragments: {len(solids)} solids, {len(fs.Faces)} faces, valid {fs.isValid()}")

# which solid is which: match volumes with the inputs
vol = {nm: sh.Volume for nm, sh in parts}
owner = {}
for i, s in enumerate(solids):
    best = min(vol, key=lambda k: abs(vol[k] - s.Volume))
    owner[i] = best
print("Solid ownership:", {i: (owner[i], round(solids[i].Volume)) for i in owner})

# ---------------------------------------------------------------- analysis objects
ana = ObjectsFem.makeAnalysis(doc, "Analysis")
solver = ObjectsFem.makeSolverCalculiXCcxTools(doc, "CalculiX")
solver.AnalysisType = "thermomech"
solver.ThermoMechSteadyState = True
solver.WorkingDir = os.path.join(os.path.dirname(OUT), "zz_fem_work")
os.makedirs(solver.WorkingDir, exist_ok=True)
ana.addObject(solver)

for key, (mat_name, k, rho, cp) in MATERIALS.items():
    idx = [i for i in owner if owner[i] == key]
    if not idx:
        continue
    m = ObjectsFem.makeMaterialSolid(doc, f"Material_{key}")
    d = dict(m.Material)
    d.update({"Name": mat_name, "ThermalConductivity": f"{k} W/m/K", "Density": f"{rho} kg/m^3",
              "SpecificHeat": f"{cp} J/kg/K", "YoungsModulus": "2000 MPa", "PoissonRatio": "0.35",
              "ThermalExpansionCoefficient": "0.001 um/m/K"})
    m.Material = d
    m.References = [(frag, f"Solid{i + 1}") for i in idx]
    ana.addObject(m)

# power in the speaker
sp_idx = [i for i in owner if owner[i] == "Speaker"][0]
heat = ObjectsFem.makeConstraintBodyHeatSource(doc, "HeatSource_Speaker")
print("BodyHeat modes:", heat.getEnumerationsOfProperty("Mode"))
heat.References = [(frag, f"Solid{sp_idx + 1}")]
heat.Mode = heat.getEnumerationsOfProperty("Mode")[0] if "Total Power" not in heat.getEnumerationsOfProperty("Mode") else "Total Power"
heat.TotalPower = f"{POWER_W} W"
ana.addObject(heat)

# ---------------------------------------------------------------- free faces: outer or inner
face_owners = {}
for i, s in enumerate(solids):
    for f in s.Faces:
        for j, ff in enumerate(fs.Faces):
            if f.isSame(ff):
                face_owners.setdefault(j, []).append(i)
                break
free = [j for j, o in face_owners.items() if len(o) == 1]
outer_faces, inner_faces, cut_faces, pin_faces = [], [], [], []
cap_owner = [i for i in owner if owner[i] == "Cap"]
z_plate_back = objs["Heatsink_Cap_Al"].BoundBox.ZMin + P.get("PIN_H", 4.5) if have_cap else None
for j in free:
    f = fs.Faces[j]
    bb = f.BoundBox
    if have_cap and face_owners[j][0] in cap_owner and bb.ZMax <= z_plate_back + 1e-4:   # pin sides, pin tips and the plate's rear face
        pin_faces.append(j)
        continue
    if abs(bb.YMin + 30.0) < 1e-5 and abs(bb.YMax + 30.0) < 1e-5:           # the cut through the grip: no flow
        cut_faces.append(j)
        continue
    u0, u1, v0, v1 = f.ParameterRange
    u, v = (u0 + u1) / 2, (v0 + v1) / 2
    try:
        p = f.valueAt(u, v)
        n = f.normalAt(u, v)
    except Exception:
        outer_faces.append(j)
        continue
    # outward normal of the owning solid's face
    own = solids[face_owners[j][0]]
    for sf in own.Faces:
        if sf.isSame(f):
            if sf.Orientation != f.Orientation:
                n = n * -1
            if sf.Orientation == "Reversed":
                n = n * -1
            break
    if not f.isInside(p, 1e-6, True):                                       # centre point off the face: take a vertex
        p = f.Vertexes[0].Point
    ray = Part.makeCylinder(0.15, 400.0, p + n * 0.2, n)
    hit = fs.common(ray).Volume > 1e-3
    (inner_faces if hit else outer_faces).append(j)
print(f"Free faces: {len(outer_faces)} outside, {len(inner_faces)} inside the cavity, {len(pin_faces)} heat-sink pin/plate faces, {len(cut_faces)} cut (adiabatic)")


def convection(name, faces, h):
    c = ObjectsFem.makeConstraintHeatflux(doc, name)
    c.ConstraintType = "Convection"
    c.AmbientTemp = App.Units.Quantity(f"{AMBIENT_C + 273.15} K")
    c.FilmCoef = App.Units.Quantity(f"{h * 1e-6} W/mm^2/K")
    c.References = [(frag, f"Face{j + 1}") for j in faces]
    ana.addObject(c)
    return c


convection("Convection_Outside", outer_faces, H_OUTER)
if pin_faces:
    convection("Convection_HeatSinkPins", pin_faces, H_PINS)
if inner_faces and H_INNER > 0:
    convection("Convection_Cavity", inner_faces, H_INNER)

# something must hold the part still for the coupled solver: the nose face
fixed_faces = [j for j in outer_faces if abs(fs.Faces[j].BoundBox.ZMax) < 1e-5 and abs(fs.Faces[j].BoundBox.ZMin) < 1e-5]
fx = ObjectsFem.makeConstraintFixed(doc, "Fixed_Nose")
fx.References = [(frag, f"Face{j + 1}") for j in fixed_faces[:1]] or [(frag, f"Face{outer_faces[0] + 1}")]
ana.addObject(fx)

it = ObjectsFem.makeConstraintInitialTemperature(doc, "InitialTemperature")
print("InitialTemperature props:", [p for p in it.PropertiesList if "emp" in p])
it.initialTemperature = App.Units.Quantity(f"{AMBIENT_C + 273.15} K")
ana.addObject(it)

# ---------------------------------------------------------------- mesh
mesh = ObjectsFem.makeMeshGmsh(doc, "Mesh")
mesh.Shape = frag
mesh.CharacteristicLengthMax = f"{MESH_MAX} mm"
mesh.CharacteristicLengthMin = f"{MESH_MIN} mm"
mesh.ElementOrder = "1st"
ana.addObject(mesh)
doc.recompute()
from femmesh.gmshtools import GmshTools
# mesh groups per analysis object make the solver's material/face lookup fast and exact;
# the preference is switched on for this run only and put back afterwards
pref = App.ParamGet("User parameter:BaseApp/Preferences/Mod/Fem/General")
pref_old = pref.GetBool("AnalysisGroupMeshing", False)
pref.SetBool("AnalysisGroupMeshing", True)
gt = GmshTools(mesh)
err = gt.create_mesh()
print("Gmsh:", err or "ok", "- nodes", mesh.FemMesh.NodeCount, "volumes", mesh.FemMesh.VolumeCount)
doc.recompute()

# ---------------------------------------------------------------- solve
from femtools import ccxtools
fea = ccxtools.FemToolsCcx(ana, solver)
fea.update_objects()
fea.setup_working_dir()
fea.setup_ccx()
msg = fea.check_prerequisites()
print("Prerequisites:", msg or "ok")
if not msg:
    fea.purge_results()
    fea.write_inp_file()
    fea.ccx_run()
    fea.load_results()
    res = [o for o in ana.Group if o.isDerivedFrom("Fem::FemResultObject")]
    if res:
        T = list(res[0].Temperature)
        if min(T) > 200:                       # kelvin -> celsius
            T = [t - 273.15 for t in T]
        nodes = res[0].Mesh.FemMesh.Nodes
        ids = list(res[0].NodeNumbers)
        print(f"TEMPERATURE at {POWER_W:.1f} W: min {min(T):.1f} C, max {max(T):.1f} C  (rise per watt: {(max(T) - AMBIENT_C) / POWER_W:.1f} C/W)")

        def near(pt):
            best = min(range(len(ids)), key=lambda k: (nodes[ids[k]] - pt).Length)
            return T[best]
        print(f"  speaker centre     {near(speaker.BoundBox.Center):.1f} C")
        if have_cap:
            cap = objs["Heatsink_Cap_Al"]
            print(f"  heat-sink centre   {near(cap.BoundBox.Center):.1f} C")
            print(f"  pin tip (centre)   {near(V(0, 0, cap.BoundBox.ZMin)):.1f} C")
        print(f"  shell, top rear    {near(V(0, shell.BoundBox.YMax, shell.BoundBox.ZMin + 4)):.1f} C")
    else:
        print("No result object: the solver did not produce one. Check zz_fem_work in the output folder.")

pref.SetBool("AnalysisGroupMeshing", pref_old)
doc.saveAs(OUT)
print("saved", OUT)
