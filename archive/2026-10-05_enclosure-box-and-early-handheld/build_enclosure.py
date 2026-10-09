# FCI SAMD51 Universal Controller - parametric enclosure
#
# Builds a two-piece enclosure (base tray + lid) around the KiCad board STEP,
# with a section ahead of the board's top edge for a 2.4" ILI9341 SPI TFT
# (MSP2402-style, 77.18 x 42.72 mm PCB) held in a pocket with snap clips.
#
# Run headless:   freecadcmd build_enclosure.py
# Or in FreeCAD:  Macro > Macros... > build_enclosure.py
#
# Coordinates match the board STEP exported by kicad-cli: X/Y are KiCad
# coordinates with Y negated, Z = 0 is the PCB bottom face.

import os
import FreeCAD as App
import Part
import Import
from FreeCAD import Vector as V

HERE = os.path.dirname(os.path.abspath(__file__))
BOARD_STEP = os.path.join(HERE, "FCI-SAMD51-Universal-Controller.step")

# ---------------------------------------------------------------- parameters
WALL = 2.5            # side wall thickness
FLOOR = 2.5           # base floor thickness
LID = 2.5             # lid plate thickness
FIT = 0.3             # sliding clearance (lid skirt, display pocket)

# Board (from Edge.Cuts) and its mounting holes H1..H4
BX0, BX1 = 95.2, 195.2
BY0, BY1 = -133.4, -67.5
PCB_T = 1.6
HOLES = [(102.2, -113.5), (192.1, -130.8), (112.3, -74.9), (193.0, -72.7)]

# Board sits on bought plastic standoffs; the floor only gets a hole for each.
STANDOFF_H = 6.35     # floor-top to PCB bottom = your standoff length (THT pins reach -3.6)
STANDOFF_HOLE_D = 3.2 # M3 nylon screw / 3.2 mm snap-in; change to suit your standoffs

# Interior extents.  Left side: USB-B / barrel / rocker overhang to X=92.55.
IN_X0 = 92.3
IN_X1 = BX1 + 1.0
IN_Y0 = BY0 - 1.0

# Display (MSP2402 2.4" SPI ILI9341).  Measure your module and adjust.
DISP_W, DISP_H = 77.18, 42.72     # display PCB
DISP_PCB_T = 1.6
DISP_GLASS_T = 2.6                # glass + backlight stack above the PCB
DISP_AA_W, DISP_AA_H = 48.96, 36.72  # active area
DISP_AA_OFFSET_X = -3.5           # active-area centre relative to PCB centre
                                  # (negative = away from the pin header,
                                  # which faces +X toward J7)
DISP_GAP_TO_BOARD = 3.0           # display PCB edge to board top edge
DISP_TOP_MARGIN = 3.0             # display PCB edge to interior top wall
WINDOW_MARGIN = 1.0               # window bigger than active area per side

IN_Y1 = BY1 + DISP_GAP_TO_BOARD + DISP_H + DISP_TOP_MARGIN

# Heights
INNER_H = 22.0        # PCB bottom to lid underside (KK plug on J8 ~ 19)
Z_FLOOR_TOP = -STANDOFF_H
Z_BASE_BOT = Z_FLOOR_TOP - FLOOR
Z_LID_BOT = INNER_H
Z_LID_TOP = Z_LID_BOT + LID

# Lid screws (M3 x 8 self-tapping into corner bosses)
BOSS_D = 7.0
BOSS_PILOT = 2.5
LID_SCREW_CLEAR = 3.4
BOSS_INSET = 3.5      # boss centre from the interior corner
BOSS_LOW_START = 6.0  # bottom bosses over the board start above H2's screw head

# Lid features over the board
LED_XY = (162.25, -76.7)          # RGB LED1
LED_HOLE_D = 5.4
RESET_XY = (171.675, -101.425)    # RESET1, paper-clip hole
RESET_HOLE_D = 2.5
BUTTON_XY = (170.125, -125.725)   # SW2 12x12 tactile, top at Z = 10.1
BUTTON_TOP_Z = 10.1
BUTTON_D = 10.0                   # plunger stem diameter
ENCODER_XY = (140.0, -112.0)      # EC11 encoder module on cable (J8)
ENCODER_HOLE_D = 7.2

# Side-wall cutouts: components that reach past the board's left edge
EDGE_PARTS = {   # label prefix -> extra clearance per side
    "USB-B-TH_USB-109C-B-CU": 1.5,          # room for the plug overmould
    "BarrelJack_GCT_DCJ200-10-A": 0.75,
    "SW-TH_KCD11-BL": 0.5,
}


