# BioResonator handheld enclosure: audio jack centred, BioResonance Pro logo insert
#
# Board stands upright (connectors on the bottom end), the grip hugs the
# board's side edges and the head flares out for a 2.4" ILI9341 TFT.
# Builds and saves BioResonator-Handheld.FCStd.  STEP/STL files come from
# export_handheld.py, run once the design is final.
#
# Adjusting: open BioResonator-Handheld.FCStd, edit the "Parameters" spreadsheet
# (column B), then run this macro again (Macro > Macros... > Execute, or a
# toolbar button).  It reads the spreadsheet and rebuilds the parts in place.
# To restore a default, clear its cell in column B and run the macro.
# The values below are only the defaults used to create the spreadsheet.
#
# Frame: board centred at the origin, X across (66 mm), Y up (100 mm),
# Z = 0 at the PCB bottom.  Original KiCad -> here:  X = ky - 100.45,
# Y = kx - 145.2.

import os
import math
import FreeCAD as App
import Part
import Import
from FreeCAD import Vector as V, Rotation as R, Placement as P

try:
    HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:                     # FreeCAD's Macro menu may not set __file__
    _ad = App.ActiveDocument
    HERE = (os.path.dirname(_ad.FileName) if _ad is not None and _ad.FileName
            else os.path.expanduser("~/Documents/FCI-SAMD51-Universal-Controller/bioresonator/mechanical"))
App.Console.PrintMessage("Bioresonator handheld: rebuilding...\n")
BOARD_STEP = os.path.join(HERE, "..", "..", "FCI-controller", "mechanical", "enclosure-handheld", "FCI-SAMD51-Universal-Controller.step")   # shared board model
BOARD_PL = P(V(-100.45, -145.2, 0), R(V(0, 0, 1), 90))

# ---------------------------------------------------------------- parameters
WALL, FLOOR, FACE = 2.5, 2.5, 3.25     # front face thickness 3.25 (measured)
FACE_FILLET = 2.0                     # round where the front face meets the sides (0 = sharp)
BACK_FILLET = 1.0                     # round where the back meets the sides (0 = sharp)
LOGO_ON = 0                           # FCI logo on the grip side (0 = none; the logo is now the clear inlay on the front)
LOGO_SIDE = 1                         # +1 right side, -1 left side
LOGO_LEN = 64.0                       # logo length (artwork 86.7 x 14.3, from the FS10 enclosure)
LOGO_Y = 1.25                         # logo centre along the grip
LOGO_Z = 15.25                        # logo centre height (front half: parting line to edge round)
LOGO_EMBOSS = 0.4                     # raised height (negative = engraved)
LOGO_FRONT_ON = 1                     # clear FCI logo inlay in the front face, over the status LED (0 = none)
LOGO_FRONT_X, LOGO_FRONT_Y = 0.0, -13.6    # its centre on the face (15 mm up from -28.6, 2026-10-29)
LOGO_FRONT_LEN = 55.0                 # logo width across the face (75 mm grip less 10 mm each side)
LOGO_FRONT_DEPTH = 1.2                # letters are clear this deep from the outside; the shell colour covers the rest
LOGO_FRONT_MARGIN = 1.5               # clear back layer extends this far past the letters (light spreads in it)
LOGO_MARK_EMBOSS = -0.4               # the ring mark, engraved this deep into the front face to be inked by hand.
# POSITIVE raises it instead; 0 goes back to cutting it through the face as a clear window like the
# text.  The mark is the concentric rings and the centre dot - three rings, the inner two broken at the bottom,
# around a 7 mm disc.  In clear PETG it is a light pipe, not a logo: the pattern only reads when it is lit.
# Inked it reads always, and the rings are 1.04 mm wide, two or three nozzle lines, so they carry ink well.
# The text keeps the clear insert; this only takes the rings out of it.
#
# The sign is a PRINTING decision, not a looks one.  The front shell prints face-down.  Raised, the mark is
# the only thing touching the plate: the shell stands on four thin rings and the whole face bridges 0.4 mm of
# air, which is no way to print the one surface that has to look good.  Engraved, the face lies flat on the
# plate and the mark prints as a clean void in the first layers; ink wipes into a groove and off the surface,
# which by hand is easier than rolling it onto ribs.  Hence the negative default.
# At 0.4 mm deep the groove is two layers at 0.2, so it holds ink without becoming a trench to clean.
LOGO_FRONT_MIN_W = 0.42               # drop logo glyphs whose stroke is thinner than this (0 = keep the lot).
# A 0.4 mm nozzle lays a 0.42 mm line, so anything thinner than one line cannot be printed: the slicer either
# skips it or fills it solid, and the hole it leaves in the face can leave shell ribs too thin to exist.  That
# is what the FCI logo did (18 of its 52 glyphs ran 0.14-0.33 mm).  This artwork is kinder - its 20 glyphs run
# 0.59-1.05 mm with one 3.47 mm block - so at one nozzle line the filter keeps all 20 and only stands guard.
# Raise it if a print shows thin strokes breaking up.  The threshold is in mm of printed stroke, so it
# re-selects itself if LOGO_FRONT_LEN changes.
# snap-in logo insert (separate clear PETG part, pushed in from inside; 1 = snap, 0 = the old two-body inlay)
LOGO_SNAP = 1
LOGO_INS_T = 1.5                      # insert plate thickness (under the letters)
LOGO_SNAP_BEAD = 0.25                 # retaining bead, how far it stands out past the plate edge
LOGO_SNAP_BEAD_H = 0.8                # bead height on the plate's bottom edge (chamfered on its top, the leading edge)
LOGO_SNAP_FIT = 0.05                  # clearance per side in the shell pocket and letter holes (small: the lip still lets the insert pass)
LOGO_SNAP_LIP_FIT = 0.15              # clearance per side in the narrow lip hole (the bead is 0.10 wider than this, so it snaps over)
LOGO_SNAP_LIP_Z = 0.0                 # lip underside above the inside face (lip sits on the inside face: the ledge it makes is the stop)
LOGO_SNAP_LIP_T = 0.6                 # lip thickness (the ledge the bead's underside rests on)
RIM_ON = 1                            # colour rim around the edge of the front face and the back panel (0 = none)
RIM_W = 2.0                           # rim width (kept inside the 2.5 wall so an inner lip stays with the shell)
RIM_FRONT_DEPTH = 2.3                 # front rim depth from the face (past the face round, clear of the side text)
RIM_BACK_DEPTH = 1.5                  # back rim depth from the back panel (past its round)
RIM_BRIDGE_Y = (-41.5, -38.5)         # y band where the back rim has a gap at the grip transition (probed 2026-10-28)
RIM_EAR_R = 8.5                       # radius of the round rim zone around each grip ear (the screw pillar)
RIM_BRIDGE_IN = 1.5                  # how far the back rim bridge runs into the shell (the screw pillar side)
RIM_FIT = 0.0                        # gap between rim and shell on the faces that mate.  0 because the rim is
# printed INTO the shell now, as a second filament in one object, not pressed in afterwards: fused, any gap is
# just a visible line between the two colours.  It was 0.2 while the rim was a separate rigid part - a 2 mm
# PLA ring has to be forced into an exact recess and cracks - so put it back to 0.2 if the rims are ever
# printed on their own again.
NAME_ON = 1                         # product name on the other grip side (0 = none)
NAME_LINE1, NAME_LINE2 = "SAMD51", "Universal Controller"   # text (edit here)
NAME_FONT = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
NAME_LEN = 60.0                       # widest line at most this long
NAME_H = 10.0                         # both lines together at most this tall
NAME_RATIO = 0.55                     # line 2 size relative to line 1
NAME_Y = 1.25                         # centre along the grip
NAME_Z = 15.25                        # centre height
NAME_EMBOSS = 0.4                     # raised height (negative = engraved)
STAMP_ON = 1                          # file name + build date/time on the head side (0 = none)
STAMP_SIDE = -1                       # -1 left side of the head, +1 right
STAMP_Y = 82.0                        # centre along the head
STAMP_Z = 15.25                       # centre height
STAMP_LEN = 52.0                      # at most this long.  Not more: the flat band on the side of the head
# runs Y 56..110, so 54 mm is all there is, and a 70 mm stamp hung its end glyphs over the corner round and
# broke the front shell into 8 loose pieces.
STAMP_LINES = 2                       # 1 = file name and build time on one line, 2 = one line each.
# The stamp carries the file name plus the build time, and 'BioResonator-Handheld  2026-11-03 10:25' is 39
# characters where the FCI case's is 30.  On one line in 52 mm it scaled down to about 2.2 mm tall and its
# glyphs crowded each other close enough that the front shell meshed with 7 self-intersecting pairs - which
# the plate exporter refuses, rightly, and which a 0.4 mm nozzle would have printed as a blob.  Two lines
# give the longest of them 21 characters instead of 39, so the text sets at full height with room between
# the glyphs, and the file name stays legible - which is the whole point of stamping it.
STAMP_H = 7.0                         # both lines together at most this tall (the flat band allows 14.4)
STAMP_EMBOSS = 0.3                    # raised height (negative = engraved)
CHECK_FIT = 0                         # 1 = also check every board part against the shells (slow: about 3 minutes)
CHECK_GEOM = 1                        # 1 = BOP-check the printed solids before they are exported (slow: about a minute)
COLOR_MODE = 2                        # 0 keep my colours, 1 standard scheme, 2 random
FIT = 0.3
# Text scaled to exactly its max_len lands ON its limit, so a strict < fires on floating-point noise:
# the build stamp carries the build time, and '08:06' tripped it where '07:41' did not.  Ignore a touch
# this small - it is a tenth of a nozzle width, far below anything the print can show.
FIT_EPS = 0.01                        # how far text may sit outside its box before it is reported, mm
CORNER_R = 4.0

BOARD_HW, BOARD_HH = 33.0, 50.0       # half width / height of the PCB
EDGE_GAP = 2.0                        # board edge to wall (2.0 clears an 18.5 mm encoder module)
CONN_REACH = 52.65                    # USB/DC/rocker fronts, 2.65 past the board edge
BOARD_END_GAP = 0.2                   # board's connector edge to the inside of the bottom wall:
                                      # the connectors then pass through the wall, flush outside

STANDOFF_H = 6.0                      # printed pillar height: PCB bottom 6 mm above the back floor
# No stick-on holders yet, so the board sits on four printed pillars on the back floor (under the
# board; the knob, LED and display side face the user).  M3 self-tappers go down through the
# board holes into the pillars.  The pillars are independent of the case screws (head bosses, ears).
PCB_PILLAR_D = 7.0                    # pillar diameter on the back floor
PCB_SCREW_L = 6.0                     # M3 screw length under the head (sets the pilot depth)
FACE_INNER_Z = 22.0                   # PCB bottom to front-face underside
SPLIT_Z = 8.0                         # front / back half parting line

# display (MSP2402 2.4" SPI) - landscape, pin header toward the left (J7)
DISP_W, DISP_H = 77.18, 42.72
DISP_PCB_T, DISP_GLASS_T = 1.6, 3.37    # measured: 4.97 total = 1.6 PCB + 3.13 glass + ~0.24 tape
DISP_AA_W, DISP_AA_H = 48.96, 36.72
DISP_AA_OFFSET_X = 4.40               # pixels centre vs module centre, away from header (measured: 4.85 - 0.45)
DISP_AA_OFFSET_Y = 0.0                # pixels centre vs module centre, toward the case top
DISP_GLASS_L = 60.26                  # glass/backlight length (drawing)
DISP_GLASS_FAR = 6.96                 # module edge (far from header) to glass edge (measured; drawing 6.51)
SCREEN_X = 0.0                        # the visible screen is centred on the case
DISP_Y0 = 62.0                        # bottom edge of the display PCB
WINDOW_MARGIN = 1.0
CLIP_TOP_SHIFT = -15.0                # top-edge snap clip moved sideways, clear of the M12 body
# display screw mounts (MSP2401 drawing): M3 self-tappers into four bosses under the display PCB corners
DISP_SCREW_HOLES = [(6.92, 3.00), (6.92, 39.72), (74.18, 3.00), (74.18, 39.72)]   # (u, w): u from the header end, w from the top edge
DISP_SCREW_D, DISP_PILOT_D = 5.4, 2.7 # boss diameter, M3 self-tap pilot
DISP_PILOT_TOP = 23.3                 # absolute z where the pilot ends (the screw tip stops here)
DISP_RIB_T, DISP_RIB_LOW, DISP_RIB_REACH = 1.4, 0.3, 9.0   # ribs from each boss to the nearest wall
# header pin pockets in the face underside (MSP2401/2402 drawing): J2 = 14 pins at
# the header end, J4 = 4 pins at the far end.  Pin stubs stand ~1.2 proud of the
# display PCB front; the pockets give the stubs room if the stack sits lower.
HDR_POCKET_W = 4.0                    # pocket width (across the pin row)
HDR_POCKET_D = 1.5                    # pocket depth into the face
HDR_J2_FROM_END = 2.0                 # J2 pin row from the header-end edge of the module
HDR_J4_FROM_END = 2.17                # J4 pin row from the far-end edge of the module
HDR_PIN_BACK = 8.38                   # header pins behind the display PCB (0 = trimmed flush)
WINDOW_BEVEL = 1.0                    # 45-degree bevel around the window (0 = sharp edge)
# 0.5 mm polycarbonate sheet behind the bezel, held by the display
PC_T = 0.5
PC_W, PC_H = 60.0, 42.5               # cut the sheet to this
PC_FIT = 0.2                          # pocket clearance per side

HEAD_HW = 45.0                        # head interior half width
HEAD_TOP = 114.0                      # head interior top
FLARE_Y0, FLARE_Y1 = 38.0, 52.0       # grip -> head transition

# screws: M3 from the back into pilot holes in the front half
BOSS_D, PILOT_D, CLEAR_D, HEAD_D = 7.0, 2.7, 3.4, 6.2   # 2.7 pilot: 2.5 was tight for M3 self-tappers
GUSSET_ON = 1                         # triangle fins at the base of every screw boss (0/1)
GUSSET_L = 5.0                        # fin length out from the boss, along the floor / face
GUSSET_H = 7.0                        # fin height up the boss (L < H keeps the slope under 45 degrees: no supports)
GUSSET_T = 1.2                        # fin thickness (3 wall loops)
BOSS_INSET = 3.0                      # head boss centre from the inside wall: boss runs 0.5 into the wall
EAR_Y = -40.0                         # grip ears (bulge out of the wall)
EAR_D = 9.0

# board mounting holes (H1..H4) in this frame
HOLES = [(13.05, -43.0), (30.35, 46.9), (-25.55, -32.9), (-27.75, 47.8)]

# front-face features
BUTTON = (25.275, 24.925)             # SW2 12x12, top at Z 10.1
BUTTON_TOP_Z, BUTTON_D = 10.1, 10.0
# EC11 encoder module (cable to J8): mirrors the plunger, same row
ENCODER = (-BUTTON[0], BUTTON[1])
ENCODER_HOLE_D = 8.0
ANTIROT_DX, ANTIROT_DY = 0.0, 7.0     # anti-rotation tab from shaft centre - check your part
ANTIROT_D = 2.2
ENC_BODY = 12.5                        # EC11 body square, behind the face
ENC_BODY_H = 6.5
# KY-040 style module - MEASURE YOURS and enter the numbers in the spreadsheet
ENC_PCB_W = 18.5                       # module PCB across the case (X)
ENC_PCB_L = 26.0                       # module PCB along the case (Y)
ENC_PCB_T = 1.6
ENC_SHAFT_DX = 0.0                     # shaft from PCB centre, across (X)
ENC_SHAFT_DY = -3.5                    # shaft from PCB centre, along (Y); header end is +Y
ENC_PIN_REACH = 8.5                    # right-angle header pins past the PCB edge (+Y)
KNOB_D, KNOB_H = 18.0, 15.0            # encoder knob (reference only, not printed)
KNOB_GAP = 1.5                         # knob skirt above the front face
KNOB_RIBS = 30                         # grip ribs around the knob

# loose modules taped to the back floor of the head, under the display
TAPE_T = 1.0                           # double-sided tape
AMP_L, AMP_W, AMP_H = 47.0, 35.5, 12.4 # TPA3118 PBTL mono board, largest listed size
AMP_X, AMP_Y = 13.0, 72.0              # its centre (clear of the H2 support base)
BAT_L, BAT_W, BAT_H = 24.0, 21.0, 6.0  # BT1: CR2032 holder with leads
BAT_X, BAT_Y = -25.0, 65.0             # its centre

