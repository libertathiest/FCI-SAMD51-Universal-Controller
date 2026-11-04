# BioResonator handheld -> Bambu Studio plates.  Writes three 3MF files next to BioResonator-Handheld.FCStd:
#   BioResonator-Handheld-Shells-Black-PLA.3mf   front shell (face-down) + back shell (floor-down)
#   BioResonator-Handheld-Rims-Yellow-PLA.3mf    front rim + back rim, each mating-face down
#   BioResonator-Handheld-Inlay-Clear-PETG.3mf   the logo insert, letters up (clear PETG over the status LED)
# No plunger.  The first two are PLA and the third is a different material again, but they would stay on
# separate plates regardless: two objects of different filaments on one plate means a tool change on every
# layer they share, and the purge costs more than the rims weigh.
# Each part is rotated print-side-down, dropped to z = 0 and spread out on the bed.
#
# This is the FCI handheld's export_bambu_plates.py with this case's part list.  The machinery is the same
# and the reasoning behind it is recorded there; the two differences are below.
#
# These are Bambu PROJECT files, not bare meshes.  FreeCAD's own 3MF export writes only
# 3D/3dmodel.model, and Studio answers that with "The 3mf file has invalid config, load geometry
# data only" every time, throwing away the part names and the print profile with it.  The reason is
# one line in Studio's importer (bbs_3mf.cpp, _handle_end_metadata): it reads the project config
# ONLY if the model's <metadata name="Application"> starts with "BambuStudio-" and a parseable
# version.  Anything else sets dont_load_config, the config comes back empty, and Plater.cpp then
# fails both is_bbl_vendor_config and check_project_config and shows the dialog.  So the zip is
# written here: that tag plus the project's own settings, copied from REF_PROJECT.
#
# REF_PROJECT is the FCI handheld's project, not one of this case's own: there is no BioResonator project
# saved out of Studio yet, and the profile wanted is the same one either way - same A1, same nozzle, same
# filaments.  Save a project from Studio here and point REF_PROJECT at it to make the profile this case's own.
# If REF_PROJECT cannot be read the file is still written, honestly tagged as FreeCAD's, and Studio goes
# back to asking.

import datetime
import json
import os
import zipfile
from xml.sax.saxutils import escape

import FreeCAD as App
import MeshPart

V = App.Vector
DEV = 0.02                      # mesh deviation, mm
SPECK = 10                      # drop loose shells smaller than this many facets (tessellation crumbs)
GAP = 12.0                      # space between parts on the bed
BED = (256.0, 256.0)            # A1 bed, mm.  A project's coordinates start at the bed's front left
                                # corner, not its centre, so every part is moved over by half of this.
REF_PROJECT = os.path.join("..", "..", "FCI-controller", "mechanical", "enclosure-handheld",
                           "FCI-Handheld.3mf")   # a project saved from Bambu Studio (see the note above)

doc = App.ActiveDocument
if doc is None or doc.getObject("Back_Shell") is None:
    try:
        here = os.path.dirname(os.path.abspath(__file__))
    except NameError:
        here = os.path.expanduser(
            "~/Documents/FCI-SAMD51-Universal-Controller/bioresonator/mechanical")
    doc = App.openDocument(os.path.join(here, "BioResonator-Handheld.FCStd"))
out = os.path.dirname(doc.FileName)

