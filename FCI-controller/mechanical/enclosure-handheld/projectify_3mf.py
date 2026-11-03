# Turn a plain 3MF into a Bambu Studio project, in place.
#
#   python3 projectify_3mf.py FCI_display_coupon.3mf [more.3mf ...] [--ref FCI-Handheld.3mf]
#
# A 3MF written by FreeCAD (or anything else) carries geometry and nothing more, and Studio meets
# it with "The 3mf file has invalid config, load geometry data only" every time it is opened.  The
# reason is one line in Studio's importer (bbs_3mf.cpp, _handle_end_metadata): it reads the project
# config ONLY when the model's <metadata name="Application"> starts with "BambuStudio-" followed by
# a parseable version.  Anything else sets dont_load_config, the config comes back empty, and
# Plater.cpp then fails both is_bbl_vendor_config (no printer_model) and check_project_config (no
# nozzle_diameter) and puts the dialog up.
#
# So this adds what Studio looks for: that tag, the object names the file already carries, a plate,
# and the print profile copied out of a reference project the user saved from Studio.  Nothing is
# invented - the tag and the profile both come out of that file.  A file that is already a project
# is left alone, and so is one with no reference to copy from.
#
# The parts are also put on the bed.  An imported model gets auto-arranged by Studio, but a
# project's positions are taken literally.  Some of these files are modelled around the origin and
# some already carry a centring transform, so the shift is measured through the build items, after
# the transform - measuring the raw meshes instead moves the centred ones another half-bed over.
#
# Objects can be components of other objects: the build item often points at a container object
# whose components are the meshes (Display_coupon_with_gasket is one).  Those are followed, so the
# bounding box is of what is actually placed, and the container's components become the parts of
# one Studio object, which is how Studio itself writes a multi-part object.
#
# This is the same thing export_bambu_plates.py does for the handheld plates; it exists separately
# for the one-off files that were exported by hand rather than built by a script.

import datetime
import os
import re
import shutil
import sys
import zipfile
from xml.sax.saxutils import escape

BED = (256.0, 256.0)            # A1 bed, mm
DEFAULT_REF = "FCI-Handheld.3mf"
IDENTITY = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]

VERTEX = re.compile(r'<vertex x="([-\d.eE+]+)" y="([-\d.eE+]+)" z="([-\d.eE+]+)"')
OBJECT = re.compile(r'<object id="(\d+)"([^>]*)>')
COMPONENT = re.compile(r'<component ([^>]*)/>')
NAME_ATTR = re.compile(r'name="([^"]*)"')
OBJECTID = re.compile(r'objectid="(\d+)"')
TRANSFORM = re.compile(r'transform="([^"]*)"')
ITEM = re.compile(r'<item ([^>]*)/>')
MODEL_OPEN = re.compile(r'<model\b[^>]*>')


def matrix_of(attrs):
    t = TRANSFORM.search(attrs)
    return [float(x) for x in t.group(1).split()] if t else list(IDENTITY)


def placed(corner, v):
    """A corner through a 3MF transform (row-major 3x3, then the translation)."""
    x, y, z = corner
    return (v[0] * x + v[3] * y + v[6] * z + v[9],
            v[1] * x + v[4] * y + v[7] * z + v[10],
            v[2] * x + v[5] * y + v[8] * z + v[11])


def parse_objects(model):
    """{id: {name, corners, parts}} - parts are (child id, child name) for a component object."""
    objs = {}
    starts = [m.start() for m in OBJECT.finditer(model)] + [len(model)]
    for i, m in enumerate(OBJECT.finditer(model)):
        oid, attrs = m.group(1), m.group(2)
        chunk = model[starts[i]:starts[i + 1]]
        name = NAME_ATTR.search(attrs)
        xs, ys, zs = [], [], []
        for v in VERTEX.finditer(chunk):
            xs.append(float(v.group(1))); ys.append(float(v.group(2))); zs.append(float(v.group(3)))
        corners = ([(x, y, z) for x in (min(xs), max(xs))
                    for y in (min(ys), max(ys)) for z in (min(zs), max(zs))] if xs else [])
        comps = [(OBJECTID.search(c).group(1), matrix_of(c))
                 for c in COMPONENT.findall(chunk) if OBJECTID.search(c)]
        objs[oid] = {"name": name.group(1) if name else f"object_{oid}",
                     "corners": corners, "comps": comps}
    return objs


def corners_of(oid, objs, seen=None):
    """Every corner an object puts on the bed, following components."""
    seen = seen or set()
    if oid in seen or oid not in objs:
        return []
    seen = seen | {oid}
    o = objs[oid]
    out = list(o["corners"])
    for cid, mat in o["comps"]:
        out += [placed(c, mat) for c in corners_of(cid, objs, seen)]
    return out


def parts_of(oid, objs):
    """The names Studio should show under one object: its components, or the object itself."""
    o = objs.get(oid, {})
    if o.get("comps"):
        return [objs[c]["name"] for c, _ in o["comps"] if c in objs] or [o.get("name", oid)]
    return [o.get("name", oid)]