# M12 field connector through the head's top end wall (FS10 plugs in here):
# Mencom MDC-8FR-PG9, front mount, PG9 thread 15.2 mm, 0.75" hex flange outside,
# 5.8 mm jam nut inside.  Hole is split by the parting line.
MDC_ON = 0                             # bioresonator variant: no M12 connector (1 on, 0 off)
RJ_ON = 0                              # bioresonator variant: no RJ12 jack (1 on, 0 off)
MDC_HOLE_D = 15.5                      # PG9 panel hole
MDC_X = 0.0                            # across the case (0 = centred)
MDC_Z_OFFSET = -3.0                    # from the parting line (0 = centred on it); -3 clears the TFT's back SD socket
MDC_NUT_AF = 20.0                      # inside jam nut across flats - check yours
MDC_DEPTH_IN = 20.0                    # connector body depth behind the wall (approx.)

# 3.5 mm audio jack in the same end wall, right of the M12 as held face-up:
# Switchcraft 35PRM3 (docs/datasheets): rear mount, M6x0.75 thread only 3.5 mm
# long, 9.5 mm flange inside, 2.0 mm knurled nut outside.  The wall is thinned
# from the inside around the hole so the nut gets full thread.
AUX_HOLE_D = 6.2                       # M6 thread hole
AUX_X = 0.0                            # across (+ = right of the M12 held face-up); bioresonator: centred where the M12 was
AUX_Z_OFFSET = -3.0                    # from the parting line (bioresonator: same height as the M12 was, MDC_Z_OFFSET)
AUX_PANEL_T = 1.4                      # wall left at the jack (thread 3.5 - nut 2.0 - 0.1)
AUX_SPOT_D = 10.5                      # inside recess for the 9.5 mm flange

# 6P6C (RJ12) jack with wire leads for the ST51 serial link (FCI cable 025859-01
# uses positions 1, 2, 3, 6).  Kobiconn KC-300612 / 623K6.  PANEL-MOUNT STYLE: the jack's
# groove runs all the way round it, so the end wall is thickened by a pad to the width of the
# groove and the slot in it is the width of the jack at the bottom of the groove: the wall
# edges sit in the groove.  The front of the jack stands out of the wall.  Both halves
# have half the slot; the jack is laid in at the parting line.  Edit these rows in the sheet.
RJ_X = -25.0                           # across (- = left of the M12 held face-up)
RJ_Z_OFFSET = -2.38                    # jack centre from the parting line (user 2026-10-23: - = down toward the back half / wire side)
RJ_FACE_W, RJ_FACE_H = 12.5, 11.5      # the nose at the very front (user, 2026-10-23: edge 12 = width 12.5, edge 3 = height 11.5)
RJ_NOSE_LEN = 3.52                      # nose length from the front face: Waycomm 623K drawing, overall depth 13.72 - body depth 10.2
RJ_BODY_W, RJ_BODY_H = 14.86, 14.23      # ridge in front of the groove and the body behind it, the part the halves clamp: Waycomm 623K drawing (width 14.86, height 18.29 total - 4.06 housing tab = 14.23; caliper read 14.12)
RJ_GROOVE_POS = 6.75                   # front face to the NEAR edge of the groove (measured; tune if it was the far edge)
RJ_GROOVE_W = 4.2                      # groove width along the jack (measured)
RJ_GROOVE_FLOOR_W = 12.24              # jack width at the bottom of the groove (measured)
RJ_GROOVE_FLOOR_H = 14.23              # jack height at the groove: the groove is in the two sides only (623K drawing), so this is the body height
RJ_HOUSE_W = 9.0                       # pocket for the wire housing (the block the 6 wires leave from): width (user's size, 2026-10-23)
RJ_HOUSE_H = 4.1                       # pocket depth above the jack body
RJ_HOUSE_LEN = 10.2                    # pocket length: from the wall's inside face back along the jack
RJ_HOUSE_X_OFF = 0.0                   # housing centre sideways from the jack centre
RJ_HOUSE_FLIP = 0                      # 0 = housing and wires on the back-half side, away from the display; 1 = on the display side
RJ_HOUSE_CLEAR = 0.0                   # extra pocket clearance (the pocket size above is already the finished size)
RJ_BACK_LEN = 2.77                     # body behind the groove: the connector's back is at RJ_NOSE_LEN + RJ_HOUSE_LEN = 13.72 from the face (Waycomm 623K overall depth), groove ends 10.95
RJ_FACE_OUT = 0.0                      # how far the jack's front face stands out of the end wall (0 = flush, as the user placed it 2026-10-23; 6.85 = groove sits in the wall)
RJ_FIT = 0.15                          # slot clearance per side
RJ_FIT_Y = 0.1                         # play along the groove, per side (the pad is the groove width minus twice this)
RJ_PAD_MARGIN = 2.5                    # wall pad beyond the slot, each side

# board parts shown in highlight colours
HIGHLIGHT = {"USB-B-TH_USB-109C-B-CU": (0.10, 0.45, 1.00),
             "BarrelJack_GCT_DCJ200-10-A": (1.00, 0.55, 0.00),
             "SW-TH_KCD11-BL": (1.00, 0.10, 0.10),
             "Tactal Switch - SMD": (0.10, 0.85, 0.20)}
OPENING_NAMES = {"USB-B-TH_USB-109C-B-CU": "Opening_USB",
                 "BarrelJack_GCT_DCJ200-10-A": "Opening_DC_Jack",
                 "SW-TH_KCD11-BL": "Opening_Power_Switch"}

# opening = the part's outline within DEPTH of the KiCad board edge (x = 95.2),
# plus CLEARANCE per side.  The power switch uses its whole front face so a
# thumb can reach the rocker, not just the tip that pokes past the edge.
OPEN_CLR_USB, OPEN_CLR_DC, OPEN_CLR_SWITCH = 0.5, 0.3, 0.3    # clearance per side (connectors sit flush)


def edge_parts():                     # (clearance, depth) per connector
    return {"USB-B-TH_USB-109C-B-CU": (OPEN_CLR_USB, 0.0),
            "BarrelJack_GCT_DCJ200-10-A": (OPEN_CLR_DC, 0.0),
            "SW-TH_KCD11-BL": (OPEN_CLR_SWITCH, 1.3)}


EDGE_PARTS = edge_parts()

# spreadsheet rows: name -> description (values come from the defaults above)
PARAMS = [
    ("WALL", "side wall thickness"), ("FLOOR", "back floor thickness"),
    ("FACE", "front face thickness"), ("FIT", "sliding clearance"),
    ("FACE_FILLET", "round on the front face edge (0 = sharp)"),
    ("BACK_FILLET", "round on the back edge (0 = sharp)"),
    ("COLOR_MODE", "colours on rebuild: 0 keep mine, 1 standard, 2 random"),
    ("CHECK_FIT", "1 = check board parts against the shells too (slow, about 3 min); 0 = skip"),
    ("CHECK_GEOM", "1 = BOP-check the printed solids (slow, about 1 min); 0 = skip"),
    ("LOGO_ON", "FCI logo on the grip side (1 on, 0 off)"),
    ("LOGO_SIDE", "logo side: 1 right, -1 left"),
    ("LOGO_LEN", "logo length"), ("LOGO_Y", "logo centre along the grip"),
    ("LOGO_Z", "logo centre height"), ("LOGO_EMBOSS", "logo raised height (negative = engraved)"),
    ("LOGO_FRONT_ON", "clear FCI logo inlay in the front face over the LED (1 on, 0 off)"),
    ("LOGO_FRONT_X", "front logo centre across the face"), ("LOGO_FRONT_Y", "front logo centre along the face"),
    ("LOGO_FRONT_LEN", "front logo length"), ("LOGO_FRONT_DEPTH", "front logo letter depth (clear from outside)"),
    ("LOGO_FRONT_MARGIN", "clear back layer margin around the front logo"),
    ("LOGO_FRONT_MIN_W", "drop logo glyphs thinner than this stroke, mm (0 = keep all)"),
    ("LOGO_MARK_EMBOSS", "ring mark raised this far off the face for inking (0 = clear window instead)"),
    ("LOGO_SNAP", "snap-in logo insert (1) or the old two-body inlay (0)"),
    ("LOGO_INS_T", "snap insert plate thickness"), ("LOGO_SNAP_BEAD", "snap bead outstand"),
    ("LOGO_SNAP_BEAD_H", "snap bead height"), ("LOGO_SNAP_FIT", "snap clearance per side"),
    ("LOGO_SNAP_LIP_FIT", "snap clearance per side in the narrow lip hole"),
    ("LOGO_SNAP_LIP_Z", "snap lip underside above the inside face"), ("LOGO_SNAP_LIP_T", "snap lip thickness"),
    ("RIM_ON", "colour rim round the front face and back panel edges (1 on, 0 off)"),
    ("RIM_FIT", "gap between rim and shell on the mating faces (0 = exact, as modelled before)"),
    ("RIM_W", "rim width"), ("RIM_FRONT_DEPTH", "front rim depth"), ("RIM_BACK_DEPTH", "back rim depth"),
    ("NAME_ON", "product name on the opposite grip side (1 on, 0 off)"),
    ("NAME_LEN", "name: widest line at most this long"), ("NAME_H", "name: both lines at most this tall"),
    ("NAME_RATIO", "name: line 2 size relative to line 1"),
    ("NAME_Y", "name centre along the grip"), ("NAME_Z", "name centre height"),
    ("NAME_EMBOSS", "name raised height (negative = engraved)"),
    ("STAMP_ON", "build stamp: file name + date/time (1 on, 0 off)"),
    ("STAMP_SIDE", "build stamp side of the head: -1 left, 1 right"),
    ("STAMP_Y", "build stamp centre along the head"), ("STAMP_Z", "build stamp centre height"),
    ("STAMP_LEN", "build stamp at most this long"), ("STAMP_H", "build stamp at most this tall"),
    ("STAMP_LINES", "build stamp on 1 line or 2 (2 = file name, then date/time)"),
    ("STAMP_EMBOSS", "build stamp raised height (negative = engraved)"),
    ("CORNER_R", "outside corner radius"), ("EDGE_GAP", "board edge to wall (sides)"),
    ("BOARD_END_GAP", "board connector edge to bottom wall (connectors go through the wall)"),
    ("STANDOFF_H", "printed pillar height: PCB bottom above the back floor"),
    ("PCB_PILLAR_D", "printed board pillar diameter (back floor, under the board)"),
    ("PCB_SCREW_L", "board M3 screw length under the head, from the top (sets the pilot depth)"),
    ("FACE_INNER_Z", "PCB bottom to underside of the front face"),
    ("SPLIT_Z", "front/back parting line above PCB bottom"),
    ("DISP_W", "display module width"), ("DISP_H", "display module height"),
    ("DISP_PCB_T", "display PCB thickness"), ("DISP_GLASS_T", "display glass stack"),
    ("DISP_AA_W", "visible screen width"), ("DISP_AA_H", "visible screen height"),
    ("DISP_AA_OFFSET_X", "screen centre vs module centre, away from header"),
    ("DISP_AA_OFFSET_Y", "screen centre vs module centre, toward case top"),
    ("DISP_GLASS_L", "display glass length (drawing 60.26)"),
    ("DISP_GLASS_FAR", "display board edge (far from header) to glass"),
    ("SCREEN_X", "screen centre across the case (0 = centred)"),
    ("DISP_Y0", "display module bottom edge"), ("WINDOW_MARGIN", "window larger than screen, per side"),
    ("WINDOW_BEVEL", "45-degree bevel around the window (0 = sharp)"),
    ("CLIP_TOP_SHIFT", "display top-edge clip moved sideways (clear of the M12)"),
    ("HDR_POCKET_W", "display header pocket width"), ("HDR_POCKET_D", "display header pocket depth into the face"),
    ("HDR_J2_FROM_END", "J2 (14-pin) row from the module's header-end edge"),
    ("HDR_J4_FROM_END", "J4 (4-pin) row from the module's far-end edge"),
    ("HDR_PIN_BACK", "display header pins behind its PCB (0 = trimmed flush)"),
    ("PC_T", "polycarbonate sheet thickness"), ("PC_W", "polycarbonate sheet width"),
    ("PC_H", "polycarbonate sheet height"), ("PC_FIT", "sheet pocket clearance"),
    ("HEAD_HW", "head inside half-width"), ("HEAD_TOP", "head inside top"),
    ("FLARE_Y0", "grip starts to flare"), ("FLARE_Y1", "flare reaches head width"),
    ("BOSS_D", "screw boss diameter"), ("PILOT_D", "screw pilot hole (front half)"),
    ("CLEAR_D", "screw clearance hole (back half)"), ("HEAD_D", "screw head counterbore"),
    ("GUSSET_ON", "triangle fins at the base of the screw bosses (0/1)"), ("GUSSET_L", "fin length out from the boss"),
    ("GUSSET_H", "fin height up the boss"), ("GUSSET_T", "fin thickness"),
    ("BOSS_INSET", "head boss centre from inside wall"), ("EAR_Y", "grip ear height"),
    ("EAR_D", "grip ear diameter"), ("BUTTON_D", "plunger stem diameter"),
    ("ENCODER_HOLE_D", "encoder bushing hole"), ("ANTIROT_DX", "anti-rotation hole X from shaft"),
    ("ANTIROT_DY", "anti-rotation hole Y from shaft"), ("ANTIROT_D", "anti-rotation hole diameter"),
    ("ENC_PCB_W", "encoder module PCB width (across)"), ("ENC_PCB_L", "encoder module PCB length (along)"),
    ("ENC_SHAFT_DX", "shaft offset from module PCB centre, across"),
    ("ENC_SHAFT_DY", "shaft offset from module PCB centre, along (pins toward +Y)"),
    ("ENC_PIN_REACH", "encoder header pins past the PCB edge"),
    ("KNOB_D", "encoder knob diameter"), ("KNOB_H", "encoder knob height"),
    ("KNOB_GAP", "encoder knob gap above the front face"),
    ("KNOB_RIBS", "number of grip ribs on the knob"),
    ("TAPE_T", "double-sided tape under the loose modules"),
    ("AMP_L", "TPA3118 module size across"), ("AMP_W", "TPA3118 module size along the case"),
    ("AMP_H", "TPA3118 module height incl. caps / terminals"),
    ("AMP_X", "TPA3118 module centre across"), ("AMP_Y", "TPA3118 module centre along"),
    ("BAT_L", "BT1 battery holder size across"), ("BAT_W", "BT1 battery holder size along"),
    ("BAT_H", "BT1 battery holder height"),
    ("BAT_X", "BT1 battery holder centre across"), ("BAT_Y", "BT1 battery holder centre along"),
    ("OPEN_CLR_USB", "USB opening: clearance per side around the socket face"),
    ("OPEN_CLR_DC", "DC jack opening: clearance per side"),
    ("OPEN_CLR_SWITCH", "power switch opening: clearance per side around its face"),
    ("MDC_ON", "M12 connector on (1 on, 0 off; bioresonator variant: 0)"),
    ("RJ_ON", "RJ12 jack on (1 on, 0 off; bioresonator variant: 0)"),
    ("MDC_HOLE_D", "M12 connector (PG9) hole in the head's top end"),
    ("MDC_X", "M12 connector position across (0 = centred)"),
    ("MDC_Z_OFFSET", "M12 connector height from the parting line (0 = on it)"),
    ("MDC_NUT_AF", "M12 connector jam nut across flats (inside)"),
    ("MDC_DEPTH_IN", "M12 connector body depth behind the wall"),
    ("AUX_HOLE_D", "3.5 mm jack bushing hole"),
    ("AUX_X", "3.5 mm jack position across (+ = right held face-up)"),
    ("AUX_Z_OFFSET", "3.5 mm jack height from the parting line (0 = on it)"),
    ("AUX_PANEL_T", "wall thickness left at the 3.5 mm jack (max 1.5 for 35PRM3)"),
    ("AUX_SPOT_D", "inside recess diameter for the jack flange"),
    ("RJ_X", "RJ12 jack position across (- = left held face-up)"),
    ("RJ_Z_OFFSET", "RJ12 jack centre from the parting line"),
    ("RJ_FACE_W", "RJ12 nose width (very front)"), ("RJ_FACE_H", "RJ12 nose height"),
    ("RJ_NOSE_LEN", "RJ12 nose length from the front face (guess)"),
    ("RJ_BODY_W", "RJ12 ridge/body width (14.7 measured)"), ("RJ_BODY_H", "RJ12 ridge/body height"),
    ("RJ_GROOVE_POS", "RJ12 front face to the near edge of the groove (6.75 measured)"),
    ("RJ_GROOVE_W", "RJ12 groove width along the jack (4.2 measured)"),
    ("RJ_GROOVE_FLOOR_W", "RJ12 width at the bottom of the groove (12.24 measured)"),
    ("RJ_GROOVE_FLOOR_H", "RJ12 height at the bottom of the groove (guess: measure)"),
    ("RJ_HOUSE_W", "RJ12 wire housing width"), ("RJ_HOUSE_H", "RJ12 wire housing stands out past the body"),
    ("RJ_HOUSE_LEN", "RJ12 wire housing length, wall inside face to connector back"), ("RJ_HOUSE_X_OFF", "RJ12 wire housing sideways offset"),
    ("RJ_HOUSE_FLIP", "RJ12 wire housing side: 0 away from the display, 1 toward it"), ("RJ_HOUSE_CLEAR", "RJ12 housing pocket clearance"),
    ("RJ_BACK_LEN", "RJ12 housing length behind the groove (guess)"),
    ("RJ_FACE_OUT", "RJ12 front face stands out of the wall (0 = flush, collar inside; 6.85 = wall pad in the groove)"),
    ("RJ_FIT", "RJ12 slot clearance per side"),
    ("RJ_FIT_Y", "RJ12 play along the groove per side"),
    ("RJ_PAD_MARGIN", "RJ12 wall pad beyond the slot, each side"),
]

