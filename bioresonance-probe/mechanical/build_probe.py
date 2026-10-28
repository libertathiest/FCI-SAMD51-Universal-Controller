# Bioresonance probe - body (clamshell, bent grip)
#
# A 30 mm vibration speaker (spiral-spring suspension, M5 centre stud, 3 mm travel) drives
# a light shaft: an 8 x 6 mm carbon tube with a small aluminum plug (tapped M5) glued into
# its rear end, which screws onto the stud.  A printed 8 mm tip add-on at the front holds a
# tuning fork.  The shaft rides in two 8 x 12 x 8 mm bronze bushings that take the side
# force, so the speaker only pushes along the axis.  Behind the speaker a thermal pad and
# a plain 30 x 10 mm aluminum disc soak up heat (HEATSINK_ON 0 removes them).
# The body is two mirror halves (split on the X = 0 plane) held by M3 self-tappers, with a
# bent oval pistol grip, a wire hole, and the 3.5 mm jack (Switchcraft 35PRM3) in the butt.
#
# Parts you print: Probe_Half_L, Probe_Half_R, Tip_Overlay_8mm.  Everything else in the
# document is a reference part for fit checks.  At the end the script prints checks
# (single solids, interference, wire path, wall behind the blind screw holes) and a build
# list.  Bill of materials and build steps: ../docs/BOM.md and ../docs/build-instructions.md.
# In the FreeCAD window the objects get new colours each run (COLOR_MODE).
#
# Adjusting: open BioResonance-Probe.FCStd, edit the "Parameters" spreadsheet
# (column B), then run this macro again.  To restore a default, clear its cell.
# The values below are only the defaults used to create the spreadsheet.
#
# Frame: Z = shaft axis, +Z toward the tip; Z = 0 is the nose face (the shaft sticks
# out SHAFT_OUT beyond it).  Y up, grip hangs down (-Y).  X across, split at X = 0.
# Halves print flat: lay each half on its split face (no supports needed).

import os
import math
import FreeCAD as App
import Part
from FreeCAD import Vector as V, Rotation as R, Placement as P

try:
    HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:
    _ad = App.ActiveDocument
    HERE = (os.path.dirname(_ad.FileName) if _ad is not None and _ad.FileName
            else os.path.expanduser("~/Documents/FCI-SAMD51-Universal-Controller/bioresonance-probe/mechanical"))
App.Console.PrintMessage("Probe: rebuilding...\n")

# ---------------------------------------------------------------- parameters
WALL = 2.5                    # shell wall
FIT = 0.3                     # clearance per side for the speaker pocket
# speaker (Qian Yin 30 mm vibration speaker)
SPK_D_F, SPK_H_F = 30.0, 7.5   # front half (stud end): diameter, height (measured)
SPK_D_R, SPK_H_R = 28.0, 7.5   # rear half: diameter, height (measured); body 15 mm without the stud
STUD_D = 4.9                  # centre stud diameter (measured, M5)
STUD_H = 2.65                 # stud tip above the speaker's front rim = 2.65 mm above the springs (measured) when the hub is level with the rim
HUB_BELOW_RIM = 0.0           # spring/hub the stud stands on, below the rim - MEASURE; stud above the hub is STUD_H + this (2.65 measured)
SOFT = 1.2                    # tape around the speaker: the 1.4 mm foam tape, pocket allowance 1.2 + 0.3 fit = 1.5 mm so the foam is lightly squeezed
SPK_BACK_PAD = 1.5            # foam behind the speaker
BACK_T = 3.0                  # rear wall behind the pad (used when the heat-sink cap is off)
# aluminum heat-sink cap behind the speaker (turned on the lathe); 0 removes it completely
HEATSINK_ON = 1
CAP_D = 28.5                  # Fischer ICK S R 28,5 x 6,5 pin heat sink: diameter 28.5 (datasheet)
CAP_T = 2.0                   # heat-sink base plate thickness (datasheet 2 mm; the pins stand behind it)
PIN_H = 4.5                   # pin length behind the plate (6.5 total - 2 plate, datasheet)
PIN_PITCH = 3.6               # pin pitch, both ways (read off the datasheet plan view: 7 x 7 grid, corners missing = 45 pins)
PIN_D = 1.5                   # pin diameter (with the 3.6 pitch and 45 pins the model weighs 4.41 g, the datasheet figure)
PIN_CLEAR = 0.3               # printed window clearance around the pins
CAP_LIP_T = 4.5               # printed lip behind the cap: deep enough that the pins sit inside the rear wall, not outside it
SHOULDER_T = 3.0              # wall in front of the speaker rim (holds the speaker in)
# shaft and bushings
SHAFT_D = 8.0                 # turned 8 mm rod (the 8 mm tuning-fork overlay fits it)
SHAFT_OUT = 12.0              # shaft sticks out beyond the nose (your spec)
SHAFT_TAP_DEPTH = 8.0         # M5 tap runs through the whole 8 mm plug (no depth to specify); the stud needs only 2.65 mm
SHAFT_BORE_D = 6.0            # shaft = 8 x 6 mm tube (carbon fibre) with a solid plug in the rear end (0 = solid rod)
PLUG_PROUD = 0.5              # the plug stands this far out of the tube's rear end, so only the 6 mm plug touches the hub
PLUG_IN = 7.5                 # plug length glued inside the tube (total plug 8 mm)
TIP_ON = 1                    # printed tip add-on for a tuning fork (0 = bare tube end)
TIP_LEN = 10.0                # add-on length beyond the tube end (8 mm diameter, domed)
TIP_PLUG_L = 8.0              # plug length that glues into the tube
SHAFT_GAP = 4.5               # rear bushing flange to the shaft's rear face: 3 mm measured travel + 1.5 mm
BUSH_ID, BUSH_OD, BUSH_L = 8.0, 10.6, 12.4    # uxcell 24pcs nylon flanged bushing 8 x 10.6 x 12 (Amazon, bought 2026-10-18); length measured 12.37 (listing says 12), includes the flange
FLANGE_D, FLANGE_T = 16.0, 1.5             # flange per the Kozelo listing
BUSH_LIP = 1.2                # thin printed lip that closes each bushing's flange slot, so the bushings cannot creep out either way
BUSH_FIT = 0.1                # pocket diameter = OD + this
BUSH_SPACE = 24.0             # centre-to-centre between the two bushings
R_FRONT = 12.0                # chamber radius in front of the speaker rim: clears the springs, leaves the 3 mm rim ring as the seat (measure the rim's inside diameter)
# outer shape
R_NOSE = 13.0                 # nose radius around the bushings
HEAD_FILLET = 3.0             # rear edge round
NOSE_FILLET = 1.5
# grip
GRIP_Z = -42.0                # grip start (centre) along the shaft axis
GRIP_EMBED = 8.0              # grip top starts this far inside the head's lower surface
GRIP_L = 105.0                # length of the grip along its centre line
GRIP_TILT = 6.0               # grip leans back from vertical, degrees
GRIP_BEND = 10.0              # extra curve over the length (+ curves further back), degrees
GRIP_W0, GRIP_W1, GRIP_W2 = 32.0, 35.0, 37.0   # width across X: top, palm, butt
GRIP_D0, GRIP_D1, GRIP_D2 = 38.0, 44.0, 40.0   # depth front-to-back: top, palm, butt
GRIP_MID = 0.45               # where the palm swell sits (0 top .. 1 butt)
BUTT_PANEL_T = 1.5            # wall left at the jack (35PRM3: max 1.5)
JACK_HOLE_D = 6.2
JACK_SPOT_D = 10.5
JACK_RECESS = 2.5             # flange recess depth inside the butt (35PRM3 flange is 2.1 thick; extra depth absorbs the tilt of the end plane)
# Switchcraft 35PRM3 (datasheet): M6x0.75 thread 3.5 long, flange 9.5 x 2.1, body 7.9 x 14.2,
# solder lugs 6.3 past the body, knurled nut 9.5 x 2.0, plug bore 3.6 - reference part only
# screws (M3 self-tappers)
BOSS_D, PILOT_D, CLEAR_D, HEAD_D = 7.0, 2.7, 3.4, 6.2
CB_DEPTH = 2.0                # screw-head recess depth from the outside: must stay under the wall (2.5), or the pillar is cut off at its base
GUSSET_ON = 1                 # triangular fins joining each grip pillar to the wall
GUSSET_L = 6.0                # fin length out from the pillar, along the wall
GUSSET_H = 8.0                # fin height along the pillar (L < H keeps the slope under 45 degrees: no supports)
GUSSET_T = 1.2                # fin thickness (3 wall loops)
NOSE_SCREW_Y = 9.5            # nose screws above and below the shaft bore
EAR_ON = 1                    # two screw ears on top of the head (0 = none)
EAR_D = 7.0
WIRE_D = 6.0                  # wire hole from the speaker chamber to the grip
COLOR_MODE = 2                # colours when run in FreeCAD: 0 = leave as they are, 1 = standard scheme, 2 = random (new colours every run)
WIRE_Z = -0.75                # wire hole centre: from the speaker's back face (negative = behind it)

