# Bioresonance probe - body (clamshell, bent grip)
#
# A 30 mm vibration speaker (spiral-spring suspension, M8 centre stud) drives an
# M8 shaft through a coupling nut.  The shaft rides in two nylon bushings that take
# the side force; the speaker only pushes along the axis.  The body is two mirror
# halves (split on the X = 0 plane) held by M3 self-tappers.  A bent, oval grip hangs
# under the head, with the 3.5 mm jack (Switchcraft 35PRM3) in the butt.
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
SPK_D, SPK_H = 30.0, 17.0     # body diameter, height (drawing)
STUD_H = 6.0                  # centre stud above the speaker's front rim - MEASURE
SOFT = 1.5                    # foam/silicone layer around the speaker
SPK_BACK_PAD = 1.5            # foam behind the speaker
BACK_T = 3.0                  # rear wall behind the pad
SHOULDER_T = 3.0              # wall in front of the speaker rim (holds the speaker in)
# shaft, nut and bushings
SHAFT_D = 8.0
SHAFT_OUT = 12.0              # shaft sticks out beyond the nose (your spec)
SHAFT_IN = 8.0                # shaft thread engaged in the coupling nut
NUT_L, NUT_AF = 24.0, 13.0    # M8 coupling nut (DIN 6334), across flats
NUT_GAP = 2.0                 # speaker rim to the back of the nut at rest
NUT_CLEAR = 3.5               # rear bushing flange to the nut front (covers the stroke)
BUSH_ID, BUSH_OD, BUSH_L = 8.0, 12.0, 10.0   # nylon flanged bushing
FLANGE_D, FLANGE_T = 16.0, 1.5
BUSH_FIT = 0.1                # pocket diameter = OD + this
BUSH_SPACE = 24.0             # centre-to-centre between the two bushings
R_FRONT = 9.5                 # chamber radius around the nut and the stud
# outer shape
R_NOSE = 13.0                 # nose radius around the bushings
HEAD_FILLET = 5.0             # rear edge round
NOSE_FILLET = 1.5
# grip
GRIP_Z = -60.0                # grip start (centre) along the shaft axis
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
# screws (M3 self-tappers)
BOSS_D, PILOT_D, CLEAR_D, HEAD_D = 7.0, 2.7, 3.4, 6.2
EAR_ON = 1                    # two screw ears on top of the head (0 = none)
EAR_D = 7.0
WIRE_D = 6.0                  # wire hole from the speaker chamber to the grip