# ---------------------------------------------------------------- document
OUT_FCSTD = os.path.join(HERE, "BioResonator-Handheld.FCStd")
doc = App.ActiveDocument
if doc is None or doc.getObject("Back_Shell") is None:
    doc = App.openDocument(OUT_FCSTD) if os.path.exists(OUT_FCSTD) else App.newDocument("BioResonator_Handheld")

board_obj = doc.getObject("Board_Solid")
tree = [o for o in doc.RootObjects if o.TypeId == "App::Part"]
if board_obj is None and not tree:
    if App.GuiUp:
        import ImportGui              # keeps the STEP colours
        ImportGui.insert(BOARD_STEP, doc.Name)
    else:
        Import.insert(BOARD_STEP, doc.Name)
    tree = [o for o in doc.RootObjects if o.TypeId == "App::Part"]

sheet = doc.getObject("Parameters")
if sheet is None:
    sheet = doc.addObject("Spreadsheet::Sheet", "Parameters")
    sheet.set("A1", "Parameter"); sheet.set("B1", "Value (mm)"); sheet.set("C1", "What it sets")
    sheet.setStyle("A1:C1", "bold")
    sheet.setColumnWidth("A", 160); sheet.setColumnWidth("C", 320)
sheet.recompute()                     # pick up cells edited since the last recompute
g = globals()
rows = {}
for r in range(2, 400):
    name = sheet.getContents(f"A{r}").lstrip("'")   # text cells come back as 'NAME
    if not name:
        continue
    if name in rows:                 # duplicate row from an older script: drop it
        for col in "ABC":
            sheet.clear(f"{col}{r}")
    else:
        rows[name] = r
OBSOLETE = ("PCB_SKIP_HOLE",
            "STANDOFF_HOLE_D", "SO_BASE_W", "SO_POCKET_DEPTH", "SO_POCKET_FIT",
            "AUX_NUT_AF", "AUX_BODY_W", "AUX_BODY_H", "AUX_DEPTH_IN",
            "KEY_X", "KEY_Z_OFFSET", "KEY_CUT_W", "KEY_CUT_H", "KEY_PANEL_T", "KEY_DEPTH",
            "RJ_DEPTH", "RJ_CRADLE_T")
for name in OBSOLETE:                 # rows from an older version of this script
    if name in rows:
        r = rows.pop(name)
        for col in "ABC":
            sheet.clear(f"{col}{r}")
CHANGED = {"RIM_FIT": ((0.2,), 0.0),   # rim printed into the shell, 2026-11-03
           "LOGO_ON": ((1.0,), 0.0), "LOGO_FRONT_LEN": ((40.0, 64.0, 75.0), 55.0),   # side logo moved to the clear front inlay, 2026-10-23; BioResonance Pro logo, 2026-10-29
           "LOGO_FRONT_Y": ((0.0, -34.65, -26.85, -28.6), -13.6), "LOGO_SNAP_BEAD": ((0.5,), 0.25), "LOGO_SNAP_LIP_Z": ((0.6,), 0.0),   # proper lip, 2026-10-29
           "LOGO_SNAP_FIT": ((0.15, 0.0), 0.05),                             # small letter clearance, 2026-10-29
           "RJ_HOUSE_W": ((8.0, 8.83), 9.0), "RJ_HOUSE_H": ((3.0, 4.2), 4.1), "RJ_HOUSE_LEN": ((9.0,), 10.2),
           "RJ_HOUSE_CLEAR": ((0.8,), 0.0), "RJ_BACK_LEN": ((5.5, 1.75), 2.77),
           "RJ_FACE_W": ((12.4, 13.0), 12.5), "RJ_FACE_H": ((11.6, 10.6), 11.5), "RJ_BODY_W": ((14.6, 14.7, 14.8), 14.86),
           # Waycomm 623K drawing + user, 2026-10-23
           "RJ_BODY_H": ((12.0, 14.6), 14.23), "RJ_GROOVE_FLOOR_H": ((11.4,), 14.23), "RJ_NOSE_LEN": ((3.0,), 3.52), "RJ_Z_OFFSET": ((0.0,), -2.38),
           "PCB_SCREW_L": ((8.0,), 6.0), "PILOT_D": ((2.5,), 2.7), "BOSS_INSET": ((3.5,), 3.0),   # earlier defaults -> new
           # the user's measurements and decisions from 2026-10-06/07, still holding old defaults
           "DISP_GLASS_T": ((2.7,), 3.37), "DISP_AA_OFFSET_X": ((4.85,), 4.40),
           "AMP_L": ((46.0,), 47.0), "AMP_W": ((35.0,), 35.5), "AMP_Y": ((70.0,), 72.0),
           "STAMP_LEN": ((70.0,), 52.0),          # 70 hung off the flat band, 2026-11-03
           "LOGO_MARK_EMBOSS": ((0.4,), -0.4),    # engraved: the face has to print flat, 2026-11-03
           "STAMP_H": ((3.0,), 7.0),              # the stamp is two lines now, 2026-11-03
           "MDC_Z_OFFSET": ((0.0,), -3.0), "AUX_X": ((25.0,), 0.0), "AUX_Z_OFFSET": ((0.0,), -3.0), "OPEN_CLR_DC": ((0.75,), 0.3), "OPEN_CLR_SWITCH": ((0.5,), 0.3)}
for name, (olds, new) in CHANGED.items():   # only rows still holding an old default
    if name in rows:
        try:
            if any(abs(float(sheet.getContents(f"B{rows[name]}")) - old) < 1e-6 for old in olds):
                sheet.set(f"B{rows[name]}", str(new))
        except ValueError:
            pass
sheet.recompute()
next_row = max(rows.values(), default=1) + 1
for name, desc in PARAMS:
    if name in rows and sheet.getContents(f"B{rows[name]}").strip():   # read the user's value
        r = rows[name]
        v = sheet.get(f"B{r}")
        g[name] = float(getattr(v, "Value", v))
    elif name in rows:               # cell cleared: put the default back
        sheet.set(f"B{rows[name]}", str(g[name]))
    else:                            # new row with the default
        r = next_row; next_row += 1
        sheet.set(f"A{r}", name); sheet.set(f"B{r}", str(g[name])); sheet.set(f"C{r}", desc)
doc.recompute()

# derived values
RJ_PAD_T = RJ_GROOVE_W - 2 * RJ_FIT_Y                      # tongue / pad thickness: fills the groove
RJ_T_G0 = RJ_GROOVE_POS + RJ_FIT_Y                         # tongue front, measured back from the jack's front face
RJ_T_G1 = RJ_GROOVE_POS + RJ_GROOVE_W - RJ_FIT_Y           # tongue back
RJ_PAD_MODE = (RJ_FACE_OUT + WALL) > RJ_T_G0               # the wall itself reaches the groove: a pad in the wall is enough
RJ_SLOT_W = (RJ_GROOVE_FLOOR_W if RJ_PAD_MODE else RJ_FACE_W) + 2 * RJ_FIT   # slot through the wall
RJ_SLOT_H = (RJ_GROOVE_FLOOR_H if RJ_PAD_MODE else RJ_FACE_H) + 2 * RJ_FIT
EDGE_PARTS = edge_parts()             # with the spreadsheet's clearances
HEAD_BOSSES = [(sx * (HEAD_HW - BOSS_INSET), y) for y in (FLARE_Y1 + 4.0, HEAD_TOP - BOSS_INSET)
               for sx in (-1, 1)]
# ears sit outside the wall but never reach the PCB edge (+0.5 mm)
ear_x = max(BOARD_HW + EDGE_GAP + 3.5, BOARD_HW + 0.5 + EAR_D / 2)
EAR_BOSSES = [(sx * ear_x, EAR_Y) for sx in (-1, 1)]
ENCODER = (-BUTTON[0], BUTTON[1])
ANTIROT_OFFSET = (ANTIROT_DX, ANTIROT_DY)
Z_IN_BOT = -STANDOFF_H
Z_OUT_BOT = Z_IN_BOT - FLOOR
Z_IN_TOP = FACE_INNER_Z
Z_OUT_TOP = Z_IN_TOP + FACE


def box(x0, y0, z0, x1, y1, z1):
    x0, x1 = sorted((x0, x1)); y0, y1 = sorted((y0, y1)); z0, z1 = sorted((z0, z1))
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(x, y, z0, z1, d):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, y, z0))


def ycyl(x, z, y0, y1, d):
    """Cylinder along Y (through the head's top end wall)."""
    return Part.makeCylinder(d / 2, y1 - y0, V(x, y0, z), V(0, 1, 0))


def yhex(x, z, af, y0, y1):
    """Hex prism along Y, af = across flats."""
    import math
    rc = af / math.sqrt(3)
    pts = [V(x + rc * math.cos(math.radians(a)), y0, z + rc * math.sin(math.radians(a)))
           for a in range(0, 360, 60)]
    return Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(V(0, y1 - y0, 0))


def prism(face, z0, z1):
    f = face.copy(); f.translate(V(0, 0, z0))
    return f.extrude(V(0, 0, z1 - z0))


# ---------------------------------------------------------------- outline
gx = BOARD_HW + EDGE_GAP
gy0 = -(BOARD_HH + BOARD_END_GAP)
pts = [(-gx, gy0), (gx, gy0), (gx, FLARE_Y0), (HEAD_HW, FLARE_Y1), (HEAD_HW, HEAD_TOP),
       (-HEAD_HW, HEAD_TOP), (-HEAD_HW, FLARE_Y1), (-gx, FLARE_Y0), (-gx, gy0)]
inner_face = Part.Face(Part.makePolygon([V(x, y, 0) for x, y in pts]))
r_in = CORNER_R - WALL
inner_face = inner_face.makeOffset2D(-r_in, join=0).makeOffset2D(r_in, join=0)
outer_face = inner_face.makeOffset2D(WALL, join=0)

# ---------------------------------------------------------------- board
def flatten(top):
    """One compound of every component, in place, with per-face colours."""
    shapes, mats = [], ([] if App.GuiUp else None)
    for o in top.OutListRecursive:
        if o.TypeId != "Part::Feature" or o.Shape.isNull():
            continue
        sh = o.Shape.copy()
        sh.Placement = o.getGlobalPlacement()
        shapes.append(sh)
        if mats is None:
            continue
        try:                          # colours are a nicety; never fail the build over them
            nf = len(sh.Faces)
            parent = o.getParentGeoFeatureGroup()
            hl = [c for pre, c in HIGHLIGHT.items() if parent is not None and parent.Label.startswith(pre)]
            if hl:
                mats += [App.Material(DiffuseColor=hl[0])] * nf
            else:
                ma = list(o.ViewObject.ShapeAppearance)
                mats += ma if len(ma) == nf else [ma[0]] * nf
        except Exception as e:
            App.Console.PrintWarning(f"board colours skipped: {e}\n")
            mats = None
    return Part.makeCompound(shapes), (mats or [])


def measure_openings():
    """Edge-connector openings, measured from the board STEP in a hidden scratch
    document so the result never depends on the state of this file."""
    tmp = App.newDocument("zz_fci_openings", hidden=True)
    try:
        Import.insert(BOARD_STEP, tmp.Name)
        found = []
        for prefix, (clr, depth) in EDGE_PARTS.items():
            for o in tmp.Objects:
                if o.TypeId != "App::Part" or not o.Label.startswith(prefix):
                    continue
                osh = Part.getShape(o)
                if not osh.BoundBox.XMin < 95.2 < osh.BoundBox.XMax:   # the placed instance
                    continue
                p = [q for q in osh.tessellate(0.1)[0] if q.x < 95.0 + depth]
                y0, y1 = min(q.y for q in p) - clr, max(q.y for q in p) + clr
                z0, z1 = min(q.z for q in p) - clr, max(q.z for q in p) + clr
                c = Part.makeBox(20, y1 - y0, z1 - z0, V(75, y0, z0))
                found.append((prefix, c.transformGeometry(BOARD_PL.toMatrix())))
                break
        return found
    finally:
        App.closeDocument(tmp.Name)
        App.setActiveDocument(doc.Name)


if tree:
    # first run after an import: replace the component tree with one Board solid
    board_top = tree[0]
    board_top.Placement = BOARD_PL
    doc.recompute()
    board_shape, board_mats = flatten(board_top)
    names = [o.Name for o in board_top.OutListRecursive] + [board_top.Name]
    for n in reversed(names):         # removing a container can take its children with it
        if doc.getObject(n) is not None:
            try:
                doc.removeObject(n)
            except Exception:
                pass
    board_obj = doc.getObject("Board_Solid") or doc.addObject("Part::Feature", "Board_Solid")
    board_obj.Label = "Board"
    board_obj.Shape = board_shape
    if App.GuiUp and board_mats:
        try:
            board_obj.ViewObject.ShapeAppearance = board_mats
        except Exception as e:
            App.Console.PrintWarning(f"board colours skipped: {e}\n")
    doc.recompute()

# openings: reuse the stored ones, measure again if any are missing or their
# (clearance, depth) setting has changed
def _spec(pre):
    return repr(EDGE_PARTS[pre])


def _stored(pre):
    oo = doc.getObject(OPENING_NAMES[pre])
    ok = oo is not None and not oo.Shape.isNull() and getattr(oo, "Spec", "") == _spec(pre)
    return oo.Shape if ok else None


cutters = [(pre, _stored(pre)) for pre in OPENING_NAMES if _stored(pre) is not None]
if len(cutters) < len(OPENING_NAMES):
    cutters = measure_openings()
    grp = doc.getObject("Openings") or doc.addObject("App::DocumentObjectGroup", "Openings")
    for prefix, c in cutters:
        oo = doc.getObject(OPENING_NAMES[prefix]) or doc.addObject("Part::Feature", OPENING_NAMES[prefix])
        oo.Shape = c
        if "Spec" not in oo.PropertiesList:
            oo.addProperty("App::PropertyString", "Spec", "Opening", "clearance, depth used to measure it")
        oo.Spec = _spec(prefix)
        grp.addObject(oo)
        if App.GuiUp:
            oo.Visibility = False
    doc.recompute()
if len(cutters) < len(OPENING_NAMES):
    msg = (f"WARNING: only {len(cutters)} of {len(OPENING_NAMES)} connector openings found - "
           "the case will be missing holes\n")
    print(msg, end="")
    App.Console.PrintError(msg)
board_shape = board_obj.Shape

# ---------------------------------------------------------------- shell
def round_edges_at(solid, z, r):
    """Fillet the outer edges lying in the plane z (front face or back)."""
    edges = [e for e in solid.Edges
             if e.BoundBox.ZLength < 1e-6 and abs(e.BoundBox.ZMax - z) < 1e-6]
    return solid.makeFillet(r, edges)