PARAMS = [
    ("WALL", "shell wall"), ("FIT", "speaker pocket clearance per side"),
    ("SPK_D_F", "speaker front half diameter (stud end)"), ("SPK_H_F", "speaker front half height"),
    ("SPK_D_R", "speaker rear half diameter"), ("SPK_H_R", "speaker rear half height"),
    ("STUD_D", "centre stud diameter"), ("STUD_H", "stud tip above the speaker rim (measure)"),
    ("HUB_BELOW_RIM", "hub the stud stands on, below the rim (measure)"),
    ("SOFT", "foam layer around the speaker"), ("SPK_BACK_PAD", "foam or thermal pad behind the speaker"),
    ("BACK_T", "rear wall thickness (cap off)"),
    ("HEATSINK_ON", "aluminum heat-sink cap (1 = on, 0 = removed)"), ("CAP_D", "cap diameter"),
    ("CAP_T", "cap thickness (thermal mass)"), ("CAP_LIP_T", "printed lip behind the cap"),
    ("PIN_PITCH", "heat-sink pin pitch"), ("PIN_D", "heat-sink pin diameter"), ("PIN_CLEAR", "window clearance around the pins"),
    ("SHOULDER_T", "wall in front of the speaker rim"),
    ("SHAFT_D", "shaft diameter"), ("SHAFT_OUT", "shaft sticks out beyond the nose"),
    ("SHAFT_TAP_DEPTH", "M5 tapped hole depth in the shaft rear end"),
    ("SHAFT_BORE_D", "tube bore (0 = solid rod)"), ("PLUG_PROUD", "plug stands out of the tube rear end"),
    ("PLUG_IN", "plug length inside the tube"),
    ("SHAFT_GAP", "rear bushing flange to shaft rear face (stroke room)"),
    ("TIP_ON", "printed 8 mm tuning-fork tip add-on (0/1)"), ("TIP_LEN", "tip add-on length past the tube end"),
    ("TIP_PLUG_L", "tip add-on plug length inside the tube"),
    ("BUSH_ID", "bushing bore"), ("BUSH_OD", "bushing outside diameter"), ("BUSH_L", "bushing length"),
    ("FLANGE_D", "bushing flange diameter"), ("FLANGE_T", "bushing flange thickness"),
    ("BUSH_FIT", "bushing pocket diameter over OD"), ("BUSH_LIP", "printed lip that locks each bushing flange in"),
    ("BUSH_SPACE", "distance between bushing centres (more = stiffer against side force)"),
    ("R_FRONT", "chamber radius in front of the speaker rim"),
    ("NOSE_SCREW_Y", "nose screw offset above/below the bore"),
    ("R_NOSE", "nose radius"), ("HEAD_FILLET", "round on the rear of the head"),
    ("NOSE_FILLET", "round on the nose edge"),
    ("GRIP_Z", "grip start along the shaft axis (0 = nose)"),
    ("GRIP_EMBED", "grip top start inside the head"), ("GRIP_L", "grip length"),
    ("GRIP_TILT", "grip lean back from vertical (deg)"),
    ("GRIP_BEND", "extra curve over the grip length (deg, + curves back)"),
    ("GRIP_W0", "grip width at top"), ("GRIP_W1", "grip width at the palm swell"),
    ("GRIP_W2", "grip width at the butt"),
    ("GRIP_D0", "grip depth at top"), ("GRIP_D1", "grip depth at the palm swell"),
    ("GRIP_D2", "grip depth at the butt"),
    ("GRIP_MID", "palm swell position, 0 top .. 1 butt"),
    ("BUTT_PANEL_T", "wall left at the 3.5 mm jack"),
    ("JACK_HOLE_D", "3.5 mm jack bushing hole"), ("JACK_SPOT_D", "jack flange recess"),
    ("BOSS_D", "screw column diameter"), ("PILOT_D", "M3 pilot hole"), ("CLEAR_D", "M3 clearance hole"),
    ("HEAD_D", "M3 screw head counterbore"), ("CB_DEPTH", "screw-head recess depth (keep under the wall)"),
    ("GUSSET_ON", "triangle fins on the grip pillars (0/1)"), ("GUSSET_L", "fin length along the wall"),
    ("GUSSET_H", "fin height along the pillar"), ("GUSSET_T", "fin thickness"),
    ("EAR_ON", "screw ears on top of the head (0/1)"), ("EAR_D", "ear diameter"),
    ("WIRE_D", "wire hole speaker chamber to grip"),
    ("WIRE_Z", "wire hole position from the speaker back face (- = behind)"),
    ("COLOR_MODE", "colours: 0 keep, 1 standard, 2 random every run (FreeCAD window only)"),
]