PARAMS = [
    ("WALL", "shell wall"), ("FIT", "speaker pocket clearance per side"),
    ("SPK_D", "speaker diameter"), ("SPK_H", "speaker height"),
    ("STUD_H", "centre stud above the speaker rim (measure)"),
    ("SOFT", "foam layer around the speaker"), ("SPK_BACK_PAD", "foam behind the speaker"),
    ("BACK_T", "rear wall thickness"), ("SHOULDER_T", "wall in front of the speaker rim"),
    ("SHAFT_D", "shaft diameter"), ("SHAFT_OUT", "shaft sticks out beyond the nose"),
    ("SHAFT_IN", "shaft thread engaged in the coupling nut"),
    ("NUT_L", "coupling nut length"), ("NUT_AF", "coupling nut across flats"),
    ("NUT_GAP", "speaker rim to nut back at rest"), ("NUT_CLEAR", "rear bushing to nut front (stroke room)"),
    ("BUSH_ID", "bushing bore"), ("BUSH_OD", "bushing outside diameter"), ("BUSH_L", "bushing length"),
    ("FLANGE_D", "bushing flange diameter"), ("FLANGE_T", "bushing flange thickness"),
    ("BUSH_FIT", "bushing pocket diameter over OD"),
    ("BUSH_SPACE", "distance between bushing centres (more = stiffer against side force)"),
    ("R_FRONT", "chamber radius around the nut"),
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
    ("HEAD_D", "M3 screw head counterbore"),
    ("EAR_ON", "screw ears on top of the head (0/1)"), ("EAR_D", "ear diameter"),
    ("WIRE_D", "wire hole speaker chamber to grip"),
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
Z_FB0 = -L                                              # front bushing (flange at the nose face)
# bushing centres: front at -L/2, rear at -L/2 - BUSH_SPACE
Z_RB_C = -L / 2 - BUSH_SPACE
Z_RB0, Z_RB1 = Z_RB_C - L / 2, Z_RB_C + L / 2          # rear bushing, rear flange behind Z_RB0
Z_NUT_F = Z_RB0 - FLANGE_T - NUT_CLEAR
Z_NUT_B = Z_NUT_F - NUT_L
Z_SPK_F = Z_NUT_B - NUT_GAP                             # speaker front rim
Z_SPK_B = Z_SPK_F - SPK_H
Z_CAV_B = Z_SPK_B - SPK_BACK_PAD                        # back of the speaker chamber
Z_BACK = Z_CAV_B - BACK_T                               # outside rear
R_POCKET = SPK_D / 2 + SOFT + FIT
R_HEAD = R_POCKET + WALL
Z_C0 = Z_SPK_F + SHOULDER_T                             # head cylinder ends, cone starts
Z_C1 = Z_RB0                                            # cone ends at the rear bushing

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
cav_head = revolve([(0, Z_CAV_B), (R_POCKET, Z_CAV_B), (R_POCKET, Z_SPK_F), (R_FRONT, Z_SPK_F),
                    (R_FRONT, Z_RB0), (0, Z_RB0)])
S_CAV0 = GRIP_EMBED + WALL
S_CAV1 = GRIP_L - (BUTT_PANEL_T + max(0.0, 3.5 - BUTT_PANEL_T))   # solid butt (3.5 total)
cav_grip = grip_solid(WALL, S_CAV0, S_CAV1)
z_wire = Z_SPK_B + 8.0
wire = Part.makeCylinder(WIRE_D / 2, R_HEAD - R_POCKET + 12.0, V(0, -R_POCKET + 1.0, z_wire), V(0, -1, 0))
cavity = cav_head.fuse(cav_grip).fuse(wire)

shell = outer.cut(cavity)

# ---------------------------------------------------------------- bushing pockets and bore
def zcyl(z0, z1, d, x=0.0, y=0.0):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, y, z0))


bp = BUSH_OD + BUSH_FIT
shell = shell.cut(zcyl(Z_FB0, 0.0, bp))
shell = shell.cut(zcyl(-FLANGE_T, 0.0 + 0.001, FLANGE_D + 0.2))          # front flange recess
shell = shell.cut(zcyl(Z_RB0, Z_RB1, bp))
shell = shell.cut(zcyl(Z_RB0 - FLANGE_T - 0.01, Z_RB0 + 0.01, FLANGE_D + 0.2))   # rear flange sits in the chamber
shell = shell.cut(zcyl(Z_RB0 - 1.0, 1.0, SHAFT_D + 1.0))                  # shaft bore through the nose plug

# jack in the butt: along the grip centre line (local z = along T, 0 = butt end face)
Tb = tangent(GRIP_L)
Cb = centre(GRIP_L)


def tcyl(radius, z0, z1):
    return Part.makeCylinder(radius, z1 - z0, Cb + Tb * z0, Tb)


butt_total = BUTT_PANEL_T + max(0.0, 3.5 - BUTT_PANEL_T)
shell = shell.cut(tcyl(JACK_HOLE_D / 2, -butt_total - 1.0, 1.0))
shell = shell.cut(tcyl(JACK_SPOT_D / 2, -butt_total, -BUTT_PANEL_T))

# ---------------------------------------------------------------- split
big = 400.0
base_left = shell.common(Part.makeBox(big, big, big, V(-big, -big / 2, -big / 2)))      # x < 0
base_right = shell.common(Part.makeBox(big, big, big, V(0, -big / 2, -big / 2)))        # x > 0