def rounded_outer(with_ears):
    o = prism(outer_face, Z_OUT_BOT, Z_OUT_TOP)
    if with_ears:
        for x, y in EAR_BOSSES:
            o = o.fuse(cyl(x, y, Z_OUT_BOT, Z_OUT_TOP, EAR_D))
        o = o.removeSplitter()
    if BACK_FILLET > 0:              # never round through the floor or wall
        o = round_edges_at(o, Z_OUT_BOT, min(BACK_FILLET, FLOOR - 0.3, WALL - 0.3))
    if FACE_FILLET > 0:              # never round through the face or wall
        o = round_edges_at(o, Z_OUT_TOP, min(FACE_FILLET, FACE - 0.3, WALL - 0.3))
    return o


def rounded_ear(x, y):
    """An ear cylinder with its own top / bottom rounds (used by the fallback)."""
    c = cyl(x, y, Z_OUT_BOT, Z_OUT_TOP, EAR_D)
    for z, r in ((Z_OUT_BOT, min(BACK_FILLET, FLOOR - 0.3, WALL - 0.3)),
                 (Z_OUT_TOP, min(FACE_FILLET, FACE - 0.3, WALL - 0.3))):
        if r > 0:
            c = round_edges_at(c, z, r)
    return c


# The outline is rounded first and each ear is rounded on its own, then fused.  Rounding the outline
# and the ears together makes toroid blends at the ear/wall corner whose curves fail a geometry check
# (BOPAlgo_InvalidCurveOnSurface) even though the solid looks fine.
outer = rounded_outer(with_ears=False)
for x, y in EAR_BOSSES:
    outer = outer.fuse(rounded_ear(x, y))
outer = outer.removeSplitter()
shell = outer.cut(prism(inner_face, Z_IN_BOT, Z_IN_TOP))
for x, y in EAR_BOSSES:                # inner half of each ear is the screw boss
    shell = shell.fuse(cyl(x, y, Z_IN_BOT, Z_IN_TOP, EAR_D))   # floor below is already solid
for x, y in HEAD_BOSSES:
    shell = shell.fuse(cyl(x, y, Z_OUT_BOT, Z_OUT_TOP, BOSS_D))
for name, c in cutters:
    shell = shell.cut(c)
# M12 field connector hole, split by the parting line
mdc_z = SPLIT_Z + MDC_Z_OFFSET
y_wall_in, y_wall_out = HEAD_TOP, HEAD_TOP + WALL
if MDC_ON:
    shell = shell.cut(ycyl(MDC_X, mdc_z, y_wall_in - 1, y_wall_out + 1, MDC_HOLE_D))
# 3.5 mm audio jack hole, also split by the parting line
aux_z = SPLIT_Z + AUX_Z_OFFSET
shell = shell.cut(ycyl(AUX_X, aux_z, y_wall_in - 1, y_wall_out + 1, AUX_HOLE_D))
# RJ12 jack.  The jack's groove runs all the way round it and the case goes into the groove.
#  - RJ_FACE_OUT 0 (flush): the groove is inside the case, so a collar (below) stands off the wall with a tongue in the groove;
#    the wall slot is just the size of the nose.
#  - RJ_FACE_OUT about 6.85: the groove is in the wall, so a pad thickens the wall to the groove width and the slot is the
#    jack's size at the bottom of the groove.
# Both halves hold half of it; the jack is laid in at the parting line.
rj_z = SPLIT_Z + RJ_Z_OFFSET
rj_hs = +1 if RJ_HOUSE_FLIP else -1       # side the wire housing and contacts are on (-1 = back half, away from the display)
rj_nz = rj_z - rj_hs * (RJ_BODY_H - RJ_FACE_H) / 2    # the nose sits flush with the latch side of the body, not centred on it (623K drawing)
y_face = y_wall_out + RJ_FACE_OUT
pad_w, pad_h = RJ_GROOVE_FLOOR_W + 2 * RJ_FIT + 2 * RJ_PAD_MARGIN, RJ_GROOVE_FLOOR_H + 2 * RJ_FIT + 2 * RJ_PAD_MARGIN
if RJ_ON and RJ_PAD_MODE:
    y_slab_hi, y_slab_lo = min(y_face - RJ_T_G0, y_wall_out), y_face - RJ_T_G1
    shell = shell.fuse(box(RJ_X - pad_w / 2, y_slab_lo, rj_z - pad_h / 2, RJ_X + pad_w / 2, y_wall_in + 0.01, rj_z + pad_h / 2))
    y_slot_lo = y_slab_lo - 1
else:
    y_slot_lo = y_wall_in - 1
_slot_z = rj_z if RJ_PAD_MODE else rj_nz
if RJ_ON:
    shell = shell.cut(box(RJ_X - RJ_SLOT_W / 2, y_slot_lo, _slot_z - RJ_SLOT_H / 2,
                          RJ_X + RJ_SLOT_W / 2, y_wall_out + 1, _slot_z + RJ_SLOT_H / 2))
aux_seat = y_wall_in + max(0.0, WALL - AUX_PANEL_T)        # where the flange sits
if aux_seat > y_wall_in:
    shell = shell.cut(ycyl(AUX_X, aux_z, y_wall_in - 1, aux_seat, AUX_SPOT_D))

back = shell.common(box(-200, -200, Z_OUT_BOT - 1, 200, 200, SPLIT_Z))
front = shell.common(box(-200, -200, SPLIT_Z, 200, 200, Z_OUT_TOP + 1))

# triangle fins at the base of each screw boss: the back half's bosses stand on the floor, the front half's hang from the face.
# They run out along the axes into the cavity (never through a wall), so a boss can't snap off at its neck.
n_fins = 0
fins_todo = []                                           # fused later, once the amplifier, battery and display are known
if GUSSET_ON:
    cav_in = prism(inner_face, Z_IN_BOT, Z_IN_TOP)
    for x, y in HEAD_BOSSES + EAR_BOSSES:
        r0, r1 = BOSS_D / 2 - 0.3, BOSS_D / 2 + GUSSET_L
        for ang in (0, 90, 180, 270):
            u = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), 0)
            if not (cav_in.isInside(V(x, y, 0) + u * (r1 + 0.6), 1e-3, True) and cav_in.isInside(V(x, y, 0) + u * (r1 + 0.6) + V(-u.y, u.x, 0) * GUSSET_T, 1e-3, True)
                    and cav_in.isInside(V(x, y, 0) + u * (r1 + 0.6) - V(-u.y, u.x, 0) * GUSSET_T, 1e-3, True)):
                continue                                    # this way is the wall
            w = V(-u.y, u.x, 0)
            for z0, dz, half in ((Z_IN_BOT - 0.3, +1, "back"), (Z_IN_TOP + 0.3, -1, "front")):
                base = V(x, y, z0)
                pts = [base + u * r0, base + u * r1, base + u * r0 + V(0, 0, dz * (GUSSET_H + 0.3))]
                fin = Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(w * GUSSET_T)
                fin.translate(w * (-GUSSET_T / 2))
                fin = fin.common(cav_in)
                fins_todo.append((half, fin))

# screws: clearance + counterbore in the back, pilot in the front
for x, y in HEAD_BOSSES + EAR_BOSSES:
    back = back.cut(cyl(x, y, Z_OUT_BOT - 1, SPLIT_Z + 1, CLEAR_D))
    back = back.cut(cyl(x, y, Z_OUT_BOT - 1, Z_OUT_BOT + 3.0, HEAD_D))
    front = front.cut(cyl(x, y, SPLIT_Z - 1, Z_IN_TOP - 1.0, PILOT_D))

# board pillars: printed on the back floor under the four board holes, 6 mm (STANDOFF_H) tall, with
# a pilot hole for an M3 self-tapper driven down through the board from its top side.  The hole is
# PILOT_D, the same as the case screws.
PCB_TOP_Z = max((x for x in board_shape.Solids if abs(x.BoundBox.ZMin) < 0.05),
                key=lambda x: x.BoundBox.XLength * x.BoundBox.YLength).BoundBox.ZMax   # main board's top
pilot_depth = min(PCB_SCREW_L - PCB_TOP_Z + 1.0, STANDOFF_H + FLOOR - 0.8)   # 1 mm spare below the tip
cavity = prism(inner_face, Z_IN_BOT - 1, 0.0)
pillar_ref = Part.Shape()                              # the pillars as their own reference object
for i, (x, y) in enumerate(HOLES):
    below = board_shape.common(cyl(x, y, Z_IN_BOT, -0.02, PCB_PILLAR_D + 6.0))    # pins under the board
    d_pl = PCB_PILLAR_D
    if below.Volume > 0.001:
        gap = Part.makeLine(V(x, y, Z_IN_BOT), V(x, y, 0)).distToShape(below)[0]
        d_pl = max(5.4, min(PCB_PILLAR_D, 2 * (gap - 0.1)))
        if d_pl < PCB_PILLAR_D:
            App.Console.PrintMessage(f"board pillar at H{i + 1} narrowed to {d_pl:.1f} mm to clear a pin\n")
    pl = cyl(x, y, Z_IN_BOT - 0.5, 0.0, d_pl)
    if pl.cut(cavity).Volume > 0.01:
        msg = f"WARNING: board pillar at H{i + 1} runs into the wall - check PCB_PILLAR_D\n"
        print(msg, end=""); App.Console.PrintWarning(msg)
    back = back.fuse(pl.common(cavity))
    back = back.cut(cyl(x, y, -pilot_depth, 0.5, PILOT_D))
    one_ref = cyl(x, y, Z_IN_BOT, 0.0, d_pl).cut(cyl(x, y, -pilot_depth, 0.5, PILOT_D))
    pillar_ref = one_ref if pillar_ref.isNull() else pillar_ref.fuse(one_ref)
if PCB_SCREW_L - PCB_TOP_Z < 3.0:
    msg = f"WARNING: PCB_SCREW_L {PCB_SCREW_L} leaves under 3 mm of thread in the pillar\n"
    print(msg, end=""); App.Console.PrintWarning(msg)

# locating lip on the front half
LIP_T, LIP_H = 1.2, 3.0
lip_o = inner_face.makeOffset2D(-FIT, join=0)
lip_i = inner_face.makeOffset2D(-FIT - LIP_T, join=0)
lip = prism(lip_o, SPLIT_Z - LIP_H, SPLIT_Z + 0.01).cut(prism(lip_i, SPLIT_Z - LIP_H - 1, SPLIT_Z + 1))
# the lip sits FIT inside the wall, so tie it to the wall with a stepped 45-degree
# ledge (prints without support with the front half face-down)
ledge_w = FIT + LIP_T
for k in range(3):
    w = ledge_w * (k + 1) / 3          # widest at the face end, narrowing to the split: each step is supported by the one below it
    z0 = SPLIT_Z + k * ledge_w / 3
    lip = lip.fuse(prism(inner_face, z0, z0 + ledge_w / 3 + 0.01)
                   .cut(prism(inner_face.makeOffset2D(-w, join=0), z0 - 1, z0 + ledge_w)))
z_notch = SPLIT_Z + ledge_w + 1
for x, y in HEAD_BOSSES:               # clear lip AND ledge, or the boss corner seals into a void
    lip = lip.cut(cyl(x, y, SPLIT_Z - LIP_H - 1, z_notch, BOSS_D + 2))
for x, y in EAR_BOSSES:               # the ears bulge ~1 mm inside the wall
    lip = lip.cut(cyl(x, y, SPLIT_Z - LIP_H - 1, SPLIT_Z, EAR_D + 2 * FIT))
for name, c in cutters:
    bb = c.BoundBox
    lip = lip.cut(box(bb.XMin - 1, bb.YMin, SPLIT_Z - LIP_H - 1, bb.XMax + 1, bb.YMax + 6, z_notch))
# clear the lip where the connector's jam nut sits on the wall
if MDC_ON:
    lip = lip.cut(ycyl(MDC_X, mdc_z, y_wall_in - 8, y_wall_in + 1, MDC_NUT_AF * 2 / 3 ** 0.5 + 2))
lip = lip.cut(ycyl(AUX_X, aux_z, y_wall_in - 8, y_wall_in + 1, AUX_SPOT_D + 2))
rj_clear_w = max(pad_w, RJ_BODY_W + 2 * RJ_FIT + 2 * 1.6) / 2 + 1
rj_clear_h = max(pad_h, RJ_BODY_H + 2 * RJ_FIT + 2 * 1.6) / 2 + 1
rj_clear_d = (y_face - RJ_T_G1 - 1.0) if not RJ_PAD_MODE else (y_wall_in - 8)
if not RJ_PAD_MODE:                                    # flush mount: the lip is cut back exactly to the collar's outline, no gap left between them
    rj_clear_w = RJ_BODY_W / 2 + RJ_FIT + 1.6
    rj_clear_d = max(y_face - RJ_T_G1, DISP_Y0 + DISP_H + FIT + 1.6 + 1.0)
if RJ_ON:
    lip = lip.cut(box(RJ_X - rj_clear_w, rj_clear_d if not RJ_PAD_MODE else min(rj_clear_d, y_wall_in - 8), rj_z - rj_clear_h, RJ_X + rj_clear_w, y_wall_in + 1, rj_z + rj_clear_h))
front = front.fuse(lip)

# wire housing envelope: the housing stands out on the contact side (opposite the latch); that side faces the back half, away from the display
rj_hs = +1 if RJ_HOUSE_FLIP else -1
_hz = rj_z + rj_hs * (RJ_BODY_H / 2 + RJ_HOUSE_H + RJ_HOUSE_CLEAR)
RJ_HOUSE_T0 = RJ_NOSE_LEN                                   # the housing starts behind the nose (623K drawing: 3.52 from the front face, 10.2 long)
rj_house = box(RJ_X + RJ_HOUSE_X_OFF - RJ_HOUSE_W / 2 - RJ_HOUSE_CLEAR, y_face - RJ_HOUSE_T0 - RJ_HOUSE_LEN - RJ_HOUSE_CLEAR, min(_hz, rj_z),
               RJ_X + RJ_HOUSE_X_OFF + RJ_HOUSE_W / 2 + RJ_HOUSE_CLEAR, y_face - RJ_HOUSE_T0, max(_hz, rj_z))
# RJ12 collar (used when the groove is inside the case): a block in each half, from the end wall back to the groove,
# with the jack's own profile cut out of it: nose through the front plate, ridge pocket, then the tongue that sits in the groove.
def yt(t):
    return y_face - t                                       # y of a point t mm back from the jack's front face


rj_collar_note = "wall pad in the groove"
if RJ_ON and not RJ_PAD_MODE:
    t_pl = RJ_NOSE_LEN - RJ_FIT_Y                            # back of the front plate: stops just short of the ridge's front shoulder
    cw = RJ_BODY_W / 2 + RJ_FIT + 1.6
    nose_open = box(RJ_X - RJ_FACE_W / 2 - RJ_FIT, yt(t_pl), rj_nz - RJ_FACE_H / 2 - RJ_FIT,
                    RJ_X + RJ_FACE_W / 2 + RJ_FIT, y_wall_in + 1, rj_nz + RJ_FACE_H / 2 + RJ_FIT)
    ridge_pocket = box(RJ_X - RJ_BODY_W / 2 - RJ_FIT, yt(RJ_T_G0), rj_z - RJ_BODY_H / 2 - RJ_FIT,
                       RJ_X + RJ_BODY_W / 2 + RJ_FIT, yt(t_pl), rj_z + RJ_BODY_H / 2 + RJ_FIT)
    tongue_open = box(RJ_X - RJ_GROOVE_FLOOR_W / 2 - RJ_FIT, yt(RJ_T_G1) - 1, rj_z - RJ_GROOVE_FLOOR_H / 2 - RJ_FIT,
                      RJ_X + RJ_GROOVE_FLOOR_W / 2 + RJ_FIT, yt(RJ_T_G0), rj_z + RJ_GROOVE_FLOOR_H / 2 + RJ_FIT)
    ch_lo = rj_z - (RJ_BODY_H / 2 + RJ_FIT + 1.6)
    ch_hi = rj_z + (RJ_BODY_H / 2 + RJ_FIT + 1.6)
    y_front_cr = DISP_Y0 + DISP_H + FIT + 1.6 + 1.0         # the front half stays clear of the display and its rails
    y_col_lo = yt(RJ_T_G1)
    cr_back = box(RJ_X - cw, y_col_lo, Z_IN_BOT - 0.01, RJ_X + cw, y_wall_in + 0.01, SPLIT_Z)
    back = back.fuse(cr_back.cut(nose_open).cut(ridge_pocket).cut(tongue_open))
    y_col_lo_front = max(y_col_lo, y_front_cr)
    if y_col_lo_front < y_wall_in - 2.0:
        cr_front = box(RJ_X - cw, y_col_lo_front, SPLIT_Z, RJ_X + cw, y_wall_in + 0.01, Z_IN_TOP + 0.01)
        front = front.fuse(cr_front.cut(nose_open).cut(ridge_pocket).cut(tongue_open))
    held = (yt(RJ_T_G0) - max(y_col_lo_front, y_col_lo)) / RJ_PAD_T if y_col_lo_front < yt(RJ_T_G0) else 0.0
    rj_collar_note = (f"collar inside the case, tongue {RJ_PAD_T:.1f} mm thick in the {RJ_GROOVE_W:.1f} mm groove; back half holds it fully, "
                      f"front half holds {100 * min(1.0, max(0.0, held)):.0f}% of the tongue (the display rails limit it)")