# ---------------------------------------------------------------- document
OUT_FCSTD = os.path.join(HERE, "BioResonance-Probe.FCStd")
doc = App.ActiveDocument
if doc is None or doc.getObject("Parameters") is None:
    doc = App.openDocument(OUT_FCSTD) if os.path.exists(OUT_FCSTD) else App.newDocument("BioResonance_Probe")
sheet = doc.getObject("Parameters")
if sheet is None:
    sheet = doc.addObject("Spreadsheet::Sheet", "Parameters")
    sheet.set("A1", "Parameter"); sheet.set("B1", "Value (mm)"); sheet.set("C1", "What it sets")
    sheet.setStyle("A1:C1", "bold")
    sheet.setColumnWidth("A", 160); sheet.setColumnWidth("C", 360)
sheet.recompute()
g = globals()
rows = {}
for r in range(2, 400):
    name = sheet.getContents(f"A{r}").lstrip("'")
    if not name:
        continue
    if name in rows:
        for col in "ABC":
            sheet.clear(f"{col}{r}")
    else:
        rows[name] = r
OBSOLETE = ("PIN_ZONE_D", "CAP_WIN_D", "CAP_OUT", "CAP_BOSS", "SHAFT_BORE_DEPTH", "SHAFT_IN", "NUT_L", "NUT_AF", "NUT_GAP", "NUT_CLEAR", "SPK_D", "SPK_H")      # rows from the M8-nut version
for name in OBSOLETE:
    if name in rows:
        r = rows.pop(name)
        for col in "ABC":
            sheet.clear(f"{col}{r}")
CHANGED = {"JACK_RECESS": ((2.3,), 2.5), "SOFT": ((1.5, 0.6), 1.2), "BUSH_OD": ((12.0,), 10.6), "BUSH_L": ((8.0, 10.0, 12.0), 12.4), "FLANGE_T": ((2.0,), 1.5),     # nylon bushings
           "CAP_D": ((30.0, 31.2), 28.5), "CAP_T": ((10.0,), 2.0), "CAP_LIP_T": ((2.0,), 4.5),                # Fischer pin heat sink
           "SHAFT_TAP_DEPTH": ((3.5, 4.0, 4.5), 8.0),
           "R_FRONT": ((9.5, 11.5), 12.0), "HEAD_FILLET": ((5.0,), 3.0),
           "STUD_H": ((2.5, 3.0, 6.0), 2.65), "HUB_BELOW_RIM": ((1.0,), 0.0), "SHAFT_GAP": ((6.0,), 4.5),
           "GRIP_Z": ((-60.0,), -42.0), "GRIP_TILT": ((12.0,), 6.0), "GRIP_BEND": ((14.0,), 10.0)}   # earlier defaults -> new
for name, (olds, new) in CHANGED.items():          # only rows still holding an old default
    if name in rows:
        try:
            if any(abs(float(sheet.getContents(f"B{rows[name]}")) - old) < 1e-6 for old in olds):
                sheet.set(f"B{rows[name]}", str(new))
        except ValueError:
            pass
sheet.recompute()
next_row = max(rows.values(), default=1) + 1
for name, desc in PARAMS:
    if name in rows and sheet.getContents(f"B{rows[name]}").strip():
        v = sheet.get(f"B{rows[name]}")
        g[name] = float(getattr(v, "Value", v))
    elif name in rows:
        sheet.set(f"B{rows[name]}", str(g[name]))
    else:
        r = next_row; next_row += 1
        sheet.set(f"A{r}", name); sheet.set(f"B{r}", str(g[name])); sheet.set(f"C{r}", desc)
doc.recompute()
for o in list(doc.Objects):           # rebuild everything but the sheet
    if o.Name != "Parameters":
        doc.removeObject(o.Name)

# ---------------------------------------------------------------- layout along Z
L = BUSH_L
LIP = BUSH_LIP
Z_FB1 = -LIP                                            # front face of the front bushing: the lip is in front of it
Z_FB0 = Z_FB1 - L                                       # back of the front bushing (its flange is at the front end)
# bushing centres: front at Z_FB1 - L/2, rear BUSH_SPACE further back
Z_RB_C = Z_FB1 - L / 2 - BUSH_SPACE
Z_RB0 = Z_RB_C - L / 2 + FLANGE_T                       # wall plane; the rear flange sits behind it, in the chamber
Z_RB1 = Z_RB_C + L / 2                                  # front end of the rear bushing
Z_RC = Z_RB0 - FLANGE_T - 0.1 - LIP                      # chamber front plane = back of the rear lip
Z_SHAFT_B = Z_RC - SHAFT_GAP                            # shaft rear face (seated on the hub)
Z_SPK_F = Z_SHAFT_B + HUB_BELOW_RIM                     # speaker front rim
Z_SPK_B = Z_SPK_F - SPK_H_F - SPK_H_R
Z_SPK_STEP = Z_SPK_F - SPK_H_F                           # where 30 mm becomes 28 mm
Z_CAV_B = Z_SPK_B - SPK_BACK_PAD                        # back of the speaker chamber
Z_CAP_F = Z_CAV_B                                       # cap front face (the thermal pad is between it and the speaker)
Z_CAP_B = Z_CAV_B - CAP_T                               # cap back face
Z_BACK = (Z_CAP_B - CAP_LIP_T) if HEATSINK_ON else (Z_CAV_B - BACK_T)   # outside rear
R_POCKET = SPK_D_F / 2 + SOFT + FIT                    # pocket around the front half
R_POCKET_R = SPK_D_R / 2 + SOFT + FIT                  # pocket around the rear half
R_HEAD = R_POCKET + WALL
Z_C0 = Z_SPK_F + SHOULDER_T                             # head cylinder ends, cone starts
Z_C1 = Z_FB0                                            # cone ends at the front bushing