def build_half(base, sg):
    """Add this half's screw columns and ears, then cut its holes (sg = -1 left, +1 right)."""
    half = base
    cuts = []

    def hole(y, z, x_out):
        if sg < 0:                    # clearance + counterbore from the outside
            c = Part.makeCylinder(CLEAR_D / 2, x_out + 2.5, V(-(x_out + 2.0), y, z), V(1, 0, 0))
            cb = Part.makeCylinder(HEAD_D / 2, 5.0, V(-(x_out + 2.0), y, z), V(1, 0, 0))
            cuts.append(c.fuse(cb))
        else:                         # blind pilot
            cuts.append(Part.makeCylinder(PILOT_D / 2, max(x_out - 1.5, 1.0) + 0.5, V(-0.5, y, z), V(1, 0, 0)))

    def stub(radius, y, z, length):
        x0 = -length if sg < 0 else 0.0
        return Part.makeCylinder(radius, length, V(x0, y, z), V(1, 0, 0))

    # nose screws: through the solid nose plug above and below the bushing bore
    z_plug = (Z_RB1 + Z_FB0) / 2
    for y in (R_FRONT, -R_FRONT):
        hole(y, z_plug, math.sqrt(max(R_NOSE ** 2 - y ** 2, 0.0)))
    # ears on top of the head (speaker chamber)
    if EAR_ON:
        for z in (Z_BACK + 10.0, Z_C0 - 4.0):
            yc = R_HEAD + 1.5
            half = half.fuse(stub(EAR_D / 2, yc, z, 7.0))
            hole(yc, z, 7.0)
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
            half = half.fuse(stub(BOSS_D / 2, c.y, c.z, xw))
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

# ---------------------------------------------------------------- reference parts (not printed)
def tube(z0, z1, od, idia):
    return zcyl(z0, z1, od).cut(zcyl(z0 - 1, z1 + 1, idia))


bush_f = tube(Z_FB0, 0.0, BUSH_OD, BUSH_ID).fuse(tube(-FLANGE_T, 0.0, FLANGE_D, BUSH_ID))
bush_r = tube(Z_RB0, Z_RB1, BUSH_OD, BUSH_ID).fuse(tube(Z_RB0 - FLANGE_T, Z_RB0, FLANGE_D, BUSH_ID))
shaft = zcyl(Z_NUT_F - SHAFT_IN, SHAFT_OUT, SHAFT_D)
rc = NUT_AF / math.sqrt(3)
hexpts = [V(rc * math.cos(math.radians(a)), rc * math.sin(math.radians(a)), Z_NUT_B) for a in range(0, 360, 60)]
nut = Part.Face(Part.makePolygon(hexpts + [hexpts[0]])).extrude(V(0, 0, NUT_L))
speaker = zcyl(Z_SPK_B, Z_SPK_F, SPK_D).fuse(zcyl(Z_SPK_F, Z_SPK_F + STUD_H, 8.0))
jack = tcyl(3.0, -BUTT_PANEL_T, 2.0)                                            # thread through the wall
jack = jack.fuse(tcyl(4.75, -BUTT_PANEL_T - 1.5, -BUTT_PANEL_T))                # flange (inside)
jack = jack.fuse(tcyl(3.95, -BUTT_PANEL_T - 1.5 - 14.2, -BUTT_PANEL_T - 1.5))   # body
refs = [("Bushing_Front", bush_f), ("Bushing_Rear", bush_r), ("Shaft_M8", shaft),
        ("Coupling_Nut_M8", nut), ("Speaker_30mm", speaker), ("Jack_35PRM3", jack)]
for n_, s_ in refs:
    add(n_, s_)

doc.recompute()
if doc.FileName:
    doc.save()
else:
    doc.saveAs(OUT_FCSTD)

# ---------------------------------------------------------------- report
ob = outer.BoundBox
print(f"Body: {ob.XLength:.1f} wide x {ob.YLength:.1f} tall x {ob.ZLength:.1f} long (shaft adds {SHAFT_OUT:.0f} past the nose)")
print(f"Head: R {R_HEAD:.1f} (D {2 * R_HEAD:.1f}); nose D {2 * R_NOSE:.1f}; speaker pocket D {2 * R_POCKET:.1f}")
print(f"Z stations: nose 0, front bushing {Z_FB0:.1f}, rear bushing {Z_RB0:.1f}..{Z_RB1:.1f}, "
      f"nut {Z_NUT_B:.1f}..{Z_NUT_F:.1f}, speaker {Z_SPK_B:.1f}..{Z_SPK_F:.1f}, back {Z_BACK:.1f}")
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
        if v > 0.5:
            msg = f"INTERFERENCE {rn} x {sn}: {v:.2f} mm^3"
            print(msg); App.Console.PrintWarning(msg + "\n")
print(f"saved {doc.FileName}")
print("done")
