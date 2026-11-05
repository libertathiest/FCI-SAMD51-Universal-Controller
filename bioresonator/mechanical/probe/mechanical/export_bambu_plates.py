# Bioresonance probe -> Bambu Studio plates.  Writes next to BioResonance-Probe.FCStd:
#   BioResonance-Probe-Halves-Black-PLA.3mf   both halves, split face on the bed
#   BioResonance-Probe-Small-Black-PLA.3mf    shaft foot and the 8 mm tip
# The four TPU damper pads are NOT here: the reference project's filaments are PLA Silk+, PLA Matte,
# Generic PLA and PETG Translucent, with no TPU, so a plate built from it would point at the wrong
# material.  Slice BioResonance-Probe_Damper_Pads_print.step by hand with TPU selected, or save a TPU
# project out of Studio and point REF_PROJECT at it.
#
# Orientation here is a rotation about an axis, not the cases' flip: the halves print split-face-down,
# which is 90 degrees about Y, one each way.
#
# This is the cases' export_bambu_plates.py with the probe's parts.  The machinery and the reasoning
# behind it - why these are Bambu PROJECT files rather than bare meshes, and what the Application tag
# has to say for the profile to load - are recorded there.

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
TOWER_W = 35.0                  # prime_tower_width in the profile; the brim adds 3 all round
TOWER_BAND = 47.0               # bed strip kept clear at the FRONT for the prime tower, mm.
# A two-filament plate needs a tower, and two shells already take 203 x 186 of a 256 mm bed: Studio put the
# tower at (15.8, 35.1), straight through the front shell, and the slice failed with "Conflicts of gcode
# paths ... at layer 1 (WipeTower <-> Front_Shell)".  So the objects move back by half this band and the
# tower is placed in it, rather than left where the profile happens to put it.
BED = (256.0, 256.0)            # A1 bed, mm.  A project's coordinates start at the bed's front left
                                # corner, not its centre, so every part is moved over by half of this.
REF_PROJECT = os.path.join("..", "..", "..", "..", "FCI-controller", "mechanical", "enclosure-handheld",
                           "FCI-Handheld.3mf")   # a project saved from Bambu Studio (see the note above)

doc = App.ActiveDocument
if doc is None or doc.getObject("Probe_Half_R") is None:
    try:
        here = os.path.dirname(os.path.abspath(__file__))
    except NameError:
        here = os.path.expanduser(
            "~/Documents/FCI-SAMD51-Universal-Controller/bioresonator/mechanical/probe/mechanical")
    doc = App.openDocument(os.path.join(here, "BioResonance-Probe.FCStd"))
out = os.path.dirname(doc.FileName)

# (plate, supports, objects); object = (rotation, parts); rotation = (axis, degrees) or None;
# part = (name, filament slot).
PLATES = (("Halves-Black-PLA", True, (
               ((V(0, 1, 0),  90.0), (("Probe_Half_L", 3),)),    # split face normal +X -> down
               ((V(0, 1, 0), -90.0), (("Probe_Half_R", 3),)),    # split face normal -X -> down
           )),
          ("Small-Black-PLA", False, (
               (None, (("Shaft_Foot", 3),)),                     # flange already lowest
               (None, (("Tip_Overlay_8mm", 3),)),                # plug end already lowest
           )))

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


def model_xml(objects, app):
    """3D/3dmodel.model.

    Each PART is an <object> carrying a mesh; each printed OBJECT is a second <object> that lists those
    meshes as <components>, and the build item points at that one.  That is how Bambu writes a multi-part
    object, and it is what lets the parts of one object carry different filaments."""
    x = ['<?xml version="1.0" encoding="UTF-8"?>',
         '<model unit="millimeter" xml:lang="en-US"'
         ' xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"'
         ' xmlns:BambuStudio="http://schemas.bambulab.com/package/2021"'
         ' xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06">',
         f' <metadata name="Application">{app or "FreeCAD"}</metadata>',
         ' <metadata name="BambuStudio:3mfVersion">1</metadata>',
         ' <metadata name="Origin">FreeCAD export_bambu_plates.py (probe)</metadata>',
         f' <metadata name="CreationDate">{datetime.date.today():%Y-%m-%d}</metadata>',
         ' <resources>']
    oid = 0
    containers = []
    for _name, parts in objects:
        ids = []
        for _pn, _fil, msh in parts:
            oid += 1
            ids.append(oid)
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
        oid += 1
        containers.append(oid)
        x.append(f'  <object id="{oid}" type="model">')
        x.append('   <components>')
        x += [f'    <component objectid="{i}" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>' for i in ids]
        x.append('   </components>')
        x.append('  </object>')
    x.append(' </resources>')
    x.append(' <build>')
    for cid in containers:
        x.append(f'  <item objectid="{cid}" printable="1" transform="1 0 0 0 1 0 0 0 1'
                 f' {BED[0] / 2:.6f} {BED[1] / 2:.6f} 0"/>')
    x.append(' </build>')
    x.append('</model>')
    return "\n".join(x) + "\n", containers