def r_out(z):
    """Outer radius of the head at z."""
    if z >= Z_C1:
        return R_NOSE
    if z <= Z_C0:
        return R_HEAD
    return R_HEAD + (R_NOSE - R_HEAD) * (z - Z_C0) / (Z_C1 - Z_C0)

# ---------------------------------------------------------------- grip centre line
TH = math.radians(GRIP_TILT)
K = math.radians(GRIP_BEND) / GRIP_L                    # curvature, rad per mm
C0 = V(0, -(R_HEAD - GRIP_EMBED), GRIP_Z)


def phi(s):
    return TH + K * s


def centre(s, n=200):
    """Centre-line point at arc length s (numeric integration, handles K = 0)."""
    y, z = C0.y, C0.z
    h = s / n
    for i in range(n):
        a = phi((i + 0.5) * h)
        y -= math.cos(a) * h
        z -= math.sin(a) * h
    return V(0, y, z)


def tangent(s):
    a = phi(s)
    return V(0, -math.cos(a), -math.sin(a))


def normal(s):                                          # toward the tip side of the grip
    a = phi(s)
    return V(0, -math.sin(a), math.cos(a))


def prof(s, v0, v1, v2):
    """Smooth value along the grip through v0 (top), v1 (palm), v2 (butt)."""
    t = s / GRIP_L
    m = GRIP_MID
    l0 = (t - m) * (t - 1) / ((0 - m) * (0 - 1))
    l1 = (t - 0) * (t - 1) / ((m - 0) * (m - 1))
    l2 = (t - 0) * (t - m) / ((1 - 0) * (1 - m))
    return v0 * l0 + v1 * l1 + v2 * l2


def station(s, inset):
    ax = prof(s, GRIP_W0, GRIP_W1, GRIP_W2) / 2 - inset
    an = prof(s, GRIP_D0, GRIP_D1, GRIP_D2) / 2 - inset
    c, n = centre(s), normal(s)
    pts = []
    for i in range(36):
        t = 2 * math.pi * i / 36
        pts.append(c + V(1, 0, 0) * (ax * math.cos(t)) + n * (an * math.sin(t)))
    bs = Part.BSplineCurve()
    bs.interpolate(pts, PeriodicFlag=True)
    return Part.Wire(bs.toShape())


def grip_solid(inset, s0, s1, steps=9):
    wires = [station(s0 + (s1 - s0) * i / (steps - 1), inset) for i in range(steps)]
    return Part.makeLoft(wires, True, False)


def revolve(profile_rz):
    pts = [V(r, 0, z) for r, z in profile_rz]
    face = Part.Face(Part.makePolygon(pts + [pts[0]]))
    return face.revolve(V(0, 0, 0), V(0, 0, 1), 360)


# ---------------------------------------------------------------- outer body
head = revolve([(0, Z_BACK), (R_HEAD, Z_BACK), (R_HEAD, Z_C0), (R_NOSE, Z_C1), (R_NOSE, 0), (0, 0)])
def round_edge(shape, z, radius, rad):
    for e in shape.Edges:
        bb = e.BoundBox
        if (abs(bb.ZMin - z) < 1e-6 and abs(bb.ZMax - z) < 1e-6 and abs(bb.XLength - 2 * radius) < 1e-3
                and rad > 0):
            try:
                return shape.makeFillet(rad, [e])
            except Exception as ex:
                App.Console.PrintWarning(f"round {rad} at z={z} skipped: {ex}\n")
    return shape


head = round_edge(head, Z_BACK, R_HEAD, HEAD_FILLET)
head = round_edge(head, 0.0, R_NOSE, NOSE_FILLET)
grip = grip_solid(0.0, 0.0, GRIP_L)
outer = head.fuse(grip).removeSplitter()

# ---------------------------------------------------------------- cavities
rear_profile = ([(0, Z_CAP_B), (R_POCKET_R, Z_CAP_B)]
                if HEATSINK_ON else [(0, Z_CAV_B), (R_POCKET_R, Z_CAV_B)])
cav_head = revolve(rear_profile + [(R_POCKET_R, Z_SPK_STEP), (R_POCKET, Z_SPK_STEP),
                                   (R_POCKET, Z_SPK_F), (R_FRONT, Z_SPK_F),
                                   (R_FRONT, Z_RC), (0, Z_RC)])
S_CAV0 = GRIP_EMBED + WALL
S_CAV1 = GRIP_L - (BUTT_PANEL_T + JACK_RECESS)          # solid butt (wall + flange recess)
cav_grip = grip_solid(WALL, S_CAV0, S_CAV1)
z_wire = Z_SPK_B + WIRE_Z
wire = Part.makeCylinder(WIRE_D / 2, R_HEAD - CAP_D / 2 + 12.0, V(0, -CAP_D / 2 - 0.3, z_wire), V(0, -1, 0))   # starts just outside the bought heat sink (it cannot be notched)
cavity = cav_head.fuse(cav_grip).fuse(wire)

shell = outer.cut(cavity)
if HEATSINK_ON:                                           # window through the rear lip: the pins' footprint (a cross); the four corners stay as tabs holding the plate
    _a = PIN_PITCH * 3 + PIN_D / 2 + PIN_CLEAR              # half-length of the cross arms (pins reach 3 pitches out)
    _b = PIN_PITCH * 2 + PIN_D / 2 + PIN_CLEAR              # half-width of the arms (the next row in is 2 pitches out)
    for _sx, _sy in ((_a, _b), (_b, _a)):
        shell = shell.cut(Part.makeBox(2 * _sx, 2 * _sy, Z_CAP_B - Z_BACK + 1.0, V(-_sx, -_sy, Z_BACK - 1.0)))

# ---------------------------------------------------------------- bushing pockets and bore
def zcyl(z0, z1, d, x=0.0, y=0.0):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, y, z0))