def log(msg):
    print(msg, flush=True)


def box(x0, y0, z0, x1, y1, z1):
    x0, x1 = sorted((x0, x1))
    y0, y1 = sorted((y0, y1))
    z0, z1 = sorted((z0, z1))
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(x, y, z0, z1, d):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, y, z0))


def rounded_rect(x0, y0, x1, y1, z0, h, r):
    """Vertical prism with rounded corners."""
    core = box(x0 + r, y0, z0, x1 - r, y1, z0 + h).fuse(
        box(x0, y0 + r, z0, x1, y1 - r, z0 + h))
    for cx, cy in ((x0 + r, y0 + r), (x1 - r, y0 + r),
                   (x0 + r, y1 - r), (x1 - r, y1 - r)):
        core = core.fuse(cyl(cx, cy, z0, z0 + h, 2 * r))
    return core.removeSplitter()


# ---------------------------------------------------------------- board
doc = App.newDocument("FCI_Enclosure")
Import.insert(BOARD_STEP, doc.Name)
board_objs = [o for o in doc.Objects]
board_shapes = []
for o in board_objs:
    # placed components are App::Part containers; their Part::Feature children
    # hold the same geometry in local coordinates, so skip those (except the PCB)
    placed = o.TypeId == "App::Part" or o.Label.endswith("_PCB")
    if placed and not o.Shape.isNull() and o.Shape.BoundBox.XLength < 90 or o.Label.endswith("_PCB"):
        board_shapes.append((o.Label, o.Shape))

edge_cutouts = []
for prefix, clr in EDGE_PARTS.items():
    for label, shp in board_shapes:
        bb = shp.BoundBox
        if label.startswith(prefix) and bb.XMin < BX0 < bb.XMax:
            # mesh points of the part that sit past the board edge
            pts = [p for p in shp.tessellate(0.1)[0] if p.x < BX0 - 0.2]
            ys = [p.y for p in pts]
            zs = [p.z for p in pts]
            edge_cutouts.append((prefix, min(ys) - clr, max(ys) + clr,
                                 min(zs) - clr, max(zs) + clr))
            break
    else:
        App.Console.PrintWarning(f"edge part not found: {prefix}\n")

log("edge cutouts: " + ", ".join(f"{n} Y{a:.1f}..{b:.1f} Z{c:.1f}..{d:.1f}" for n, a, b, c, d in edge_cutouts))

# ---------------------------------------------------------------- base
OX0, OX1 = IN_X0 - WALL, IN_X1 + WALL
OY0, OY1 = IN_Y0 - WALL, IN_Y1 + WALL
R_OUT = 3.0

base = rounded_rect(OX0, OY0, OX1, OY1, Z_BASE_BOT, Z_LID_BOT - Z_BASE_BOT, R_OUT)
cavity = rounded_rect(IN_X0, IN_Y0, IN_X1, IN_Y1, Z_FLOOR_TOP,
                      Z_LID_BOT - Z_FLOOR_TOP + 1, R_OUT - WALL + 0.5)
base = base.cut(cavity)

for x, y in HOLES:
    base = base.cut(cyl(x, y, Z_BASE_BOT - 1, Z_FLOOR_TOP + 1, STANDOFF_HOLE_D))
log("base shell + standoff holes")

bosses = [
    (IN_X0 + BOSS_INSET, IN_Y1 - BOSS_INSET, Z_FLOOR_TOP),    # top-left
    (IN_X1 - BOSS_INSET, IN_Y1 - BOSS_INSET, Z_FLOOR_TOP),    # top-right
    (112.0, IN_Y0 + BOSS_INSET, BOSS_LOW_START),               # bottom-left, right of barrel jack
    (IN_X1 - BOSS_INSET, IN_Y0 + BOSS_INSET, BOSS_LOW_START),  # bottom-right
]
for x, y, z0 in bosses:
    b = cyl(x, y, z0, Z_LID_BOT, BOSS_D)
    if z0 > Z_FLOOR_TOP:
        # 45 degree cone underneath so it prints without support
        b = b.fuse(Part.makeCone(0.01, BOSS_D / 2, BOSS_D / 2, V(x, y, z0 - BOSS_D / 2)))
    # tie the boss into the corner walls
    wx = IN_X0 if x < (IN_X0 + IN_X1) / 2 else IN_X1
    wy = IN_Y0 if y < (IN_Y0 + IN_Y1) / 2 else IN_Y1
    b = b.fuse(box(min(x, wx) - 0.5, min(y, wy) - 0.5, z0,
                   max(x, wx) + 0.5, max(y, wy) + 0.5, Z_LID_BOT))
    base = base.fuse(b)
    base = base.cut(cyl(x, y, z0 + 1.0 if z0 > Z_FLOOR_TOP else Z_FLOOR_TOP + 2,
                        Z_LID_BOT + 0.1, BOSS_PILOT))
    log(f"boss {x:.1f},{y:.1f}")