if RJ_ON:
    back = back.cut(rj_house)                               # pocket for the wire housing and the wires' bend
    front = front.cut(rj_house)


# display window + pocket rails + snap clips
dcx = SCREEN_X - DISP_AA_OFFSET_X       # module centre so the screen lands on SCREEN_X
dx0, dx1 = dcx - DISP_W / 2, dcx + DISP_W / 2
dy0, dy1 = DISP_Y0, DISP_Y0 + DISP_H
stack = DISP_PCB_T + DISP_GLASS_T
aa_cx, aa_cy = SCREEN_X, (dy0 + dy1) / 2 + DISP_AA_OFFSET_Y
ww, wh = DISP_AA_W + 2 * WINDOW_MARGIN, DISP_AA_H + 2 * WINDOW_MARGIN
window = box(aa_cx - ww / 2, aa_cy - wh / 2, Z_IN_TOP - 1, aa_cx + ww / 2, aa_cy + wh / 2, Z_OUT_TOP + 1)
# 45-degree bevel from the face down to the opening (keeps >= 0.5 mm of
# straight edge above the polycarbonate pocket)
bev = max(0.0, min(WINDOW_BEVEL, FACE - PC_T - 0.1 - 0.5))
if bev > 0:
    def _rect(z, grow):
        x0, x1 = aa_cx - ww / 2 - grow, aa_cx + ww / 2 + grow
        y0, y1 = aa_cy - wh / 2 - grow, aa_cy + wh / 2 + grow
        return Part.makePolygon([V(x0, y0, z), V(x1, y0, z), V(x1, y1, z), V(x0, y1, z), V(x0, y0, z)])
    e = 0.5                           # run the cut a little past the face
    window = window.fuse(Part.makeLoft([_rect(Z_OUT_TOP - bev, 0.0), _rect(Z_OUT_TOP + e, bev + e)], True, True))
RAIL_T, CL = 1.6, 10.0
zr = Z_IN_TOP - stack - 0.2
rails = []
for cx, sx in ((dx0, -1), (dx1, 1)):
    for cy, sy in ((dy0, -1), (dy1, 1)):
        ox, oy = cx + sx * FIT, cy + sy * FIT
        rails.append(box(ox, oy, zr, ox + sx * RAIL_T, oy - sy * CL, Z_IN_TOP))
        rails.append(box(ox, oy, zr, ox - sx * CL, oy + sy * RAIL_T, Z_IN_TOP))
        rails.append(box(ox, oy, zr, ox + sx * RAIL_T, oy + sy * RAIL_T, Z_IN_TOP))   # fill the corner
for r in rails:
    front = front.fuse(r)
front = front.cut(window)
pc_pocket = box(aa_cx - PC_W / 2 - PC_FIT, aa_cy - PC_H / 2 - PC_FIT, Z_IN_TOP - 0.01,
                aa_cx + PC_W / 2 + PC_FIT, aa_cy + PC_H / 2 + PC_FIT, Z_IN_TOP + PC_T + 0.1)
front = front.cut(pc_pocket)
# header pin pockets: J2 (14 pins) at the header end, J4 (4 pins) at the far end
j2x, j4x = dx0 + HDR_J2_FROM_END, dx1 - HDR_J4_FROM_END
dcy = (dy0 + dy1) / 2
J2_PINS = [(j2x, dcy + (k - 6.5) * 2.54) for k in range(14)]
J4_PINS = [(j4x, dcy + 21.36 - 17.23 - k * 2.54) for k in range(4)]   # drawing: 17.23 from the PCB edge
for pins in (J2_PINS, J4_PINS):
    ys = [p[1] for p in pins]
    front = front.cut(box(pins[0][0] - HDR_POCKET_W / 2, min(ys) - 1.5, Z_IN_TOP - 1,
                          pins[0][0] + HDR_POCKET_W / 2, max(ys) + 1.5, Z_IN_TOP + HDR_POCKET_D))
pc_sheet = box(aa_cx - PC_W / 2, aa_cy - PC_H / 2, Z_IN_TOP, aa_cx + PC_W / 2, aa_cy + PC_H / 2, Z_IN_TOP + PC_T)

# display screw mounts: bosses hang from the face underside onto the display PCB front, with ribs to the
# nearest wall, and a blind M3 pilot from below.  The four holes sit on the MSP2401 drawing.
dz_pcb = Z_IN_TOP - stack + DISP_PCB_T              # display PCB front
scr_xy = [(dx0 + u, dy1 - w) for (u, w) in DISP_SCREW_HOLES]
for i, (hx, hy) in enumerate(scr_xy):
    front = front.fuse(cyl(hx, hy, dz_pcb, Z_IN_TOP + 0.01, DISP_SCREW_D)).removeSplitter()
    r = DISP_SCREW_D / 2
    for (sx, sy) in ((1 if hx > dcx else -1, 0), (0, 1 if hy > dcy else -1)):
        if sx:
            x_a, x_b = hx + sx * r, hx + sx * (r + DISP_RIB_REACH)
            probe = box(min(x_a, x_b), hy - 0.5, dz_pcb + DISP_RIB_LOW + 0.5, max(x_a, x_b), hy + 0.5, Z_IN_TOP - 0.5)
        else:
            y_a, y_b = hy + sy * r, hy + sy * (r + DISP_RIB_REACH)
            probe = box(hx - 0.5, min(y_a, y_b), dz_pcb + DISP_RIB_LOW + 0.5, hx + 0.5, max(y_a, y_b), Z_IN_TOP - 0.5)
        hit = front.common(probe)
        if hit.Volume < 1e-3:
            print("  display rib at boss %d (%+d,%+d): no wall within %.0f mm, skipped" % (i + 1, sx, sy, DISP_RIB_REACH))
            continue
        hb = hit.BoundBox
        if sx:
            far = hb.XMin if sx > 0 else hb.XMax            # nearest face of the wall
            rx0, rx1 = sorted((hx, far + sx * 0.4))         # 0.4 mm into the wall
            rib = box(rx0, hy - DISP_RIB_T / 2, dz_pcb + DISP_RIB_LOW, rx1, hy + DISP_RIB_T / 2, Z_IN_TOP)
        else:
            far = hb.YMin if sy > 0 else hb.YMax
            ry0, ry1 = sorted((hy, far + sy * 0.4))
            rib = box(hx - DISP_RIB_T / 2, ry0, dz_pcb + DISP_RIB_LOW, hx + DISP_RIB_T / 2, ry1, Z_IN_TOP)
        front = front.fuse(rib).removeSplitter()
for (hx, hy) in scr_xy:
    front = front.cut(cyl(hx, hy, dz_pcb - 0.01, DISP_PILOT_TOP, DISP_PILOT_D))

# other front-face holes
front = front.cut(cyl(*ENCODER, Z_IN_TOP - 3, Z_OUT_TOP + 1, ENCODER_HOLE_D))
front = front.cut(cyl(ENCODER[0] + ANTIROT_OFFSET[0], ENCODER[1] + ANTIROT_OFFSET[1],
                      Z_IN_TOP - 3, Z_OUT_TOP + 1, ANTIROT_D))
front = front.cut(cyl(*BUTTON, Z_IN_TOP - 3, Z_OUT_TOP + 1, BUTTON_D + 2 * FIT))

def poly_face(f):
    """Planar face with its curved outlines kept as fine straight segments (holes preserved)."""
    ws = [Part.makePolygon(w.discretize(Deflection=0.05)) for w in f.Wires]
    outer = max(ws, key=lambda w: Part.Face(w).Area)
    fc = Part.Face(outer)
    for w in ws:
        if not w.isSame(outer):
            fc = fc.cut(Part.Face(w))
    return fc


# FCI logo (artwork lifted from the FS10 enclosure) on the side of the grip
LOGO_FILE = os.path.join(HERE, "..", "..", "FCI-controller", "mechanical", "enclosure-handheld", "FCI_logo_emboss.brep")   # shared logo
LOGO_FRONT_FILE = os.path.join(HERE, "BioRes_logo_front.brep")   # BioResonance Pro logo, traced from the artwork (planar, 75 mm wide)
if LOGO_ON and abs(LOGO_EMBOSS) > 0.01 and os.path.exists(LOGO_FILE):
    art = Part.Shape(); art.read(LOGO_FILE)            # wall plane x=0, raised 0.262 toward +x
    sc = LOGO_LEN / art.BoundBox.YLength
    base = [f for f in art.Faces if f.Surface.__class__.__name__ == "Plane" and f.BoundBox.XLength < 1e-6]
    if base:                          # scale the flat outlines uniformly and extrude them to the emboss height:
        m = App.Matrix(); m.scale(sc, sc, sc)         # exact surfaces, nothing re-fitted (a non-uniform scale
        LOGO_GEOM = "poly"            # how the outline curves are kept: "poly" = fine straight segments,
        faces2 = [f.transformed(m) for f in base]        # "nurbs" = B-spline solids, "exact" = extruded curves
        if LOGO_GEOM == "poly":       # (poly: every face planar, which a STEP file keeps exactly after the fuse)
            faces2 = [poly_face(f) for f in faces2]
        logo = Part.makeCompound([f.extrude(V(abs(LOGO_EMBOSS), 0, 0)) for f in faces2])
        if LOGO_GEOM == "nurbs":
            logo = logo.toNurbs()
    else:                             # turns every face into B-splines that fail a geometry check)
        m = App.Matrix(); m.scale(abs(LOGO_EMBOSS) / art.BoundBox.XLength, sc, sc)
        logo = art.transformGeometry(m)
    side = 1 if LOGO_SIDE >= 0 else -1
    if side < 0:
        logo.rotate(V(0, 0, 0), V(0, 0, 1), 180)          # left side: faces -x, still reads correctly
    x_wall = gx + WALL
    inset = 0.05 if LOGO_EMBOSS > 0 else abs(LOGO_EMBOSS)   # emboss: tuck 0.05 into the wall to fuse
    logo.translate(V(side * (x_wall - inset), LOGO_Y, LOGO_Z))
    lb = logo.BoundBox
    y_lo, y_hi = max(gy0 + CORNER_R, EAR_Y + EAR_D / 2 + 1.0), FLARE_Y0 - 1.0
    z_lo, z_hi = SPLIT_Z + 0.5, Z_OUT_TOP - FACE_FILLET - 0.3
    if (lb.YMin < y_lo - FIT_EPS or lb.YMax > y_hi + FIT_EPS
            or lb.ZMin < z_lo - FIT_EPS or lb.ZMax > z_hi + FIT_EPS):
        msg = (f"WARNING: logo runs off the flat side (fits Y {y_lo:.1f}..{y_hi:.1f}, Z {z_lo:.1f}..{z_hi:.1f};"
               f" logo is Y {lb.YMin:.1f}..{lb.YMax:.1f}, Z {lb.ZMin:.1f}..{lb.ZMax:.1f})\n")
        print(msg, end=""); App.Console.PrintWarning(msg)
    front = front.fuse(logo) if LOGO_EMBOSS > 0 else front.cut(logo)
elif LOGO_ON:
    App.Console.PrintWarning("logo file FCI_logo_emboss.brep not found next to the macro\n")