bp = BUSH_OD + BUSH_FIT
shell = shell.cut(zcyl(Z_FB0, Z_FB1, bp))
shell = shell.cut(zcyl(Z_FB1 - FLANGE_T - 0.1, Z_FB1, FLANGE_D + 0.2))   # front flange slot, closed in front by the nose lip
shell = shell.cut(zcyl(Z_RB0, Z_RB1, bp))
shell = shell.cut(zcyl(Z_RB0 - FLANGE_T - 0.1, Z_RB0, FLANGE_D + 0.2))   # rear flange slot, closed behind by the rear lip
shell = shell.cut(zcyl(Z_RC - 1.0, 1.0, SHAFT_D + 1.0))                  # shaft bore through both lips and the plug

# jack in the butt: along the grip centre line (local z = along T, 0 = butt end face)
Tb = tangent(GRIP_L)
Cb = centre(GRIP_L)


def tcyl(radius, z0, z1):
    return Part.makeCylinder(radius, z1 - z0, Cb + Tb * z0, Tb)


butt_total = BUTT_PANEL_T + JACK_RECESS
shell = shell.cut(tcyl(JACK_HOLE_D / 2, -butt_total - 1.0, 1.0))
shell = shell.cut(tcyl(JACK_SPOT_D / 2, -butt_total - 0.6, -BUTT_PANEL_T))        # runs 0.6 past the cavity end plane so its tilt leaves no sliver

# ---------------------------------------------------------------- split
big = 400.0
base_left = shell.common(Part.makeBox(big, big, big, V(-big, -big / 2, -big / 2)))      # x < 0
base_right = shell.common(Part.makeBox(big, big, big, V(0, -big / 2, -big / 2)))        # x > 0


SCREWS = []
EMBED = []                             # (old, new) volume of each column that sits inside the wall
MIN_WALL = 1.2                         # least wall left outside a blind pilot hole
skin = outer.Shells[0]                 # the body's outer surface
PILOT_END = {}


def pilot_end(y, z, x_out, check_skin):
    """Where a blind pilot in the right half stops: 1.5 mm short of the outside, or further in if the wall curves
    away at the edge of the hole (checked against the real outer surface)."""
    key = (round(y, 3), round(z, 3))
    if key in PILOT_END:
        return PILOT_END[key]
    end = x_out - 1.5
    if check_skin:
        while end > 1.0:
            d = min(skin.distToShape(Part.Vertex(V(end, y + 1.35 * math.cos(math.radians(a)), z + 1.35 * math.sin(math.radians(a)))))[0]
                    for a in (0, 90, 180, 270))
            if d >= MIN_WALL:
                break
            end -= 0.25
    PILOT_END[key] = end
    return end



def build_half(base, sg):
    """Add this half's screw columns and ears, then cut its holes (sg = -1 left, +1 right)."""
    half = base
    cuts = []

    def hole(y, z, x_out, check_skin=True):
        end = pilot_end(y, z, x_out, check_skin)
        if sg < 0:                    # clearance + counterbore from the outside
            SCREWS.append((y, z, x_out, end, check_skin))
            c = Part.makeCylinder(CLEAR_D / 2, x_out + 2.5, V(-(x_out + 2.0), y, z), V(1, 0, 0))
            cb = Part.makeCylinder(HEAD_D / 2, 2.0 + CB_DEPTH, V(-(x_out + 2.0), y, z), V(1, 0, 0))
            cuts.append(c.fuse(cb))
        else:                         # blind pilot
            cuts.append(Part.makeCylinder(PILOT_D / 2, max(end, 1.0) + 0.5, V(-0.5, y, z), V(1, 0, 0)))

    def stub(radius, y, z, length):
        x0 = -length if sg < 0 else 0.0
        return Part.makeCylinder(radius, length, V(x0, y, z), V(1, 0, 0))

    # nose screws: through the solid nose plug above and below the bushing bore
    z_plug = (Z_RB1 + Z_FB0) / 2
    for y in (NOSE_SCREW_Y, -NOSE_SCREW_Y):
        hole(y, z_plug, math.sqrt(max(r_out(z_plug) ** 2 - y ** 2, 0.0)))
    # ears on top of the head (speaker chamber)
    if EAR_ON:
        for z in (Z_BACK + 10.0, Z_C0 - 4.0):
            yc = R_HEAD + 1.5
            half = half.fuse(stub(EAR_D / 2, yc, z, 7.0))
            hole(yc, z, 7.0, False)
    # screw columns inside the grip: side wall to the split plane, two heights,
    # in front of and behind the centre line
    for sfrac in (0.30, 0.78):
        s_ = GRIP_L * sfrac
        ax_o, an_o = prof(s_, GRIP_W0, GRIP_W1, GRIP_W2) / 2, prof(s_, GRIP_D0, GRIP_D1, GRIP_D2) / 2
        ax_i, an_i = ax_o - WALL, an_o - WALL
        for sgn in (+1, -1):
            d = sgn * 0.55 * an_i
            c = centre(s_) + normal(s_) * d
            xw = ax_i * math.sqrt(max(1 - (d / an_i) ** 2, 0.0)) + 0.8      # into the side wall
            xo = ax_o * math.sqrt(max(1 - (d / an_o) ** 2, 0.0))             # outer surface
            col_old = stub(BOSS_D / 2, c.y, c.z, xw)                         # old: stops 0.8 mm into the wall
            col = stub(BOSS_D / 2, c.y, c.z, xo + 1.0).common(outer)         # new: runs through the whole wall to the outer skin
            EMBED.append((base.common(col_old).Volume, base.common(col).Volume))
            half = half.fuse(col)
            if GUSSET_ON:                                                    # triangle fins: pillar to wall
                x_in = xw - 0.8                                              # wall's inner surface at the pillar
                sx = -1.0 if sg < 0 else 1.0
                Tn, Nn = tangent(s_), normal(s_)
                for u in (Tn, Tn * -1.0, Nn * (1.0 if d > 0 else -1.0)):     # along the grip both ways, and away from the centre line
                    w = u.cross(V(1, 0, 0)); w.normalize()
                    r0, r1 = BOSS_D / 2 - 0.3, BOSS_D / 2 + GUSSET_L
                    base_pt = V(0, c.y, c.z)
                    pts = [base_pt + u * r0 + V(sx * (x_in + 1.0), 0, 0), base_pt + u * r1 + V(sx * (x_in + 1.0), 0, 0),
                           base_pt + u * r0 + V(sx * (x_in - GUSSET_H), 0, 0)]
                    fin = Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(w * GUSSET_T)
                    fin.translate(w * (-GUSSET_T / 2))
                    half = half.fuse(fin.common(outer))                      # never past the outside
            hole(c.y, c.z, xo)
    for c in cuts:
        half = half.cut(c)
    return half