# (object, flip): flip = turn 180 degrees about X so the printed-down face ends up on the bed.
# The front shell and its rim print face-down; the back shell and its rim sit floor-down as modelled.
# The last number is the filament slot the plate's parts are assigned to.
# Every one of these cases is built the same way: the shells black, the rims yellow silk, the logo
# inlay clear PETG (its own print run).  The number here is NOT an AMS slot - it is the index into the
# PROJECT's filament list, the one copied in from REF_PROJECT, which Studio writes as each object's
# 'extruder'.  That list is 1 PLA Silk+ amber, 2 PLA Matte red, 3 Generic PLA black, 4 PETG
# Translucent, so black is 3, yellow silk is 1 and clear PETG is 4.  Studio maps those onto the AMS
# itself at print time (filament_map, 'Auto For Flush'), by material and colour.
# What does break the mapping is Sync info: it REPLACES the project's filament list with whatever the
# printer currently holds, while each object keeps pointing at its index, so index 3 stops being black.
# Re-open the plate rather than syncing it, or re-pick the filament per object afterwards.
# The last item says whether the plate is written with supports on.  Only the shells need them, and only
# for the back shell: the back rim's ear zone hands the shell's bottom 1.5 mm to the rim across a disc
# centred on each grip-ear screw pillar, so the pillar starts 3 mm up in mid-air and Studio reports a
# floating cantilever.  Build-plate-only tree supports cost 1.2 g and eight minutes and land on the faces
# the rim covers, so nothing shows.  The geometry is the real culprit - the same ear zone is what bridges
# the rim's gap at the grip transition, so it cannot simply be cut away - and this is the stopgap.
PLATES = (("Shells-Black-PLA",  (("Front_Shell", True), ("Back_Shell", False)), 3, True),
          # Both rims print mating-face DOWN, which is the opposite way up from their shells.  A rim is the
          # outer band of the face, so the side that was against the bed carries FACE_FILLET / BACK_FILLET:
          # laid that way the front rim meets the plate on a rounded edge and its first layer is 208 mm^2
          # over a 500 mm perimeter - one extrusion wide, which lifted and printed as loose thread.  Turned
          # over it starts at 904 mm^2 and stays flat (898, 858 on the layers above).  The back rim gains
          # the same way, 626 -> 921.  The cost is that the visible outer face is a top surface rather than
          # a plate surface; on textured PEI that is no loss.
          ("Rims-Yellow-PLA",   (("Front_Rim", False),  ("Back_Rim", True)),    1, False),
          # The inlay is the one part that does NOT print face-down.  As modelled the plate lies flat on
          # the bed with the letters standing up, so every face is supported: the retaining bead shares
          # the first layer with the plate.  Flipped, the plate would bridge off 20 separate letter tops.
          # The cost is that the letter faces are top layers rather than plate-smooth - polish them if
          # the light looks cloudy.
          ("Inlay-Clear-PETG",  (("Logo_Inlay", False),),                       4, False))

CONTENT_TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
 <Default Extension="png" ContentType="image/png"/>
</Types>
"""

RELS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel0"\
 Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""

SLICE_INFO = """<?xml version="1.0" encoding="UTF-8"?>
<config>
  <header>
    <header_item key="X-BBL-Client-Type" value="slicer"/>
  </header>
</config>
"""


def ref_member(member):
    """One file out of the reference project, or None if there is no usable reference."""
    path = os.path.join(out, REF_PROJECT)
    if not os.path.exists(path):
        return None
    try:
        with zipfile.ZipFile(path) as z:
            return z.read(member)
    except (KeyError, OSError, zipfile.BadZipFile):
        return None


def ref_application():
    """The reference project's generator tag, e.g. BambuStudio-02.08.02.61 - the key to the config."""
    model = ref_member("3D/3dmodel.model")
    if not model:
        return None
    import re
    m = re.search(r'<metadata name="Application">(BambuStudio-[^<]+)</metadata>', model.decode())
    return m.group(1) if m else None


def model_xml(items, app):
    """3D/3dmodel.model: one object per part, placed on the bed by its build item."""
    x = ['<?xml version="1.0" encoding="UTF-8"?>',
         '<model unit="millimeter" xml:lang="en-US"'
         ' xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"'
         ' xmlns:BambuStudio="http://schemas.bambulab.com/package/2021"'
         ' xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06">',
         f' <metadata name="Application">{app or "FreeCAD"}</metadata>',
         ' <metadata name="BambuStudio:3mfVersion">1</metadata>',
         ' <metadata name="Origin">FreeCAD export_bambu_plates.py (bioresonator)</metadata>',
         f' <metadata name="CreationDate">{datetime.date.today():%Y-%m-%d}</metadata>',
         ' <resources>']
    for oid, (_, msh) in enumerate(items, 1):
        pts, facets = msh.Topology
        x.append(f'  <object id="{oid}" type="model">')
        x.append('   <mesh>')
        x.append('    <vertices>')
        x += [f'     <vertex x="{p.x:.6f}" y="{p.y:.6f}" z="{p.z:.6f}"/>' for p in pts]
        x.append('    </vertices>')
        x.append('    <triangles>')
        x += [f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in facets]
        x.append('    </triangles>')
        x.append('   </mesh>')
        x.append('  </object>')
    x.append(' </resources>')
    x.append(' <build>')
    for oid in range(1, len(items) + 1):
        x.append(f'  <item objectid="{oid}" printable="1" transform="1 0 0 0 1 0 0 0 1'
                 f' {BED[0] / 2:.6f} {BED[1] / 2:.6f} 0"/>')
    x.append(' </build>')
    x.append('</model>')
    return "\n".join(x) + "\n"