# Clear FCI logo inlay in the centre of the front face, over the addressable status LED.  Two bodies that meet
# exactly, for a multicolour print (clear PETG for the inlay): the letters are cut through the outer
# LOGO_FRONT_DEPTH of the face (the shell colour is the plate around and inside them), and a window under
# the plate, up to the logo bounding box + margin, holds a clear back layer that joins every letter, so the LED's
# light spreads from behind into all of them.  The shell stays one piece (the plate hangs on the face round the window).
logo_inlay = None
if LOGO_FRONT_ON and os.path.exists(LOGO_FRONT_FILE):
    art2 = Part.Shape(); art2.read(LOGO_FRONT_FILE)
    sc2 = LOGO_FRONT_LEN / art2.BoundBox.YLength
    m_sc = App.Matrix(); m_sc.scale(sc2, sc2, sc2)
    m_face = App.Matrix(0, 1, 0, 0,  0, 0, 1, 0,  1, 0, 0, 0)    # art (x raise, y along, z up) -> face (x across, y up, z out)
    # Polygonise in the FINAL frame.  poly_face(...).transformGeometry(...) rebuilds the polygon's lines
    # and leaves each wire only approximately closed, which the mitred offset below rejects outright
    # ("Wire is not closed"); the old arc join silently tolerated it and produced crossing arcs instead.
    art_faces = [f.transformed(m_sc).transformGeometry(m_face) for f in art2.Faces
                 if f.Surface.__class__.__name__ == "Plane" and f.BoundBox.XLength < 1e-6]
    # Stroke width of a glyph, the way a slicer sees it: 2 x area / perimeter, which for a letterform is the
    # mean width of its strokes.  Anything under LOGO_FRONT_MIN_W goes, it and its hole in the shell both.
    def glyph_w(f):
        per = sum(w.Length for w in f.Wires)
        return 2.0 * f.Area / per if per else 0.0
    keep = [f for f in art_faces if LOGO_FRONT_MIN_W <= 0 or glyph_w(f) >= LOGO_FRONT_MIN_W]
    if not keep:
        raise RuntimeError(f"no logo glyph has a {LOGO_FRONT_MIN_W} mm stroke - lower LOGO_FRONT_MIN_W")
    if len(keep) < len(art_faces):
        ws = sorted(glyph_w(f) for f in art_faces)
        App.Console.PrintMessage(
            f"Bioresonator handheld: front logo keeps {len(keep)} of {len(art_faces)} glyphs, the ones with a "
            f"stroke of {LOGO_FRONT_MIN_W:g} mm or more (thinnest kept {min(glyph_w(f) for f in keep):.2f}, "
            f"thickest dropped {max(glyph_w(f) for f in art_faces if glyph_w(f) < LOGO_FRONT_MIN_W):.2f}, "
            f"artwork range {ws[0]:.2f}..{ws[-1]:.2f} mm)\n")
    else:
        App.Console.PrintMessage(
            f"Bioresonator handheld: front logo keeps all {len(keep)} glyphs (every stroke is "
            f"{min(glyph_w(f) for f in keep):.2f} mm or more, threshold {LOGO_FRONT_MIN_W:g})\n")
    flat = [poly_face(f) for f in keep]
    lb = Part.makeCompound(flat).BoundBox          # placement comes from the whole artwork, mark included
    # The ring mark is embossed on the face instead of cut through it.  It is found, not listed: the widest
    # face is the outer ring, and anything whose centre falls inside it belongs to the mark - the other two
    # rings and the dot.  The text sits well clear of that circle, so it stays with the clear insert.
    mark_flat = []
    if LOGO_MARK_EMBOSS != 0:          # raised OR engraved: either way it leaves the clear set
        big = max(flat, key=lambda f: max(f.BoundBox.XLength, f.BoundBox.YLength))
        mc = big.BoundBox.Center
        mr = max(big.BoundBox.XLength, big.BoundBox.YLength) / 2.0
        ins = [i for i, f in enumerate(flat)
               if (f.BoundBox.Center.x - mc.x) ** 2 + (f.BoundBox.Center.y - mc.y) ** 2 <= mr * mr]
        mark_flat = [flat[i] for i in ins]
        flat = [f for i, f in enumerate(flat) if i not in set(ins)]
        App.Console.PrintMessage(
            f"Bioresonator handheld: front logo mark is {len(mark_flat)} face(s) "
            f"{'raised' if LOGO_MARK_EMBOSS > 0 else 'engraved'} {abs(LOGO_MARK_EMBOSS):g} mm for inking; "
            f"{len(flat)} glyph(s) stay clear through the face\n")
    if LOGO_SNAP:
        z_lip_b = Z_IN_TOP + LOGO_SNAP_LIP_Z
        z_lip_t = z_lip_b + LOGO_SNAP_LIP_T
        plate_bot = z_lip_t                             # bead underside rests on the lip ledge: that is the stop
        plate_top = plate_bot + LOGO_INS_T
        bead_bot = plate_bot                            # flipped: bead on the plate's bottom edge
        bead_top = bead_bot + LOGO_SNAP_BEAD_H
        z_top = plate_top                              # letters start on the plate top
        depth = Z_OUT_TOP - z_top
    else:
        z_top = Z_OUT_TOP - LOGO_FRONT_DEPTH           # underside of the letters = top of the clear back layer
        depth = LOGO_FRONT_DEPTH
    mv = V(LOGO_FRONT_X - lb.Center.x, LOGO_FRONT_Y - lb.Center.y, z_top - lb.ZMin)
    letters = []
    fits = []                                          # letter holes in the shell: each outline grown by the snap clearance
    for f in flat:
        f.translate(mv)
        s = f.extrude(V(0, 0, depth))
        letters.append(s if s.Volume > 0 else s.reversed())
        if LOGO_SNAP:
            src = f.Faces[0] if f.Faces else f
            fo = src.makeOffset2D(LOGO_SNAP_FIT) if LOGO_SNAP_FIT > 0 else src.copy()   # zero clearance: the letter outline itself
            fo.translate(V(0, 0, -LOGO_SNAP_FIT))
            so = fo.extrude(V(0, 0, depth + LOGO_SNAP_FIT + 1.0))
            fits.append(so if so.Volume > 0 else so.reversed())
    letters = Part.makeCompound(letters)
    lb = letters.BoundBox
    for f in mark_flat:                            # same placement as the letters, then up onto the face
        f.translate(mv)
        f.translate(V(0, 0, Z_OUT_TOP - z_top))
    if mark_flat:
        emb = []
        for f in mark_flat:
            if LOGO_MARK_EMBOSS < 0:               # engraved: sink it into the face
                f.translate(V(0, 0, LOGO_MARK_EMBOSS))
            s2 = f.extrude(V(0, 0, abs(LOGO_MARK_EMBOSS)))
            emb.append(s2 if s2.Volume > 0 else s2.reversed())
        emb = Part.makeCompound(emb)
        front = (front.fuse(emb) if LOGO_MARK_EMBOSS > 0 else front.cut(emb)).removeSplitter()
        App.Console.PrintMessage(
            f"Bioresonator handheld: front logo mark {'raised' if LOGO_MARK_EMBOSS > 0 else 'engraved'} "
            f"{abs(LOGO_MARK_EMBOSS):g} mm, {len(mark_flat)} face(s), "
            f"{sum(f.Area for f in mark_flat):.1f} mm^2 of ink surface\n")
    if LOGO_SNAP:
        letters_fit = Part.makeCompound(fits)
    wx0, wx1 = lb.XMin - LOGO_FRONT_MARGIN, lb.XMax + LOGO_FRONT_MARGIN
    wy0, wy1 = lb.YMin - LOGO_FRONT_MARGIN, lb.YMax + LOGO_FRONT_MARGIN
    if LOGO_SNAP:
        B, F = LOGO_SNAP_BEAD, LOGO_SNAP_FIT
        plate = box(wx0, wy0, plate_bot, wx1, wy1, plate_top)
        def _ring(off, z):                              # bead outline grown by off, at height z
            return Part.makePolygon([V(wx0 - off, wy0 - off, z), V(wx1 + off, wy0 - off, z), V(wx1 + off, wy1 + off, z),
                                     V(wx0 - off, wy1 + off, z), V(wx0 - off, wy0 - off, z)])
        bead = box(wx0 - B, wy0 - B, bead_bot, wx1 + B, wy1 + B, bead_top - B).fuse(
            Part.makeLoft([_ring(B, bead_top - B), _ring(0.0, bead_top)], True, True))   # top chamfer: the leading edge
        logo_inlay = plate.fuse(bead).fuse(letters).removeSplitter()
        # pocket from inside: wide entry, narrow lip (the bead snaps over it), wide cavity
        w_out = (B + F)
        front = front.cut(box(wx0 - w_out, wy0 - w_out, Z_IN_TOP - 1, wx1 + w_out, wy1 + w_out, z_lip_b))
        front = front.cut(box(wx0 - LOGO_SNAP_LIP_FIT, wy0 - LOGO_SNAP_LIP_FIT, z_lip_b - 0.01,
                              wx1 + LOGO_SNAP_LIP_FIT, wy1 + LOGO_SNAP_LIP_FIT, z_lip_t + 0.01))
        front = front.cut(box(wx0 - w_out, wy0 - w_out, z_lip_t, wx1 + w_out, wy1 + w_out, plate_top + F))
        front = front.cut(letters_fit)
        # letter counters (the closed holes inside letters) are clear too: they join the insert, not the shell
        R = box(wx0, wy0, plate_top, wx1, wy1, Z_OUT_TOP)       # same top as the letters: higher, and the counters join the air above
        counters = []
        for pc in R.cut(letters).Solids:
            bb = pc.BoundBox
            if bb.XMin > wx0 + 0.01 and bb.XMax < wx1 - 0.01 and bb.YMin > wy0 + 0.01 and bb.YMax < wy1 - 0.01:
                counters.append(pc)
        if counters:
            counters = Part.makeCompound(counters)
            front = front.cut(counters)
            logo_inlay = logo_inlay.fuse(counters).removeSplitter()
        # specks left by the letter clearance offset (under 1 mm^3, inside the footprint): drop them from the shell
        for sl in front.Solids:
            bb = sl.BoundBox
            if sl.Volume < 1.0 and bb.XMin > wx0 and bb.XMax < wx1 and bb.YMin > wy0 and bb.YMax < wy1 and bb.ZMin > plate_top:
                front = front.cut(sl)
    else:
        front = front.cut(box(wx0, wy0, Z_IN_TOP - 1, wx1, wy1, z_top)).cut(letters)
        logo_inlay = box(wx0, wy0, Z_IN_TOP, wx1, wy1, z_top).fuse(letters).removeSplitter()
    App.Console.PrintMessage(f"Bioresonator handheld: front logo inlay {lb.XLength:.1f} x {lb.YLength:.1f} mm at "
                             f"({LOGO_FRONT_X:g}, {LOGO_FRONT_Y:g}), clear back layer {z_top - Z_IN_TOP:.2f} mm thick\n")


def text_faces(txt, size):
    """Flat text in the XY plane (x = reading direction, y = up), baseline at y = 0."""
    faces = []
    for char in Part.makeWireString(txt, NAME_FONT, size, 0):
        if char:
            faces.append(Part.Face(char, "Part::FaceMakerBullseye"))
    return Part.makeCompound(faces)


def side_text(lines, ratio, side, x_wall, y, z, max_len, max_h, emboss, fit, label):
    """Text standing on a side wall (normal +/-x): reads along y from outside,
    letters up toward the front face.  lines[1:] are ratio x the size of lines[0].
    Returns the solid (to fuse when emboss > 0, cut when < 0)."""
    blocks = [text_faces(lines[0], 10.0)] + [text_faces(t, 10.0 * ratio) for t in lines[1:]]
    gap = 10.0 * 0.28
    y_cursor = 0.0
    for b in reversed(blocks):                            # stack bottom line first
        b.translate(V(-b.BoundBox.Center.x, y_cursor - b.BoundBox.YMin, 0))
        y_cursor = b.BoundBox.YMax + gap
    block = Part.makeCompound(blocks)
    block.translate(V(0, -block.BoundBox.Center.y, 0))
    bb = block.BoundBox
    block.scale(min(max_len / bb.XLength, max_h / bb.YLength))
    depth = abs(emboss) + (0.05 if emboss > 0 else 0.0)
    solid = block.extrude(V(0, 0, depth))
    m = App.Matrix(0, 0, side, 0,  side, 0, 0, 0,  0, 1, 0, 0)   # proper rotation (no mirror)
    solid = solid.transformGeometry(m)
    solid.translate(V(side * (x_wall - (0.05 if emboss > 0 else abs(emboss))), y, z))
    sb = solid.BoundBox
    (y_lo, y_hi), (z_lo, z_hi) = fit
    if (sb.YMin < y_lo - FIT_EPS or sb.YMax > y_hi + FIT_EPS
            or sb.ZMin < z_lo - FIT_EPS or sb.ZMax > z_hi + FIT_EPS):
        msg = (f"WARNING: {label} runs off the flat side (fits Y {y_lo:.1f}..{y_hi:.1f}, Z {z_lo:.1f}..{z_hi:.1f};"
               f" it is Y {sb.YMin:.1f}..{sb.YMax:.1f}, Z {sb.ZMin:.1f}..{sb.ZMax:.1f})\n")
        print(msg, end=""); App.Console.PrintWarning(msg)
    return solid


z_fit = (SPLIT_Z + 0.5, Z_OUT_TOP - FACE_FILLET - 0.3)
have_font = os.path.exists(NAME_FONT)
if not have_font and (NAME_ON or STAMP_ON):
    App.Console.PrintWarning(f"font not found: {NAME_FONT}\n")

# product name on the grip side opposite the logo
if NAME_ON and abs(NAME_EMBOSS) > 0.01 and have_font:
    side = -1 if LOGO_SIDE >= 0 else 1
    name = side_text([NAME_LINE1, NAME_LINE2], NAME_RATIO, side, gx + WALL, NAME_Y, NAME_Z,
                     NAME_LEN, NAME_H, NAME_EMBOSS,
                     ((max(gy0 + CORNER_R, EAR_Y + EAR_D / 2 + 1.0), FLARE_Y0 - 1.0), z_fit), "name")
    front = front.fuse(name) if NAME_EMBOSS > 0 else front.cut(name)

# build stamp (file name + date/time of this build) on the side of the head
if STAMP_ON and abs(STAMP_EMBOSS) > 0.01 and have_font:
    import datetime
    fname = os.path.splitext(os.path.basename(doc.FileName or OUT_FCSTD))[0]
    when = f"{datetime.datetime.now():%Y-%m-%d %H:%M}"
    stamp_lines = [fname, when] if STAMP_LINES >= 2 else [f"{fname}  {when}"]
    stamp_text = "  ".join(stamp_lines)
    side = 1 if STAMP_SIDE >= 0 else -1
    stamp = side_text(stamp_lines, 1.0, side, HEAD_HW + WALL, STAMP_Y, STAMP_Z,
                      STAMP_LEN, STAMP_H, STAMP_EMBOSS,
                      ((FLARE_Y1 + CORNER_R, HEAD_TOP - CORNER_R), z_fit), "build stamp")
    front = front.fuse(stamp) if STAMP_EMBOSS > 0 else front.cut(stamp)
    App.Console.PrintMessage(f"Bioresonator handheld: build stamp '{stamp_text}'\n")
front = front.removeSplitter()
back = back.removeSplitter()

# button plunger
FL_D, FL_T = BUTTON_D + 4, 1.5
plunger = cyl(*BUTTON, BUTTON_TOP_Z + 0.3, Z_IN_TOP - 0.2, BUTTON_D - 1)
plunger = plunger.fuse(cyl(*BUTTON, Z_IN_TOP - 0.2 - FL_T, Z_IN_TOP - 0.2, FL_D))
plunger = plunger.fuse(cyl(*BUTTON, Z_IN_TOP - 0.2, Z_OUT_TOP + 1.5, BUTTON_D)).removeSplitter()

GOLD = (0.83, 0.69, 0.22)


def make_tft():
    """Detailed MSP2401/2402 2.4" TFT stand-in (reference only), from the LCDwiki
    outline drawing plus the user's measurements.  Landscape: J2 header end at -X.
    Returns {name: (shape, colour, transparency)}."""
    zb = Z_IN_TOP - stack                 # PCB back
    zf = zb + DISP_PCB_T                  # PCB front
    zl = max(zf, Z_IN_TOP - 3.13)         # LCD bottom (measured 3.13 LCD, the rest is tape)
    if DISP_GLASS_T < 3.13:
        App.Console.PrintWarning(f"WARNING: DISP_GLASS_T {DISP_GLASS_T} is less than the measured 3.13 LCD\n")
    gx0, gx1 = dx1 - DISP_GLASS_FAR - DISP_GLASS_L, dx1 - DISP_GLASS_FAR
    p = {}
    pcb = box(dx0, dy0, zb, dx1, dy1, zf)
    for sx in (-1, 1):
        for sy in (-1, 1):                # 4 x 3.2 holes, 3.0 from the edges
            pcb = pcb.cut(cyl(dcx + sx * (DISP_W / 2 - 3.0), dcy + sy * (DISP_H / 2 - 3.0), zb - 1, zf + 1, 3.2))
    pads = Part.Shape()
    for x, y in J2_PINS + J4_PINS:
        pcb = pcb.cut(cyl(x, y, zb - 1, zf + 1, 1.7))
        ring = cyl(x, y, zb - 0.03, zf + 0.03, 1.7).cut(cyl(x, y, zb - 1, zf + 1, 1.0))
        pads = ring if pads.isNull() else pads.fuse(ring)
    p["PCB"] = (pcb, (0.05, 0.25, 0.6), 0)
    pins = pads
    for x, y in J2_PINS:                  # J2: square pins, ~1.2 proud on the front
        pins = pins.fuse(box(x - 0.32, y - 0.32, zb - HDR_PIN_BACK if HDR_PIN_BACK > 0 else zb - 0.5,
                             x + 0.32, y + 0.32, zf + 1.2))
    p["Header_Pins"] = (pins, GOLD, 0)
    if HDR_PIN_BACK > 2.54:               # J2 plastic body on the back
        ys = [q[1] for q in J2_PINS]
        p["Header_Body"] = (box(j2x - 1.27, min(ys) - 1.27, zb - 2.54, j2x + 1.27, max(ys) + 1.27, zb),
                            (0.1, 0.1, 0.1), 0)
    if zl - zf > 0.01:
        p["Tape"] = (box(gx0 + 1, dy0 + 1, zf, gx1 - 1, dy1 - 1, zl), (0.9, 0.9, 0.9), 0)
    p["LCD"] = (box(gx0, dy0, zl, gx1, dy1, Z_IN_TOP - 0.25), (0.92, 0.92, 0.9), 0)       # backlight frame
    p["Glass"] = (box(gx0 + 0.6, dy0 + 0.6, Z_IN_TOP - 0.25, gx1 - 0.6, dy1 - 0.6, Z_IN_TOP),
                  (0.08, 0.08, 0.1), 0)
    p["Active_Area"] = (box(aa_cx - DISP_AA_W / 2, aa_cy - DISP_AA_H / 2, Z_IN_TOP, aa_cx + DISP_AA_W / 2,
                            aa_cy + DISP_AA_H / 2, Z_IN_TOP + 0.02), (0.1, 0.55, 1.0), 0)
    # FPC: off the glass ledge at the header end, down onto the PCB front pads
    fpc = box(gx0 - 0.15, dcy - 10, zf, gx0, dcy + 10, Z_IN_TOP - 0.6)
    fpc = fpc.fuse(box(gx0 - 4.0, dcy - 10, zf, gx0, dcy + 10, zf + 0.15))
    p["FPC"] = (fpc, (0.85, 0.5, 0.1), 0)
    # back: SD card socket (3.0 max) and the small SMD parts
    sd = box(dcx + 38.59 - 44.4, dcy + 21.36 - 20.8, zb - 3.0, dcx + 38.59 - 14.8, dcy + 21.36 - 0.9, zb)
    smd = box(dcx + 38.59 - 61.0, dcy + 21.36 - 38.5, zb - 1.5, dcx + 38.59 - 50.0, dcy + 21.36 - 17.2, zb)
    p["Back_Parts"] = (sd.fuse(smd), (0.25, 0.25, 0.27), 0)
    return p


tft_parts = make_tft()
disp = Part.makeCompound([sh for nm, (sh, _, _) in tft_parts.items() if nm != "Active_Area"])

ex, ey = ENCODER
enc = box(ex - ENC_BODY / 2, ey - ENC_BODY / 2, Z_IN_TOP - ENC_BODY_H, ex + ENC_BODY / 2, ey + ENC_BODY / 2, Z_IN_TOP)
pcx, pcy = ex - ENC_SHAFT_DX, ey - ENC_SHAFT_DY          # module PCB centre
z_pcb = Z_IN_TOP - ENC_BODY_H
enc = enc.fuse(box(pcx - ENC_PCB_W / 2, pcy - ENC_PCB_L / 2, z_pcb - ENC_PCB_T,
                   pcx + ENC_PCB_W / 2, pcy + ENC_PCB_L / 2, z_pcb))