def settings_xml(plate, objects, containers):
    """Metadata/model_settings.config: the names, a filament per PART, and the plate they sit on."""
    x = ['<?xml version="1.0" encoding="UTF-8"?>', '<config>']
    for (name, parts), cid in zip(objects, containers):
        x += [f'  <object id="{cid}">',
              f'    <metadata key="name" value="{escape(name)}"/>',
              f'    <metadata key="extruder" value="{parts[0][1]}"/>']
        for pid, (pn, fil, msh) in enumerate(parts, 1):
            x += [f'    <part id="{pid}" subtype="normal_part">',
                  f'      <metadata key="name" value="{escape(pn)}"/>',
                  '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>',
                  f'      <metadata key="extruder" value="{fil}"/>',
                  f'      <mesh_stat face_count="{msh.CountFacets}" edges_fixed="0" degenerate_facets="0"'
                  ' facets_removed="0" facets_reversed="0" backwards_edges="0"/>',
                  '    </part>']
        x.append('  </object>')
    x += ['  <plate>',
          '    <metadata key="plater_id" value="1"/>',
          f'    <metadata key="plater_name" value="{escape(plate)}"/>',
          '    <metadata key="locked" value="false"/>']
    for cid in containers:
        x += ['    <model_instance>',
              f'      <metadata key="object_id" value="{cid}"/>',
              '      <metadata key="instance_id" value="0"/>',
              '    </model_instance>']
    x += ['  </plate>', '</config>']
    return "\n".join(x) + "\n"


# Supports stand anywhere, not only on the plate.  Build-plate-only left the side case tabs with
# nothing under them - Studio said so ("Front_Shell has 2 overhang region(s) that could not get
# support") and they fell off the print.  Those tabs overhang the shell itself, so the support has to
# be allowed to rest on the model to reach them; the contact marks land inside the case.
SUPPORT_KEYS = {"enable_support": "1", "support_type": "tree(auto)"}
# tree, not the cases' normal: the probe half was printed this way on 2026-10-23 and the towers under
# the arched roof came away cleanly.  The cavity is deep, and grid support would fill it.
# normal, not tree.  The side case tabs - four of them, 102 mm^2 each at x +-34, y 19 and 46.5, sitting
# 15.7 mm up the face-down shell - are isolated overhangs with nothing under them, and tree(auto) would
# not reach: Studio reported "2 overhang region(s) that could not get support" and generated 0.06 g,
# and the tabs came away on the print.  Grid support finds them.