def settings_xml(plate, items, filament):
    """Metadata/model_settings.config: the names, the filament slot and the plate they sit on."""
    x = ['<?xml version="1.0" encoding="UTF-8"?>', '<config>']
    for oid, (name, msh) in enumerate(items, 1):
        n = escape(name)
        x += [f'  <object id="{oid}">',
              f'    <metadata key="name" value="{n}"/>',
              f'    <metadata key="extruder" value="{filament}"/>',
              '    <part id="1" subtype="normal_part">',
              f'      <metadata key="name" value="{n}"/>',
              '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>',
              f'      <mesh_stat face_count="{msh.CountFacets}" edges_fixed="0" degenerate_facets="0"'
              ' facets_removed="0" facets_reversed="0" backwards_edges="0"/>',
              '    </part>',
              '  </object>']
    x += ['  <plate>',
          '    <metadata key="plater_id" value="1"/>',
          f'    <metadata key="plater_name" value="{escape(plate)}"/>',
          '    <metadata key="locked" value="false"/>']
    for oid in range(1, len(items) + 1):
        x += ['    <model_instance>',
              f'      <metadata key="object_id" value="{oid}"/>',
              '      <metadata key="instance_id" value="0"/>',
              '    </model_instance>']
    x += ['  </plate>', '</config>']
    return "\n".join(x) + "\n"


SUPPORT_KEYS = {"enable_support": "1", "support_on_build_plate_only": "1"}


def with_supports(profile):
    """The reference profile with supports switched on, build-plate-only.

    The profile already carries support_type 'tree(auto)' and support_threshold_angle '30', so these are
    the only two keys that differ from it - the two ticked by hand in Studio's Support tab.

    Setting them is not enough on its own.  Studio keeps 'different_settings_to_system', a list whose first
    entry names the process settings that differ from the named system preset (print_settings_id, here
    '0.20mm Standard @BBL A1'), and on load it takes anything NOT named there from that preset instead of
    from this file.  Written without it, the file says enable_support 1 and Studio shows the box unticked.
    So the keys are added to that list as well."""
    try:
        prof = json.loads(profile)
    except ValueError:
        return profile                      # not JSON after all: hand it on untouched rather than guess
    prof.update(SUPPORT_KEYS)
    diff = prof.get("different_settings_to_system")
    if isinstance(diff, list) and diff:     # [0] is the process; the rest are the filaments and the printer
        named = [k for k in str(diff[0]).split(";") if k]
        named += [k for k in SUPPORT_KEYS if k not in named]
        diff[0] = ";".join(named)
        prof["different_settings_to_system"] = diff
    return json.dumps(prof, indent=4).encode()


def write_project(path, plate, items, filament, supports=False):
    """The 3MF itself.  Returns whether it carries the project profile."""
    profile = ref_member("Metadata/project_settings.config")
    app = ref_application() if profile else None
    if profile and supports:
        profile = with_supports(profile)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", CONTENT_TYPES)
        z.writestr("_rels/.rels", RELS)
        z.writestr("3D/3dmodel.model", model_xml(items, app))
        z.writestr("Metadata/model_settings.config", settings_xml(plate, items, filament))
        z.writestr("Metadata/slice_info.config", SLICE_INFO)
        if profile:
            z.writestr("Metadata/project_settings.config", profile)
    return bool(profile and app)


def ready(name, flip):
    """Shape rotated print-side-down and dropped onto z = 0, centred on the origin in XY."""
    o = doc.getObject(name)
    if o is None:
        raise RuntimeError(f"{name} missing - run build_bioresonator.py first")
    s = o.Shape.copy()
    if flip:
        s.rotate(s.BoundBox.Center, V(1, 0, 0), 180)
    b = s.BoundBox
    s.translate(V(-b.Center.x, -b.Center.y, -b.ZMin))
    return s


for plate, parts, filament, supports in PLATES:
    shapes = [(n, ready(n, f)) for n, f in parts]
    widths = [s.BoundBox.XLength for _, s in shapes]
    total = sum(widths) + GAP * (len(shapes) - 1)
    x = -total / 2
    items = []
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
        # tessellation and left the FCI front shell floating 0.5 mm over the plate.
        msh.translate(0, 0, -msh.BoundBox.ZMin)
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
        items.append((n, msh))
    f = os.path.join(out, f"BioResonator-Handheld-{plate}.3mf")
    as_project = write_project(f, plate, items, filament, supports)
    bb = [s.BoundBox for _, s in shapes]
    print(f"PLATE {plate}: footprint {max(b.XMax for b in bb) - min(b.XMin for b in bb):.0f} x "
          f"{max(b.YMax for b in bb) - min(b.YMin for b in bb):.0f} mm, filament slot {filament}, "
          f"{'supports on, ' if supports else ''}"
          f"{'project profile from ' + REF_PROJECT if as_project else 'PLAIN MODEL: no usable ' + REF_PROJECT}"
          f" -> {f} ({os.path.getsize(f) / 1e6:.1f} MB)", flush=True)
print("PLATE done", flush=True)