enc = enc.fuse(box(pcx - 6.5, pcy + ENC_PCB_L / 2, z_pcb - ENC_PCB_T - 1.0,      # 5-pin right-angle header
                   pcx + 6.5, pcy + ENC_PCB_L / 2 + ENC_PIN_REACH, z_pcb + 1.5))
enc = enc.fuse(cyl(ex, ey, Z_IN_TOP, Z_OUT_TOP + 5, 7.0))                  # M7 bushing + nut
enc = enc.fuse(cyl(ex, ey, Z_OUT_TOP + 5, Z_OUT_TOP + KNOB_GAP + KNOB_H - 3, 6.0))   # shaft


def make_knob(x, y, z0):
    """Machined-style control knob: skirt, ribbed grip, chamfered and dished top
    with an engraved pointer toward the display (+Y)."""
    import math
    r = KNOB_D / 2
    skirt_h = 2.0
    top = z0 + KNOB_H
    k = cyl(x, y, z0, z0 + skirt_h, KNOB_D + 2.0)
    k = k.fuse(Part.makeCone(r + 1.0, r, 1.0, V(x, y, z0 + skirt_h)))         # flare into the grip
    body = cyl(x, y, z0 + skirt_h, top, KNOB_D)
    top_edges = [e for e in body.Edges if abs(e.BoundBox.ZMax - top) < 1e-6 and e.BoundBox.ZLength < 1e-6]
    body = body.makeChamfer(1.0, top_edges)
    k = k.fuse(body)
    n = max(0, int(KNOB_RIBS))
    for i in range(n):                                                        # grip ribs
        a = 2 * math.pi * i / n
        k = k.cut(cyl(x + (r + 0.25) * math.cos(a), y + (r + 0.25) * math.sin(a),
                      z0 + skirt_h + 1.5, top - 2.0, 1.1))
    k = k.cut(Part.makeCone(r - 2.5, r - 3.0, 0.6, V(x, y, top - 0.6)))     # shallow dish
    k = k.cut(box(x - 0.5, y + 1.5, top - 1.4, x + 0.5, y + r - 2.0, top + 1))  # pointer line
    k = k.cut(cyl(x, y + r - 1.6, top - 1.6, top + 1, 1.0))                  # pointer dot
    k = k.cut(cyl(x, y, z0 - 0.1, top - 2.5, 6.2))                           # 6 mm shaft bore
    k = k.cut(cyl(x, y, z0 - 0.1, max(z0, Z_OUT_TOP + 5.3), 7.8))            # recess over the bushing + nut
    return k.removeSplitter()


knob = make_knob(ex, ey, Z_OUT_TOP + KNOB_GAP)

# taped-down modules on the back floor (Z_IN_BOT is the inside of the floor)
z_tape = Z_IN_BOT + TAPE_T
def make_amp():
    """TPA3118 PBTL mono board, decorated: PCB with corner holes, blue screw
    terminals (power, input, speaker), two electrolytics, two output inductors,
    the chip and a few SMD parts.  Everything stays inside AMP_L x AMP_W x AMP_H."""
    x0, y0 = AMP_X - AMP_L / 2, AMP_Y - AMP_W / 2
    zb = z_tape                                   # bottom of the PCB
    zt = zb + 1.6                                 # top of the PCB
    room = max(2.0, AMP_H - 1.6)                  # component height allowed
    u = lambda f: x0 + f * AMP_L                  # positions as fractions of the board
    v = lambda f: y0 + f * AMP_W
    parts = {}
    pcb = box(x0, y0, zb, x0 + AMP_L, y0 + AMP_W, zt)
    for fx, fy in ((0, 0), (1, 0), (0, 1), (1, 1)):
        hx = x0 + 3.0 if fx == 0 else x0 + AMP_L - 3.0
        hy = y0 + 3.0 if fy == 0 else y0 + AMP_W - 3.0
        pcb = pcb.cut(cyl(hx, hy, zb - 1, zt + 1, 3.1))
    parts["PCB"] = (pcb, (0.05, 0.42, 0.18))

    th = min(10.0, room)
    term = Part.Shape()
    for (cx, cy, n, out) in ((u(0.0) + 3.8, v(0.30), 2, -1),    # power, left edge
                             (u(0.0) + 3.8, v(0.72), 2, -1),    # input, left edge
                             (u(1.0) - 3.8, v(0.50), 2, +1)):   # speaker, right edge
        L = n * 5.08
        t = box(cx - 3.75, cy - L / 2, zt, cx + 3.75, cy + L / 2, zt + th)
        for k in range(n):
            py = cy - L / 2 + 2.54 + k * 5.08
            t = t.cut(cyl(cx + 0.8 * out * -1, py, zt + th - 1.0, zt + th + 1, 3.2))   # screw head well
            t = t.cut(box(cx + out * 3.75 - (1.6 if out > 0 else -1.6), py - 1.5, zt + 1.5,   # wire entry
                          cx + out * 3.75 + out * 1, py + 1.5, zt + 4.5))
            t = t.fuse(cyl(cx + 0.8 * out * -1, py, zt + th - 1.0, zt + th - 0.3, 2.8)
                       .cut(box(cx + 0.8 * out * -1 - 1.4, py - 0.25, zt + th - 0.8,
                                cx + 0.8 * out * -1 + 1.4, py + 0.25, zt + th)))   # slotted screw
        term = t if term.isNull() else term.fuse(t)
    parts["Terminals"] = (term, (0.1, 0.35, 0.85))

    ch = min(10.0, room)
    caps = Part.Shape()
    for cy in (v(0.25), v(0.75)):
        c = cyl(u(0.36), cy, zt, zt + ch, 8.0)
        c = c.cut(box(u(0.36) - 3.0, cy - 0.15, zt + ch - 0.25, u(0.36) + 3.0, cy + 0.15, zt + ch + 1))   # vent
        c = c.cut(box(u(0.36) - 0.15, cy - 3.0, zt + ch - 0.25, u(0.36) + 0.15, cy + 3.0, zt + ch + 1))
        c = c.cut(cyl(u(0.36), cy, zt + ch - 1.6, zt + ch - 1.2, 9).cut(cyl(u(0.36), cy, zt, zt + ch, 7.6)))  # sleeve groove
        caps = c if caps.isNull() else caps.fuse(c)
    parts["Capacitors"] = (caps, (0.12, 0.12, 0.14))

    ih = min(4.5, room)
    ind = Part.Shape()
    for cy in (v(0.27), v(0.73)):
        i_ = box(u(0.68) - 5.0, cy - 5.0, zt, u(0.68) + 5.0, cy + 5.0, zt + ih)
        i_ = i_.cut(cyl(u(0.68), cy, zt + ih - 0.3, zt + ih + 1, 7.0).cut(cyl(u(0.68), cy, zt, zt + ih + 2, 6.4)))
        ind = i_ if ind.isNull() else ind.fuse(i_)
    parts["Inductors"] = (ind, (0.25, 0.25, 0.27))

    chip = box(u(0.52) - 3.05, v(0.5) - 5.5, zt, u(0.52) + 3.05, v(0.5) + 5.5, zt + 1.2)   # HTSSOP-32
    for k in range(16):
        y = v(0.5) - 4.875 + k * 0.65
        for side in (-1, 1):
            chip = chip.fuse(box(u(0.52) + side * 3.05, y - 0.12, zt, u(0.52) + side * 3.9, y + 0.12, zt + 0.25))
    chip = chip.cut(cyl(u(0.52) - 2.0, v(0.5) - 4.2, zt + 1.0, zt + 1.5, 0.8))   # pin-1 dot
    smd = Part.Shape()
    for fx, fy in ((0.52, 0.18), (0.52, 0.82), (0.24, 0.50), (0.60, 0.15), (0.60, 0.85), (0.80, 0.50)):
        r = box(u(fx) - 1.0, v(fy) - 0.6, zt, u(fx) + 1.0, v(fy) + 0.6, zt + 0.6)
        smd = r if smd.isNull() else smd.fuse(r)
    parts["Chip"] = (chip.fuse(smd), (0.08, 0.08, 0.08))
    return parts


amp_parts = make_amp()
amp = Part.makeCompound([p for p, _ in amp_parts.values()])     # envelope used by the checks
# board screws (reference): M3 pan head on the board's top, shaft down into the pillar
sup = Part.Shape()
for x, y in HOLES:
    one = cyl(x, y, PCB_TOP_Z, PCB_TOP_Z + 2.4, 5.6).fuse(cyl(x, y, PCB_TOP_Z - PCB_SCREW_L, PCB_TOP_Z, 2.6))
    sup = one if sup.isNull() else sup.fuse(one)
bat = box(BAT_X - BAT_L / 2, BAT_Y - BAT_W / 2, z_tape, BAT_X + BAT_L / 2, BAT_Y + BAT_W / 2, z_tape + BAT_H)

# M12 connector (approximate): hex flange + M12 coupling outside, body + jam nut inside
mdc = yhex(MDC_X, mdc_z, 19.05, y_wall_out, y_wall_out + 4.0)
mdc = mdc.fuse(ycyl(MDC_X, mdc_z, y_wall_out + 4.0, y_wall_out + 14.0, 12.0))
mdc = mdc.fuse(ycyl(MDC_X, mdc_z, y_wall_in - MDC_DEPTH_IN, y_wall_out, min(15.0, MDC_HOLE_D - 0.3)))
mdc = mdc.fuse(yhex(MDC_X, mdc_z, MDC_NUT_AF, y_wall_in - 5.8, y_wall_in))

# Switchcraft 35PRM3 from its drawing: thread, flange, body, solder lugs, nut
y_fl = aux_seat - 2.1                                  # back of the flange
aux = ycyl(AUX_X, aux_z, aux_seat, aux_seat + 3.5, min(6.0, AUX_HOLE_D - 0.2))   # thread
aux = aux.fuse(ycyl(AUX_X, aux_z, y_fl, aux_seat, 9.5))                         # flange
aux = aux.fuse(ycyl(AUX_X, aux_z, y_fl - 14.2, y_fl, 7.9))                      # body
aux = aux.fuse(box(AUX_X - 2.0, y_fl - 14.2 - 6.3, aux_z - 3.9,                  # lugs
                   AUX_X + 2.0, y_fl - 14.2, aux_z + 3.9))
aux = aux.fuse(ycyl(AUX_X, aux_z, y_wall_out, y_wall_out + 2.0, 9.5))            # knurled nut

# RJ12 jack reference, built from the Waycomm 623K drawing (6P6C, wire leads; 623K-622XX.pdf).
# t = distance back from the front face; h = height up from the latch side of the body (the nose sits flush
# with that side, the contacts and the wire housing are on top).  Sides-only groove: the drawing's side view
# shows straight top and bottom edges across it.
t_g0, t_g1 = RJ_GROOVE_POS, RJ_GROOVE_POS + RJ_GROOVE_W
RJ_T_END = RJ_NOSE_LEN + RJ_HOUSE_LEN                      # overall depth, 13.72


def zh(h):
    return rj_z + rj_hs * (h - RJ_BODY_H / 2)


def hbox(t0, t1, w, h0, h1, xc=0.0):
    za, zb = zh(h0), zh(h1)
    return box(RJ_X + xc - w / 2, y_face - t1, min(za, zb), RJ_X + xc + w / 2, y_face - t0, max(za, zb))


rj = hbox(0, RJ_NOSE_LEN, RJ_FACE_W, 0, RJ_FACE_H)                              # nose: side walls and floor of the plug guide
rj = rj.fuse(hbox(RJ_NOSE_LEN - 0.01, RJ_T_END, RJ_BODY_W, 0, RJ_BODY_H))       # body
for _sx in (-1, 1):                                                              # groove in both sides, floor 12.24 wide
    _x0 = RJ_X + _sx * RJ_GROOVE_FLOOR_W / 2
    _x1 = _x0 + _sx * ((RJ_BODY_W - RJ_GROOVE_FLOOR_W) / 2 + 1.0)
    rj = rj.cut(box(min(_x0, _x1), y_face - t_g1, min(zh(0), zh(RJ_BODY_H)) - 1.0,
                    max(_x0, _x1), y_face - t_g0, max(zh(0), zh(RJ_BODY_H)) + 1.0))
_tab = hbox(RJ_NOSE_LEN - 0.01, RJ_T_END, RJ_HOUSE_W, RJ_BODY_H - 0.01, RJ_BODY_H + RJ_HOUSE_H)   # wire housing on top
_ch, _ht = 2.0, RJ_BODY_H + RJ_HOUSE_H                                           # 45 degree chamfer, front top edge
_xa = RJ_X - RJ_HOUSE_W
_tri = Part.Face(Part.makePolygon([V(_xa, y_face - (RJ_NOSE_LEN - 0.5), zh(_ht - _ch - 0.5)),
                                   V(_xa, y_face - (RJ_NOSE_LEN + _ch + 0.5), zh(_ht + 0.5)),
                                   V(_xa, y_face - (RJ_NOSE_LEN - 0.5), zh(_ht + 0.5)),
                                   V(_xa, y_face - (RJ_NOSE_LEN - 0.5), zh(_ht - _ch - 0.5))]))
_tab = _tab.cut(_tri.extrude(V(2 * RJ_HOUSE_W, 0, 0)))
rj = rj.fuse(_tab)
# plug cavity (front view of the drawing): 9.88 wide at the contacts, 6.57 below, 3.85 latch slot at the floor;
# the nose has no roof (the body's front face closes it)
_cd = RJ_T_END - 1.06                                                            # 1.06 back wall
rj = rj.cut(hbox(-1, RJ_NOSE_LEN, 9.88, 6.66, RJ_FACE_H + 1.0))
rj = rj.cut(hbox(RJ_NOSE_LEN - 0.01, _cd, 9.88, 6.66, RJ_FACE_H))
rj = rj.cut(hbox(-1, _cd, 6.57, 2.70, 6.67))
rj = rj.cut(hbox(-1, _cd, 3.85, 0.41, 2.71))
_hz0, _hz1 = sorted((rj_z, rj_z + rj_hs * (RJ_BODY_H / 2 + RJ_HOUSE_H)))

# ---- connector face details (looks only) ----
import math
GOLD = (0.83, 0.69, 0.22)

# 3.5 mm jack: plug bore with lead-in, knurled nut
y_tip = aux_seat + 3.5                                   # front of the thread
aux = aux.cut(ycyl(AUX_X, aux_z, y_tip - 15.0, y_tip + 1, 3.6))
aux = aux.cut(Part.makeCone(1.8, 2.2, 0.4, V(AUX_X, y_tip - 0.4, aux_z), V(0, 1, 0)))
for i in range(30):
    a = 2 * math.pi * i / 30
    aux = aux.cut(Part.makeCylinder(0.35, 2.2, V(AUX_X + 4.85 * math.cos(a), y_wall_out - 0.1,
                                                 aux_z + 4.85 * math.sin(a)), V(0, 1, 0)))

# M12 female receptacle: thread rings on the coupling, recessed insert with
# 8 sockets (7 on a ring + centre) and a keyway, gold contacts in the sockets
y_m12 = y_wall_out + 14.0                                # front of the coupling
for k in range(9):
    yk = y_wall_out + 4.6 + k * 1.0
    mdc = mdc.cut(ycyl(MDC_X, mdc_z, yk, yk + 0.45, 13.0).cut(ycyl(MDC_X, mdc_z, yk - 1, yk + 1, 11.4)))
mdc = mdc.cut(ycyl(MDC_X, mdc_z, y_m12 - 6.0, y_m12 + 1, 9.6))               # bore in the coupling
mdc = mdc.fuse(ycyl(MDC_X, mdc_z, y_m12 - 6.0, y_m12 - 1.0, 8.6))            # contact insert
mdc = mdc.cut(box(MDC_X - 0.75, y_m12 - 4.0, mdc_z + 3.8, MDC_X + 0.75, y_m12, mdc_z + 4.8))   # keyway
m12_pins = Part.Shape()
sockets = [(0.0, 0.0)] + [(2.5 * math.cos(math.radians(90 + 360 * i / 7 + 360 / 14)),
                            2.5 * math.sin(math.radians(90 + 360 * i / 7 + 360 / 14))) for i in range(7)]
for dx, dz in sockets:
    mdc = mdc.cut(ycyl(MDC_X + dx, mdc_z + dz, y_m12 - 4.0, y_m12, 1.1))
    c = ycyl(MDC_X + dx, mdc_z + dz, y_m12 - 4.0, y_m12 - 2.6, 0.8)
    m12_pins = c if m12_pins.isNull() else m12_pins.fuse(c)