left = build_half(base_left, -1)
right = build_half(base_right, +1)


def add(name, shape):
    o = doc.addObject("Part::Feature", name)
    o.Shape = shape
    return o


add("Probe_Half_L", left)
add("Probe_Half_R", right)

# ---------------------------------------------------------------- wire path check
# a 2 mm bundle from the speaker's solder pads (bottom of the back face) down the wire hole
# and along the grip to the inner end of the jack must stay inside the void
def wire_path():
    pts = [V(0, -SPK_D_R / 2 + 1.0, Z_SPK_B - 0.5), V(0, -SPK_D_R / 2 - 6.0, z_wire),
           V(0, -R_HEAD - GRIP_EMBED + 2.0, z_wire)]     # straight down the hole into the grip first
    for f in (0.12, 0.3, 0.5, 0.7, 0.88):
        pts.append(centre(GRIP_L * f))
    pts.append(Cb - Tb * (BUTT_PANEL_T + 2.1 + 14.2 + 3.5))     # the solder holes at the lug ends
    return pts


path_pts = wire_path()
blocked = 0.0
for p0, p1 in zip(path_pts[:-1], path_pts[1:]):
    d = p1 - p0
    if d.Length < 1e-6:
        continue
    blocked += shell.common(Part.makeCylinder(1.0, d.Length, p0, d)).Volume
print(f"Wire path: {len(path_pts) - 1} segments, hole at Z {z_wire:.2f}, "
      f"{'CLEAR' if blocked < 0.5 else f'BLOCKED ({blocked:.1f} mm^3 inside the shell)'}")
if blocked >= 0.5:
    App.Console.PrintWarning("Wire path blocked: check WIRE_Z and the grip position\n")

# ---------------------------------------------------------------- reference parts (not printed)
def tube(z0, z1, od, idia):
    return zcyl(z0, z1, od).cut(zcyl(z0 - 1, z1 + 1, idia))


BORE_MODEL = BUSH_ID + 0.05                              # drawn 0.05 larger than the shaft so nothing is exactly coincident (real running clearance)
bush_f = tube(Z_FB0, Z_FB1, BUSH_OD, BORE_MODEL).fuse(tube(Z_FB1 - FLANGE_T, Z_FB1, FLANGE_D, BORE_MODEL))
bush_r = tube(Z_RB0, Z_RB1, BUSH_OD, BORE_MODEL).fuse(tube(Z_RB0 - FLANGE_T, Z_RB0, FLANGE_D, BORE_MODEL))
shaft = zcyl(Z_SHAFT_B, SHAFT_OUT, SHAFT_D).cut(zcyl(Z_SHAFT_B - 1.0, Z_SHAFT_B + SHAFT_TAP_DEPTH, STUD_D))
shaft_len = SHAFT_OUT - Z_SHAFT_B                       # plug face to the tube's front end
if SHAFT_BORE_D > 0:
    tube_len = shaft_len - PLUG_PROUD
    m_tube = math.pi * ((SHAFT_D / 2) ** 2 - (SHAFT_BORE_D / 2) ** 2) * tube_len * 1.6e-3                 # carbon fibre
    m_plug = (math.pi * ((SHAFT_BORE_D - 0.05) / 2) ** 2 * (PLUG_PROUD + PLUG_IN)
              - math.pi * 2.1 ** 2 * (SHAFT_TAP_DEPTH + 1.5)) * 2.7e-3                                    # aluminum, drilled 4.2
    print(f"Shaft: {shaft_len:.1f} mm overall: carbon tube {SHAFT_D:.0f} x {SHAFT_BORE_D:.0f} x {tube_len:.1f} mm + aluminum plug "
          f"{PLUG_PROUD + PLUG_IN:.1f} mm ({PLUG_PROUD:.1f} proud): about {m_tube:.1f} + {m_plug:.1f} = {m_tube + m_plug:.1f} g")
else:
    print(f"Shaft: solid {SHAFT_D:.0f} mm rod, {shaft_len:.0f} mm, about {shaft.Volume * 2.7e-3:.1f} g aluminum")
speaker = zcyl(Z_SPK_B, Z_SPK_STEP, SPK_D_R).fuse(zcyl(Z_SPK_STEP, Z_SPK_F, SPK_D_F)).fuse(zcyl(Z_SPK_F - HUB_BELOW_RIM, Z_SPK_F + STUD_H, STUD_D))
# jack in its own frame (z along the grip, 0 = butt end face, + outward), then placed
def lcyl(r, z0, z1):
    return Part.makeCylinder(r, z1 - z0, V(0, 0, z0))