for name, y0, y1, z0, z1 in edge_cutouts:
    base = base.cut(box(OX0 - 1, y0, max(z0, Z_FLOOR_TOP), IN_X0 + 0.5, y1, z1))
    log(f"cutout {name}")

base = base.removeSplitter()
log("base done")

# ---------------------------------------------------------------- lid
lid = rounded_rect(OX0, OY0, OX1, OY1, Z_LID_BOT, LID, R_OUT)

# locating skirt just inside the walls, notched around the bosses
SKIRT_T, SKIRT_H = 1.2, 3.0
skirt = rounded_rect(IN_X0 + FIT, IN_Y0 + FIT, IN_X1 - FIT, IN_Y1 - FIT,
                     Z_LID_BOT - SKIRT_H, SKIRT_H, 1.0)
skirt = skirt.cut(box(IN_X0 + FIT + SKIRT_T, IN_Y0 + FIT + SKIRT_T, Z_LID_BOT - SKIRT_H - 1,
                      IN_X1 - FIT - SKIRT_T, IN_Y1 - FIT - SKIRT_T, Z_LID_BOT + 1))
for x, y, _ in bosses:
    skirt = skirt.cut(cyl(x, y, Z_LID_BOT - SKIRT_H - 1, Z_LID_BOT + 1, BOSS_D + 2 * FIT + 2))
# keep the skirt clear of the left-wall connectors
for name, y0, y1, z0, z1 in edge_cutouts:
    if z1 > Z_LID_BOT - SKIRT_H:
        skirt = skirt.cut(box(IN_X0 - 1, y0, Z_LID_BOT - SKIRT_H - 1, IN_X0 + 4, y1, Z_LID_BOT))
lid = lid.fuse(skirt)

for x, y, _ in bosses:
    lid = lid.cut(cyl(x, y, Z_LID_BOT - 5, Z_LID_TOP + 1, LID_SCREW_CLEAR))
    lid = lid.cut(Part.makeCone(LID_SCREW_CLEAR / 2, 3.2, 1.6,
                                V(x, y, Z_LID_TOP - 1.6)))   # countersink

# display pocket: locating rails + 2 snap clips on the long edges
dcx = (IN_X0 + IN_X1) / 2
dy0 = BY1 + DISP_GAP_TO_BOARD
dy1 = dy0 + DISP_H
dx0, dx1 = dcx - DISP_W / 2, dcx + DISP_W / 2
stack = DISP_GLASS_T + DISP_PCB_T
RAIL_T = 1.6

aa_cx = dcx + DISP_AA_OFFSET_X
aa_cy = (dy0 + dy1) / 2
win_w, win_h = DISP_AA_W + 2 * WINDOW_MARGIN, DISP_AA_H + 2 * WINDOW_MARGIN
window = box(aa_cx - win_w / 2, aa_cy - win_h / 2, Z_LID_BOT - 1,
             aa_cx + win_w / 2, aa_cy + win_h / 2, Z_LID_TOP + 1)
# chamfer-ish: a slightly larger shallow recess on the outer face
window = window.fuse(box(aa_cx - win_w / 2 - 1, aa_cy - win_h / 2 - 1, Z_LID_TOP - 0.8,
                         aa_cx + win_w / 2 + 1, aa_cy + win_h / 2 + 1, Z_LID_TOP + 1))

rails = Part.Shape()
corner_len = 10.0
for cx, sx in ((dx0, -1), (dx1, 1)):
    for cy, sy in ((dy0, -1), (dy1, 1)):
        ox = cx + sx * FIT
        oy = cy + sy * FIT
        r1 = box(min(ox, ox + sx * RAIL_T), min(oy, oy - sy * corner_len),
                 Z_LID_BOT - stack - 0.2,
                 max(ox, ox + sx * RAIL_T), max(oy, oy - sy * corner_len), Z_LID_BOT)
        r2 = box(min(ox, ox - sx * corner_len), min(oy, oy + sy * RAIL_T),
                 Z_LID_BOT - stack - 0.2,
                 max(ox, ox - sx * corner_len), max(oy, oy + sy * RAIL_T), Z_LID_BOT)
        rails = r1.fuse(r2) if rails.isNull() else rails.fuse(r1).fuse(r2)