def ref_parts(ref_path):
    """(Application tag, project_settings, slice_info) out of a project saved from Studio."""
    with zipfile.ZipFile(ref_path) as z:
        model = z.read("3D/3dmodel.model").decode("utf-8", "replace")
        app = re.search(r'<metadata name="Application">(BambuStudio-[^<]+)</metadata>', model)
        if not app:
            return None, None, None
        try:
            info = z.read("Metadata/slice_info.config")
        except KeyError:
            info = None
        return app.group(1), z.read("Metadata/project_settings.config"), info


def settings_xml(plate_name, placed_ids, objs):
    x = ['<?xml version="1.0" encoding="UTF-8"?>', "<config>"]
    for oid in placed_ids:
        x.append(f'  <object id="{oid}">')
        x.append(f'    <metadata key="name" value="{escape(objs[oid]["name"])}"/>')
        x.append('    <metadata key="extruder" value="1"/>')
        for pid, pname in enumerate(parts_of(oid, objs), 1):
            x += [f'    <part id="{pid}" subtype="normal_part">',
                  f'      <metadata key="name" value="{escape(pname)}"/>',
                  '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>',
                  "    </part>"]
        x.append("  </object>")
    x += ["  <plate>", '    <metadata key="plater_id" value="1"/>',
          f'    <metadata key="plater_name" value="{escape(plate_name)}"/>',
          '    <metadata key="locked" value="false"/>']
    for oid in placed_ids:
        x += ["    <model_instance>", f'      <metadata key="object_id" value="{oid}"/>',
              '      <metadata key="instance_id" value="0"/>', "    </model_instance>"]
    x += ["  </plate>", "</config>"]
    return "\n".join(x) + "\n"


def projectify(path, app, profile, slice_info):
    if not os.path.exists(path):
        return f"{os.path.basename(path)}: not found at {path}"
    with zipfile.ZipFile(path) as z:
        model = z.read("3D/3dmodel.model").decode("utf-8", "replace")
        keep = {n: z.read(n) for n in z.namelist() if n != "3D/3dmodel.model"}
    if '<metadata name="Application">BambuStudio-' in model:
        return f"{os.path.basename(path)}: already a project, left alone"

    objs = parse_objects(model)
    items = [m.group(1) for m in ITEM.finditer(model)]
    placed_ids = [OBJECTID.search(a).group(1) for a in items if OBJECTID.search(a)]
    pts = []
    for a in items:
        oid = OBJECTID.search(a)
        if oid:
            v = matrix_of(a)
            pts += [placed(c, v) for c in corners_of(oid.group(1), objs)]
    if not pts:
        return f"{os.path.basename(path)}: nothing placed on the bed, left alone"

    dx = BED[0] / 2 - (min(p[0] for p in pts) + max(p[0] for p in pts)) / 2
    dy = BED[1] / 2 - (min(p[1] for p in pts) + max(p[1] for p in pts)) / 2
    dz = -min(p[2] for p in pts)

    head = MODEL_OPEN.search(model)
    meta = (f'<metadata name="Application">{app}</metadata>'
            '<metadata name="BambuStudio:3mfVersion">1</metadata>'
            '<metadata name="Origin">projectify_3mf.py</metadata>'
            f'<metadata name="CreationDate">{datetime.date.today():%Y-%m-%d}</metadata>')
    model = model[:head.end()] + meta + model[head.end():]
    model = model.replace(
        "<model ", '<model xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" ', 1)

    def move(m):                                  # the build item's own translation, plus our shift
        attrs = m.group(1)
        v = matrix_of(attrs)
        v[9] += dx; v[10] += dy; v[11] += dz
        rest = TRANSFORM.sub("", attrs).strip()
        rest = re.sub(r'\s*printable="[^"]*"', "", rest).strip()
        return f'<item {rest} printable="1" transform="' + " ".join(f"{x:.6f}" for x in v) + '"/>'
    model = ITEM.sub(move, model)

    tmp = path + ".tmp"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
        for n, b in keep.items():
            z.writestr(n, b)
        z.writestr("3D/3dmodel.model", model)
        z.writestr("Metadata/model_settings.config",
                   settings_xml(os.path.basename(path)[:-4], placed_ids, objs))
        z.writestr("Metadata/project_settings.config", profile)
        if slice_info:
            z.writestr("Metadata/slice_info.config", slice_info)
    shutil.move(tmp, path)
    names = ", ".join(n for oid in placed_ids for n in parts_of(oid, objs))
    return (f"{os.path.basename(path)}: {len(placed_ids)} object(s) [{names}], "
            f"moved {dx:+.1f} {dy:+.1f} {dz:+.1f} mm, profile added")


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    ref = os.path.join(here, DEFAULT_REF)
    files = []
    i = 0
    while i < len(argv):
        if argv[i] == "--ref":
            i += 1
            ref = os.path.abspath(argv[i])
        else:
            files.append(os.path.abspath(argv[i]))
        i += 1
    if not files:
        print("usage: projectify_3mf.py FILE.3mf [...] [--ref PROJECT.3mf]")
        return 2
    if not os.path.exists(ref):
        print(f"reference project not found: {ref}")
        return 1
    app, profile, slice_info = ref_parts(ref)
    if not app or not profile:
        print(f"{os.path.basename(ref)} is not a project saved from Bambu Studio - nothing to copy")
        return 1
    print(f"reference: {os.path.basename(ref)} ({app})")
    for f in files:
        print("  " + projectify(f, app, profile, slice_info))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