def with_supports(profile):
    """The reference profile with supports switched on, build-plate-only.

    The profile already carries support_type 'tree(auto)' and support_threshold_angle '30', so these are
    the only two keys that differ from it.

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


def with_tower(profile, spot):
    """The profile with the prime tower moved to the strip the layout kept clear."""
    try:
        prof = json.loads(profile)
    except ValueError:
        return profile
    for key, val in (("wipe_tower_x", spot[0]), ("wipe_tower_y", spot[1])):
        cur = prof.get(key)
        prof[key] = ([f"{val:.4f}"] + list(cur[1:])) if isinstance(cur, list) and cur else f"{val:.4f}"
    return json.dumps(prof, indent=4).encode()


def write_project(path, plate, objects, supports=False, spot=None):
    """The 3MF itself.  Returns whether it carries the project profile."""
    profile = ref_member("Metadata/project_settings.config")
    app = ref_application() if profile else None
    if profile and supports:
        profile = with_supports(profile)
    if profile and spot:
        profile = with_tower(profile, spot)
    model, containers = model_xml(objects, app)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", CONTENT_TYPES)
        z.writestr("_rels/.rels", RELS)
        z.writestr("3D/3dmodel.model", model)
        z.writestr("Metadata/model_settings.config", settings_xml(plate, objects, containers))
        z.writestr("Metadata/slice_info.config", SLICE_INFO)
        if profile:
            z.writestr("Metadata/project_settings.config", profile)
    return bool(profile and app)


def shape_of(name):
    o = doc.getObject(name)
    if o is None:
        raise RuntimeError(f"{name} missing - run build_probe.py first")
    return o.Shape.copy()


def united(boxes):
    b = boxes[0]
    for o in boxes[1:]:
        b = b.united(o)
    return b


def tower_spot(objects):
    """Where the prime tower goes, and how far the objects move back to make room.

    Only for a plate that prints more than one filament - a single-colour plate needs no tower and keeps
    the whole bed."""
    slots = {fil for _rot, parts in objects for _n, fil in parts}
    if len(slots) < 2:
        return 0.0, None
    return TOWER_BAND / 2.0, (BED[0] / 2 - TOWER_W / 2, (TOWER_BAND - TOWER_W) / 2)


def ready_object(rot, parts):
    """One printed object: its parts rotated print-side-down and dropped to z = 0 AS A GROUP.

    The group matters.  Flipping or dropping each part on its own centre would slide the rim off its
    shell; shell and rim only mate because they keep the one transform between them."""
    shapes = [[n, fil, shape_of(n)] for n, fil in parts]
    bb = united([s.BoundBox for _, _, s in shapes])
    if rot:
        axis, deg = rot
        c = V(bb.Center.x, bb.Center.y, bb.Center.z)
        for e in shapes:
            e[2].rotate(c, axis, deg)
        bb = united([s.BoundBox for _, _, s in shapes])
    mv = V(-bb.Center.x, -bb.Center.y, -bb.ZMin)
    for e in shapes:
        e[2].translate(mv)
    return shapes, united([s.BoundBox for _, _, s in shapes])


def meshed(name, shape):
    msh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=DEV, AngularDeflection=0.15, Relative=False)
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
    return msh, before


for plate, supports, objects in PLATES:
    dy, spot = tower_spot(objects)
    built = [ready_object(rot, parts) for rot, parts in objects]
    widths = [bb.XLength for _, bb in built]
    total = sum(widths) + GAP * (len(built) - 1)
    x = -total / 2
    out_objects = []
    for shapes, bb in built:
        dx = x + bb.XLength / 2
        for e in shapes:
            e[2].translate(V(dx, dy, 0))        # dy keeps the front strip clear for the tower
        x += bb.XLength + GAP
        meshes = []
        for n, fil, s in shapes:
            msh, before = meshed(n, s)
            meshes.append([n, fil, msh, before])
        # Drop on to the bed from the MESH, not the shape: OCC's bounding box disagreed with the
        # tessellation and left the FCI front shell floating 0.5 mm over the plate.  One shift for the
        # whole object, from its lowest part, or the rim and its shell part company.
        dz = min(m.BoundBox.ZMin for _, _, m, _ in meshes)
        for e in meshes:
            e[2].translate(0, 0, -dz)
        for n, fil, msh, before in meshes:
            b = msh.BoundBox
            state = "solid" if msh.isSolid() else "NOT a closed solid"
            print(f"PLATE {plate}: {n:12s} filament {fil}  {b.XLength:6.1f} x {b.YLength:6.1f} x "
                  f"{b.ZLength:5.1f} mm, {before[0]} -> {msh.CountFacets} facets, non-manifold "
                  f"{before[1]} -> {msh.hasNonManifolds()}, self-intersecting {before[2]} -> "
                  f"{msh.hasSelfIntersections()}, {msh.countComponents()} shell(s), {state}", flush=True)
            # A plate that is not a closed solid slices into guesswork.  Never write one.
            if not msh.isSolid() or msh.hasSelfIntersections():
                raise RuntimeError(f"{n}: {state}, {len(msh.getSelfIntersections())} self-intersecting "
                                   f"pairs, {msh.countComponents()} shell(s) - refusing to export")
        out_objects.append((meshes[0][0], [(n, fil, m) for n, fil, m, _ in meshes]))
    f = os.path.join(out, f"BioResonance-Probe-{plate}.3mf")
    as_project = write_project(f, plate, out_objects, supports, spot)
    bbs = [m.BoundBox for _, parts in out_objects for _, _, m in parts]   # after the layout, not before
    slots = ", ".join(str(fil) for _, parts in out_objects for _, fil, _ in parts)
    print(f"PLATE {plate}: {len(out_objects)} object(s), footprint "
          f"{max(b.XMax for b in bbs) - min(b.XMin for b in bbs):.0f} x "
          f"{max(b.YMax for b in bbs) - min(b.YMin for b in bbs):.0f} mm, filament slots {slots}, "
          f"{'supports on, ' if supports else ''}"
          f"{'tower at (%.0f, %.0f), objects back %.0f, ' % (spot[0], spot[1], dy) if spot else ''}"
          f"{'project profile from ' + REF_PROJECT if as_project else 'PLAIN MODEL: no usable ' + REF_PROJECT}"
          f" -> {f} ({os.path.getsize(f) / 1e6:.1f} MB)", flush=True)
print("PLATE done", flush=True)