def lbox(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


z_fl0, z_fl1 = -(BUTT_PANEL_T + 2.1), -BUTT_PANEL_T          # flange, inside the recess
z_bd0 = z_fl0 - 14.2                                         # back of the body
jk = lcyl(3.0, z_fl1, 2.0)                                   # M6 thread through the wall
jk = jk.fuse(lcyl(4.75, z_fl0, z_fl1))                       # flange
jk = jk.fuse(lcyl(3.95, z_bd0, z_fl0))                       # body
nut = lcyl(4.75, 0.0, 2.0)                                   # knurled nut outside the butt
for i in range(30):
    a_ = 2 * math.pi * i / 30
    nut = nut.cut(Part.makeCylinder(0.35, 2.2, V(4.85 * math.cos(a_), 4.85 * math.sin(a_), -0.1)))
jk = jk.fuse(nut)
jk = jk.cut(lcyl(1.8, 2.0 - 15.0, 2.1))                      # plug bore, 3.6 mm
sleeve = lbox(-1.75, 1.75, -3.2, -2.8, z_bd0 - 6.3, z_bd0)   # solder lugs (approximate)
sleeve = sleeve.cut(Part.makeCylinder(0.6, 1.0, V(0, -3.5, z_bd0 - 6.3 + 3.5), V(0, 1, 0)))
jk = jk.fuse(sleeve)
jk = jk.fuse(lbox(-1.3, -0.9, -1.5, 1.5, z_bd0 - 6.3, z_bd0))    # ring
jk = jk.fuse(lbox(0.9, 1.3, -1.5, 1.5, z_bd0 - 6.3, z_bd0))      # tip
mm = App.Matrix()
Nb = Tb.cross(V(1, 0, 0))
mm.A11, mm.A21, mm.A31 = 1.0, 0.0, 0.0
mm.A12, mm.A22, mm.A32 = Nb.x, Nb.y, Nb.z
mm.A13, mm.A23, mm.A33 = Tb.x, Tb.y, Tb.z
mm.A14, mm.A24, mm.A34 = Cb.x, Cb.y, Cb.z
jack = jk.copy()
jack.Placement = P(mm)
if HEATSINK_ON:
    cap = zcyl(Z_CAP_B, Z_CAP_F, CAP_D)
    n_pins = 0
    for _i in range(-3, 4):                                    # 7 x 7 grid with the four corner pins missing: 45 pins
        for _j in range(-3, 4):
            if abs(_i) == 3 and abs(_j) == 3:
                continue
            cap = cap.fuse(zcyl(Z_CAP_B - PIN_H, Z_CAP_B + 0.01, PIN_D, _i * PIN_PITCH, _j * PIN_PITCH))
            n_pins += 1
    print(f"Heat-sink (Fischer ICK S R 28,5 x 6,5): plate D {CAP_D:.1f} x {CAP_T:.1f}, {n_pins} pins {PIN_D:.1f} dia x {PIN_H:.1f} long on a {PIN_PITCH:.1f} pitch, "
          f"{cap.Volume * 2.7e-3:.2f} g aluminum (datasheet 4.41 g)")
# shaft as two parts you can build: carbon tube + turned aluminum plug (M5 tap drill 4.2, no glue grooves)
if SHAFT_BORE_D > 0:
    z_tube0 = Z_SHAFT_B + PLUG_PROUD                             # the tube's rear end
    shaft_tube = zcyl(z_tube0, SHAFT_OUT, SHAFT_D).cut(zcyl(z_tube0 - 1.0, SHAFT_OUT + 1.0, SHAFT_BORE_D))
    PLUG_D = SHAFT_BORE_D - 0.05                                 # slides into the tube with a 0.025 mm glue line
    shaft_plug = zcyl(Z_SHAFT_B, z_tube0 + PLUG_IN, PLUG_D).cut(zcyl(Z_SHAFT_B - 1.0, Z_SHAFT_B + SHAFT_TAP_DEPTH, STUD_D + 0.05))   # drawn at the M5 thread size so the stud does not show as an overlap; you drill 4.2 and tap
    print(f"Plug: {PLUG_D:.2f} mm dia x {PLUG_PROUD + PLUG_IN:.1f} mm long ({PLUG_IN:.1f} in the tube, {PLUG_PROUD:.1f} proud), "
          f"tap drill 4.2 then M5 x {SHAFT_TAP_DEPTH:.1f} through (no glue grooves)")
    shaft_parts = [("Shaft_Tube_CF", shaft_tube), ("Shaft_Plug_Al", shaft_plug)]
else:
    shaft_parts = [("Shaft_8mm", shaft)]
tip = None
if TIP_ON:                                                       # printed add-on: plug in the tube, 8 mm domed body
    tip = zcyl(SHAFT_OUT - TIP_PLUG_L, SHAFT_OUT, SHAFT_BORE_D - 0.1 if SHAFT_BORE_D > 0 else SHAFT_D - 0.1)
    tip = tip.fuse(zcyl(SHAFT_OUT, SHAFT_OUT + TIP_LEN - SHAFT_D / 2, SHAFT_D))
    tip = tip.fuse(Part.makeSphere(SHAFT_D / 2, V(0, 0, SHAFT_OUT + TIP_LEN - SHAFT_D / 2)))
    print(f"Tip add-on: {SHAFT_D:.0f} mm, {TIP_LEN:.0f} mm past the tube end ({SHAFT_OUT + TIP_LEN:.0f} mm past the nose), plug {TIP_PLUG_L:.0f} mm")
refs = [("Bushing_Front", bush_f), ("Bushing_Rear", bush_r)] + shaft_parts + [
        ("Speaker_30mm", speaker), ("Jack_35PRM3", jack)] + ([("Heatsink_Cap_Al", cap)] if HEATSINK_ON else []) + ([("Tip_Overlay_8mm", tip)] if TIP_ON else [])
for n_, s_ in refs:
    add(n_, s_)

# ---------------------------------------------------------------- colours (FreeCAD window only)
STANDARD_COLORS = {"Probe_Half_L": (0.04, 0.42, 0.47), "Probe_Half_R": (0.04, 0.42, 0.47), "Shaft_Tube_CF": (0.05, 0.05, 0.06),
                   "Shaft_Plug_Al": (0.8, 0.82, 0.85), "Shaft_8mm": (0.05, 0.05, 0.06), "Speaker_30mm": (0.15, 0.15, 0.18),
                   "Bushing_Front": (0.75, 0.46, 0.2), "Bushing_Rear": (0.75, 0.46, 0.2), "Jack_35PRM3": (0.72, 0.72, 0.74),
                   "Heatsink_Cap_Al": (0.8, 0.82, 0.85), "Tip_Overlay_8mm": (0.93, 0.93, 0.91)}
if App.GuiUp and COLOR_MODE:
    try:
        import random
        import colorsys
        random.seed()                                   # a different set every run
        for o in doc.Objects:
            if o.TypeId != "Part::Feature":
                continue
            if COLOR_MODE == 2:
                rgb = colorsys.hsv_to_rgb(random.random(), random.uniform(0.55, 0.9), random.uniform(0.65, 0.95))
            else:
                rgb = STANDARD_COLORS.get(o.Name, (0.7, 0.7, 0.7))
            o.ViewObject.ShapeColor = tuple(rgb)
    except Exception as ex:
        App.Console.PrintWarning(f"colouring skipped: {ex}\n")

doc.recompute()
if doc.FileName:
    doc.save()
else:
    doc.saveAs(OUT_FCSTD)

# ---------------------------------------------------------------- report
ob = outer.BoundBox
print(f"Body: {ob.XLength:.1f} wide x {ob.YLength:.1f} tall x {ob.ZLength:.1f} long (shaft adds {SHAFT_OUT:.0f} past the nose)")
print(f"Head: R {R_HEAD:.1f} (D {2 * R_HEAD:.1f}); nose D {2 * R_NOSE:.1f}; speaker pocket D {2 * R_POCKET:.1f} front / {2 * R_POCKET_R:.1f} rear")
print(f"Z stations: nose 0, front bushing {Z_FB0:.1f}, rear bushing {Z_RB0:.1f}..{Z_RB1:.1f}, "
      f"shaft rear {Z_SHAFT_B:.1f}, speaker {Z_SPK_B:.1f}..{Z_SPK_F:.1f}, back {Z_BACK:.1f}")
gp = [centre(GRIP_L * f) for f in (0, 1)]
print(f"Grip: {GRIP_L:.0f} long, butt at Y {gp[1].y:.1f} Z {gp[1].z:.1f}; "
      f"circumference at the palm swell about "
      f"{math.pi * (1.5 * (GRIP_W1 / 2 + GRIP_D1 / 2) - math.sqrt(GRIP_W1 / 2 * GRIP_D1 / 2)):.0f} mm")
for pn, ps in (("Left", left), ("Right", right)):
    print(f"{pn} half: {len(ps.Solids)} solid(s), volume {ps.Volume / 1000:.1f} cm^3")
    if len(ps.Solids) != 1:
        App.Console.PrintError(f"WARNING: {pn} half is {len(ps.Solids)} separate pieces\n")
for rn, rs in refs:
    for sn, ss in (("Half_L", left), ("Half_R", right)):
        v = rs.common(ss).Volume
        if v > 0.01:
            msg = f"INTERFERENCE {rn} x {sn}: {v:.2f} mm^3"
            print(msg); App.Console.PrintWarning(msg + "\n")
print("Screw room (M3, head recessed 3 mm, pilot blind): " +
      ", ".join(f"{end + xo - CB_DEPTH:.1f}" for _, _, xo, end, _c in SCREWS) + " mm  (nose, nose, ears, columns)")
print(f"Shaft position: rear face at Z {Z_SHAFT_B:.1f} (seated on the hub), M5 tapped {SHAFT_TAP_DEPTH:.1f} deep in the plug")
# loose parts against each other (touching is fine, overlapping is not)
names_ = [n for n, _ in refs]
for i_ in range(len(refs)):
    for j_ in range(i_ + 1, len(refs)):
        ni, si = refs[i_]; nj, sj = refs[j_]
        if not si.BoundBox.intersect(sj.BoundBox):
            continue
        v = si.common(sj).Volume
        if v > 0.01:
            msg = f"INTERFERENCE {ni} x {nj}: {v:.2f} mm^3"
            print(msg); App.Console.PrintWarning(msg + "\n")
# the two halves must only touch
vh = left.common(right).Volume
print(f"Halves overlap: {vh:.3f} mm^3 {'(ok)' if vh < 0.5 else '(PROBLEM)'}")
# right-half pilot holes must not break through the outside: distance from each blind pilot's end to the outer skin
worst = 1e9
for y_, z_, xo_, end_, chk_ in SCREWS:
    if not chk_:
        continue
    for ang in range(0, 360, 90):
        pt = V(end_, y_ + 1.35 * math.cos(math.radians(ang)), z_ + 1.35 * math.sin(math.radians(ang)))
        worst = min(worst, skin.distToShape(Part.Vertex(pt))[0])
neck_old = math.pi * ((BOSS_D / 2) ** 2 - (HEAD_D / 2) ** 2)           # the old 3 mm recess left only this ring at the pillar base
neck_new = math.pi * ((BOSS_D / 2) ** 2 - (CLEAR_D / 2) ** 2) + (3 * GUSSET_L * GUSSET_T if GUSSET_ON else 0.0)
print(f"Pillar neck at the wall: {neck_new:.0f} mm^2 now ({'with 3 fins' if GUSSET_ON else 'no fins'}), the old recess left {neck_old:.1f} mm^2; "
      f"recess depth {CB_DEPTH:.1f} against a {WALL:.1f} mm wall {'(ok)' if CB_DEPTH <= WALL - 0.4 else '(TOO DEEP: it cuts into the pillar)'}")
if EMBED:
    print(f"Grip columns anchored in the wall: {min(n for _o, n in EMBED):.0f} mm^3 least (the old stub-in design had {min(o for o, _n in EMBED):.0f}); "
          f"each now runs through the full wall thickness")
print(f"Pilot holes: closest approach to the outside {worst:.2f} mm {'(ok)' if worst >= MIN_WALL - 0.01 else '(THIN: lengthen the wall or shorten the pilot)'}")
# ---------------------------------------------------------------- build list (from the current sheet)
def std_screw(room):
    return max([L_ for L_ in (6, 8, 10, 12, 16, 20, 25, 30, 35, 40) if L_ <= room - 0.2], default=0)


kinds = ["nose"] * 2 + (["ear"] * 2 if EAR_ON else []) + ["grip column"] * 4
print("BUILD LIST")
print(f"  print:    Probe_Half_L, Probe_Half_R, Tip_Overlay_8mm ({SHAFT_D:.0f} mm tip, {TIP_LEN:.0f} mm past the tube)" if TIP_ON
      else "  print:    Probe_Half_L, Probe_Half_R")
print(f"  bushings: 2 x {BUSH_ID:.0f} x {BUSH_OD:.1f} x {BUSH_L:.1f} mm flanged ({FLANGE_D:.0f} x {FLANGE_T:.1f} mm flange)")
if SHAFT_BORE_D > 0:
    print(f"  tube:     {SHAFT_D:.0f} x {SHAFT_BORE_D:.0f} x {SHAFT_OUT - Z_SHAFT_B - PLUG_PROUD:.1f} mm carbon fibre")
    print(f"  plug:     {SHAFT_BORE_D - 0.05:.2f} mm rod, {PLUG_PROUD + PLUG_IN:.1f} mm long ({PLUG_PROUD:.1f} proud), drill 4.2, tap M5 x {SHAFT_TAP_DEPTH:.1f}")
if HEATSINK_ON:
    print(f"  heat sink: Fischer ICK S R 28,5 x 6,5 (plate {CAP_D:.1f} x {CAP_T:.1f} mm, pins {PIN_H:.1f} mm) + {SPK_BACK_PAD:.1f} mm thermal pad")
rooms = {}
for kind, (_y, _z, xo, end, _c) in zip(kinds, SCREWS):                # one length per kind: the shortest room
    rooms.setdefault(kind, []).append(end + xo - CB_DEPTH)
counts = {}
for kind, rl in rooms.items():
    counts[(kind, std_screw(min(rl)))] = len(rl)
print("  screws:   " + ", ".join(f"{n} x M3 x {L_} ({kind})" for (kind, L_), n in counts.items()))
print(f"  jack:     Switchcraft 35PRM3; wire 2 x {abs(centre(GRIP_L).y - (-R_POCKET_R)) + 40:.0f} mm")
print(f"saved {doc.FileName}")
print("done")