CLIP_W, CLIP_T, CLIP_LIP = 10.0, 1.4, 0.9
for cy, sy in ((dy0, -1), (dy1, 1)):
    oy = cy + sy * FIT
    arm = box(dcx - CLIP_W / 2, min(oy, oy + sy * CLIP_T), Z_LID_BOT - stack - 2.0,
              dcx + CLIP_W / 2, max(oy, oy + sy * CLIP_T), Z_LID_BOT)
    lip = box(dcx - CLIP_W / 2, min(oy, oy - sy * CLIP_LIP), Z_LID_BOT - stack - 1.2,
              dcx + CLIP_W / 2, max(oy, oy - sy * CLIP_LIP), Z_LID_BOT - stack - 0.2)
    rails = rails.fuse(arm).fuse(lip)
lid = lid.fuse(rails).cut(window)

# board-side lid features
lid = lid.cut(cyl(*LED_XY, Z_LID_BOT - 5, Z_LID_TOP + 1, LED_HOLE_D))
lid = lid.cut(cyl(*RESET_XY, Z_LID_BOT - 5, Z_LID_TOP + 1, RESET_HOLE_D))
lid = lid.cut(cyl(*BUTTON_XY, Z_LID_BOT - 5, Z_LID_TOP + 1, BUTTON_D + 2 * FIT))
lid = lid.cut(cyl(*ENCODER_XY, Z_LID_BOT - 5, Z_LID_TOP + 1, ENCODER_HOLE_D))
lid = lid.removeSplitter()
log("lid done")

# ---------------------------------------------------------------- button plunger
FLANGE_D, FLANGE_T, CAP_PROUD = BUTTON_D + 4, 1.5, 1.5
plunger = cyl(*BUTTON_XY, BUTTON_TOP_Z + 0.3, Z_LID_BOT - 0.2, FLANGE_D - 4)  # pusher
plunger = plunger.fuse(cyl(*BUTTON_XY, Z_LID_BOT - 0.2 - FLANGE_T, Z_LID_BOT - 0.2, FLANGE_D))
plunger = plunger.fuse(cyl(*BUTTON_XY, Z_LID_BOT - 0.2, Z_LID_TOP + CAP_PROUD, BUTTON_D))
plunger = plunger.removeSplitter()

# ---------------------------------------------------------------- display dummy (reference only)
disp = box(dx0, dy0, Z_LID_BOT - stack, dx1, dy1, Z_LID_BOT - DISP_GLASS_T)
disp = disp.fuse(box(aa_cx - 30, dy0 + 0.5, Z_LID_BOT - DISP_GLASS_T,
                     aa_cx + 30, dy1 - 0.5, Z_LID_BOT))

# ---------------------------------------------------------------- output
def add(name, shape, color):
    o = doc.addObject("Part::Feature", name)
    o.Shape = shape
    if App.GuiUp:
        o.ViewObject.ShapeColor = color
    return o

o_base = add("Base", base, (0.25, 0.25, 0.28))
o_lid = add("Lid", lid, (0.35, 0.35, 0.4))
o_plunger = add("ButtonPlunger", plunger, (0.8, 0.2, 0.2))
o_disp = add("Display_reference", disp, (0.1, 0.3, 0.6))
doc.recompute()
log("saving")

doc.saveAs(os.path.join(HERE, "FCI-Enclosure.FCStd"))
Import.export([o_base, o_lid, o_plunger], os.path.join(HERE, "FCI-Enclosure.step"))
for o in (o_base, o_lid, o_plunger):
    o.Shape.exportStl(os.path.join(HERE, f"FCI-Enclosure-{o.Name}.stl"))

# interference report against the board model
print(f"Outer size: {OX1 - OX0:.1f} x {OY1 - OY0:.1f} x {Z_LID_TOP - Z_BASE_BOT:.1f} mm")
print("Edge cutouts:", [(n, round(y1 - y0, 1), round(z1 - z0, 1)) for n, y0, y1, z0, z1 in edge_cutouts])
for part_name, part in (("Base", base), ("Lid", lid), ("ButtonPlunger", plunger), ("Display", disp)):
    for label, shp in board_shapes:
        bb = shp.BoundBox
        if bb.XLength > 90:      # skip whole-board compounds
            continue
        if not part.BoundBox.intersect(bb):
            continue
        v = part.common(shp).Volume
        if v > 0.01:
            print(f"INTERFERENCE {part_name} x {label}: {v:.2f} mm^3")
print("done")