# six contact springs (round 0.46 mm pins, 1.016 pitch): anchored at the roof near the front, tips reach back and down;
# wire terminals alternate between two heights (pins 1, 3, 5 low, pins 2, 4, 6 high)
rj_pins = Part.Shape()
for i in range(6):
    xk = RJ_X + (i - 2.5) * 1.016
    p0, p1 = V(xk, y_face - (RJ_NOSE_LEN + 0.9), zh(13.0)), V(xk, y_face - 12.05, zh(7.8))
    spring = Part.makeCylinder(0.23, (p1 - p0).Length, p0, p1 - p0)
    h_term = 13.67 if i % 2 == 0 else 15.85
    spring = spring.fuse(Part.makeCylinder(0.23, h_term - 13.0, p0, V(0, 0, rj_hs)))
    rj_pins = spring if rj_pins.isNull() else rj_pins.fuse(spring)


# ---------------------------------------------------------------- output
import colorsys
import random
_hues = [(i * 0.618034 + random.random()) % 1.0 for i in range(32)]   # well-spread, new each run


def add(name, shape, color, transp=0, fixed=False):
    o = doc.getObject(name)
    created = o is None
    if created:
        o = doc.addObject("Part::Feature", name)
    o.Shape = shape                   # rebuilt in place on later runs
    if App.GuiUp:
        mode = int(COLOR_MODE)
        if mode == 2 and not fixed:   # random, high contrast
            color = colorsys.hsv_to_rgb(_hues.pop(0), 0.75, 0.95)
        if created or fixed or mode in (1, 2):  # mode 0: leave the user's colours alone
            o.ViewObject.ShapeAppearance = (App.Material(DiffuseColor=tuple(color)),)
            o.ViewObject.Transparency = transp
    return o


# fuse the boss fins now, trimmed so they never touch the amplifier, battery or display
for half, fin in fins_todo:
    for obstacle in (amp, bat, disp, rj_house):
        fin = fin.cut(obstacle)
    if fin.Volume < 0.5 * GUSSET_T * GUSSET_L * GUSSET_H / 2:      # mostly blocked: not worth keeping
        continue
    if half == "back":
        back = back.fuse(fin)
    else:
        front = front.fuse(fin)
    n_fins += 1

# Edge rims (own colour): the outer RIM_W of the front face and of the back panel, cut out of the shells so the
# rim and the shell meet exactly.  Uses the outline only, so the grip ears stay with the shell.
rim_front = rim_back = None
if RIM_ON and RIM_W > 0:
    ring = outer_face.makeOffset2D(-RIM_W, join=0)
    zf = Z_OUT_TOP - RIM_FRONT_DEPTH
    band_f = prism(outer_face, zf, Z_OUT_TOP + 1).cut(prism(ring, zf - 1, Z_OUT_TOP + 2))
    zb = Z_OUT_BOT + RIM_BACK_DEPTH
    band_b = prism(outer_face, Z_OUT_BOT - 1, zb).cut(prism(ring, Z_OUT_BOT - 2, zb + 1))
    # bridge across the back rim's gap at the grip transition: the band also runs a little way into the
    # screw pillar here, so the back rim is one piece (the bridge is a plug cut out of the shell)
    ring_in = outer_face.makeOffset2D(-(RIM_W + RIM_BRIDGE_IN), join=0)
    band_in = prism(outer_face, Z_OUT_BOT - 1, zb).cut(prism(ring_in, Z_OUT_BOT - 2, zb + 1))
    # the straight bridge keeps the rim in one piece; the rim also curves around each grip ear (the screw pillar
    # inside the wall), so it follows the pillar instead of stopping at a square corner
    bridge = None
    for x, y in EAR_BOSSES:                # round zone around each ear: no square corners
        ear_zone = back.common(cyl(x, y, Z_OUT_BOT - 2, zb, RIM_EAR_R))
        bridge = ear_zone if bridge is None else bridge.fuse(ear_zone).removeSplitter()
    bridge = back.common(bridge).removeSplitter()          # only the part that sits on the shell (no stub past the wall)
    # The SHELL keeps the full-size recess; the RIM is taken from a band RIM_FIT smaller on the two faces
    # that mate - the inner wall and the depth shoulder.  The outer skin and the outer face are untouched,
    # so the rim still finishes flush; shrink those and you get a visible step all the way round.
    if RIM_FIT > 0:
        ring_fit = outer_face.makeOffset2D(-(RIM_W - RIM_FIT), join=0)
        band_f_fit = prism(outer_face, zf + RIM_FIT, Z_OUT_TOP + 1).cut(prism(ring_fit, zf - 1, Z_OUT_TOP + 2))
        band_b_fit = prism(outer_face, Z_OUT_BOT - 1, zb - RIM_FIT).cut(prism(ring_fit, Z_OUT_BOT - 2, zb + 1))
        bridge_fit = None
        for x, y in EAR_BOSSES:                  # cyl() takes a DIAMETER, so a RIM_FIT gap costs twice that
            ez = back.common(cyl(x, y, Z_OUT_BOT - 2, zb - RIM_FIT, max(1.0, RIM_EAR_R - 2 * RIM_FIT)))
            bridge_fit = ez if bridge_fit is None else bridge_fit.fuse(ez).removeSplitter()
        bridge_fit = back.common(bridge_fit).removeSplitter()
    else:
        band_f_fit, band_b_fit, bridge_fit = band_f, band_b, bridge
    rim_front = front.common(band_f_fit).removeSplitter()
    rim_back = back.common(band_b_fit).fuse(bridge_fit).removeSplitter()
    front = front.cut(band_f).removeSplitter()
    back = back.cut(band_b).cut(bridge).removeSplitter()
    App.Console.PrintMessage(f"Bioresonator handheld: edge rims {RIM_W:g} mm wide, front {RIM_FRONT_DEPTH:g} deep "
                             f"({len(rim_front.Solids)} piece), back {RIM_BACK_DEPTH:g} deep ({len(rim_back.Solids)} piece)\n")
    # RIM_FIT only works if makeOffset2D actually shrank the ring; that call fails quietly on some shapes
    # and would hand back an exact-fit rim.  The bands are what the rim is cut from, so compare those.
    for _rn, _fit, _full in (("front", band_f_fit, band_f), ("back", band_b_fit, band_b)):
        _pc = 100.0 * (1.0 - _fit.Volume / _full.Volume) if _full.Volume else 0.0
        _ok = "ok" if (RIM_FIT == 0 or _pc > 1.0) else "PROBLEM: the offset did not shrink it - rim is still exact-fit"
        App.Console.PrintMessage(f"Bioresonator handheld: {_rn} rim band {_fit.Volume:.0f} of {_full.Volume:.0f} mm^3, "
                                 f"{_pc:.1f}% taken off for clearance (RIM_FIT {RIM_FIT:g}) {_ok}\n")

o_back = add("Back_Shell", back, (0.15, 0.15, 0.17))
o_front = add("Front_Shell", front, (0.10, 0.45, 0.85), 0)
o_plunger = add("Button_Plunger", plunger, (0.9, 0.9, 0.9))
for rn, rs in (("Front_Rim", rim_front), ("Back_Rim", rim_back)):
    if rs is not None:
        add(rn, rs, (0.98, 0.82, 0.1))
    elif doc.getObject(rn) is not None:
        doc.removeObject(rn)
if logo_inlay is not None:
    o_inlay = add("Logo_Inlay", logo_inlay, (0.8, 0.95, 1.0), 40)
elif doc.getObject("Logo_Inlay") is not None:
    doc.removeObject("Logo_Inlay")
if doc.getObject("Display_reference") is not None:            # replaced by the detailed group
    doc.removeObject("Display_reference")
disp_grp = doc.getObject("Display_TFT") or doc.addObject("App::DocumentObjectGroup", "Display_TFT")
for nm, (shp, col, tr) in tft_parts.items():
    disp_grp.addObject(add(f"Disp_{nm}", shp, col, tr, fixed=True))
o_enc = add("Encoder_reference", enc, (0.7, 0.7, 0.72))
o_knob = add("Encoder_Knob_reference", knob, (0.13, 0.13, 0.15))
o_pc = add("PC_Window_reference", pc_sheet, (0.85, 0.95, 1.0), 60)
o_mdc = add("M12_Connector_reference", mdc, (0.75, 0.75, 0.78)) if MDC_ON else None
o_aux = add("Audio_Jack_reference", aux, (0.15, 0.15, 0.15))
if doc.getObject("RJ12_Keystone_reference") is not None:      # replaced by the 623K jack
    doc.removeObject("RJ12_Keystone_reference")
o_rj = add("RJ12_Jack_reference", rj, (0.85, 0.85, 0.82)) if RJ_ON else None
o_m12p = add("M12_Contacts_reference", m12_pins, GOLD, fixed=True) if MDC_ON else None
o_rjp = add("RJ12_Contacts_reference", rj_pins, GOLD, fixed=True) if RJ_ON else None
old = doc.getObject("Amplifier_TPA3118_reference")             # replaced by the decorated group
if old is not None and old.TypeId == "Part::Feature":
    doc.removeObject(old.Name)
amp_grp = doc.getObject("Amplifier_TPA3118") or doc.addObject("App::DocumentObjectGroup", "Amplifier_TPA3118")
for nm, (shp, col) in amp_parts.items():
    amp_grp.addObject(add(f"Amp_{nm}", shp, col, fixed=True))
o_bat = add("Battery_BT1_reference", bat, (0.85, 0.75, 0.2))
o_sup = add("Board_Screws_reference", sup, (0.95, 0.95, 0.95))
old = doc.getObject("Board_Supports_reference")                # the old HC-6 supports: replaced by the pillars
if old is not None and old.TypeId == "Part::Feature":
    doc.removeObject(old.Name)
o_pil = add("Board_Pillars_reference", pillar_ref, (0.85, 0.85, 0.3))

doc.recompute()
if doc.FileName:
    doc.save()
else:
    doc.saveAs(OUT_FCSTD)
# STEP / STL files: run export_handheld.py when the design is done

# report
ob = outer_face.BoundBox
print(f"Outer: {ob.XLength:.1f} wide (head) x {ob.YLength:.1f} long x {Z_OUT_TOP - Z_OUT_BOT:.1f} thick; "
      f"grip {2 * (gx + WALL):.1f} wide")
_skip = ([mdc, m12_pins] if not MDC_ON else []) + ([rj, rj_pins] if not RJ_ON else [])
def _keep(obj):
    return all(obj is not s for s in _skip)

checked = 0
for pn, ps in ((("Front", front), ("Back", back), ("Plunger", plunger), ("Display", disp), ("Encoder", enc),
               ("M12 connector", mdc), ("Audio jack", aux), ("RJ12 jack", rj),
               ("Amplifier", amp), ("Battery", bat)) if CHECK_FIT else ()):
    if not _keep(ps):
        continue
    for sol in board_shape.Solids:
        if not ps.BoundBox.intersect(sol.BoundBox):
            continue
        checked += 1
        v = ps.common(sol).Volume
        if v > 0.01:
            c = sol.BoundBox.Center
            msg = f"INTERFERENCE {pn} x board part at ({c.x:.1f}, {c.y:.1f}, {c.z:.1f}): {v:.2f} mm^3"
            print(msg)
            App.Console.PrintWarning(msg + "\n")
print(f"interference check: {checked} part pairs near the shell" if CHECK_FIT else "board-part interference check skipped (CHECK_FIT = 0)")
# loose parts against the case itself
for pn, ps in (("Encoder", enc), ("Knob", knob), ("Display", disp), ("Plunger", plunger), ("PC window", pc_sheet),
               ("M12 connector", mdc), ("Audio jack", aux), ("RJ12 jack", rj),
               ("Amplifier", amp), ("Battery", bat), ("Board screws", sup)):
    if not _keep(ps):
        continue
    for sn, ss in (("Front_Shell", front), ("Back_Shell", back)):
        v = ps.common(ss).Volume
        if v > 0.01:
            msg = f"INTERFERENCE {pn} x {sn}: {v:.2f} mm^3"
            print(msg)
            App.Console.PrintWarning(msg + "\n")   # shows in FreeCAD's Report view
for an, a_, bn, b_ in (("M12 connector", mdc, "Audio jack", aux), ("M12 connector", mdc, "RJ12 jack", rj),
                       ("Audio jack", aux, "RJ12 jack", rj), ("Display", disp, "RJ12 jack", rj),
                       ("Display", disp, "M12 connector", mdc), ("Display", disp, "Audio jack", aux),
                       ("Amplifier", amp, "Battery", bat), ("Amplifier", amp, "Display", disp),
                       ("Battery", bat, "Display", disp), ("Amplifier", amp, "M12 connector", mdc),
                       ("Amplifier", amp, "Audio jack", aux), ("Amplifier", amp, "RJ12 jack", rj),
                       ("Battery", bat, "RJ12 jack", rj), ("Battery", bat, "M12 connector", mdc),
                       ("Board screws", sup, "Amplifier", amp), ("Board screws", sup, "Battery", bat)):
    if not (_keep(a_) and _keep(b_)):
        continue
    v = a_.common(b_).Volume
    if v > 0.01:
        msg = f"INTERFERENCE {an} x {bn}: {v:.2f} mm^3"
        print(msg); App.Console.PrintWarning(msg + "\n")
# printable parts must be one piece each, and the halves must not overlap
for nm, sh in (("Front_Shell", front), ("Back_Shell", back), ("Button_Plunger", plunger),
               ("Logo_Inlay", logo_inlay), ("Front_Rim", rim_front), ("Back_Rim", rim_back)):
    n_pieces = len(sh.Solids) if sh is not None else 1
    if nm == "Front_Shell" and logo_inlay is not None:     # the letter counters are islands, held by the clear layer
        wb = logo_inlay.BoundBox
        n_pieces -= sum(1 for s in sh.Solids if wb.isInside(s.BoundBox))
        if n_pieces < 1:
            n_pieces = 1
    if n_pieces != 1:
        msg = f"WARNING: {nm} is {len(sh.Solids)} separate pieces - would print loose\n"
        print(msg, end=""); App.Console.PrintError(msg)
v = front.common(back).Volume
if v > 0.01:
    msg = f"INTERFERENCE Front_Shell x Back_Shell: {v:.2f} mm^3"
    print(msg); App.Console.PrintWarning(msg + "\n")
# Are the solids we just built actually sound?  isValid(), isClosed() and "1 solid" all pass on a shell whose
# own faces cross each other - that is how the logo letters' self-intersecting offset got as far as the
# slicer, which resolved inside from outside differently layer by layer and printed holes and blobs.  Only
# the BOP check sees it: this is Part -> Check geometry with "Run BOP check" ticked, which is not the default.
bad_geom = 0
for nm, sh in ((("Front_Shell", front), ("Back_Shell", back), ("Button_Plunger", plunger),
                ("Logo_Inlay", logo_inlay), ("Front_Rim", rim_front), ("Back_Rim", rim_back))
               if CHECK_GEOM else ()):
    if sh is None:
        continue
    try:
        sh.check(True)
    except Exception as exc:
        bad_geom += 1
        msg = (f"WARNING: {nm} fails the geometry check with {str(exc).count('Error in')} BOP error(s)"
               f" - fix it before exporting, a plate sliced from this prints holes\n")
        print(msg, end=""); App.Console.PrintError(msg)
print(f"geometry check: {bad_geom} of the printed parts have BOP errors" if CHECK_GEOM
      else "geometry check skipped (CHECK_GEOM = 0)")
print(f"Screw boss fins: {n_fins} triangle fins ({GUSSET_L:g} long x {GUSSET_H:g} high x {GUSSET_T:g} thick) at the base of {len(HEAD_BOSSES + EAR_BOSSES)} bosses" if GUSSET_ON else "Screw boss fins: off")
if RJ_ON:
    print(f"RJ12 jack: front face {'flush with' if RJ_FACE_OUT < 0.05 else str(round(RJ_FACE_OUT, 2)) + ' mm out of'} the end wall; {rj_collar_note}; wall slot {RJ_SLOT_W:.2f} x {RJ_SLOT_H:.2f} mm")
summary = (f"Bioresonator handheld: done - {ob.XLength:.1f} x {ob.YLength:.1f} x {Z_OUT_TOP - Z_OUT_BOT:.1f} mm, "
           f"grip {2 * (gx + WALL):.1f} mm, saved {doc.FileName}")
App.Console.PrintMessage(summary + "\n")
print("done")
