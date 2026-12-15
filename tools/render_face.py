"""Optional art bake:  blender -b -P tools/render_face.py [-- --draft] [--page play]   (Blender 5.x)
Run python tools/face_paint.py first: it writes the prints and scene files this script reads from tools/chassis/.

The normal MPC build never calls Blender: it uses this script's checked-in results in tools/chassis/:
    <page>.png        the colour plate, 1280 x 628: the instrument with every key dark
    <page>_lit.png    the same with every key lit (make_skin.py cuts each key's ON picture out of it)

The camera is ORTHOGRAPHIC and tilted face_geom.TILT degrees, so every rectangle of the layout stays a rectangle on
the screen and face_geom's arithmetic says exactly where each part lands (no anchors file is needed). All geometry,
materials and lighting are original. The knob is the family's lathe-turned knob (Howlz / Junkz), in warm grey.
Route: handbook references/pedal-3d-process.md.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
OUT = TOOLS / "chassis"
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
ONLY = ARGS[ARGS.index("--page") + 1].lower() if "--page" in ARGS else None
SW, SH = 1280, 628
U = 100.0


def srgb(c):
    return tuple((v / 12.92) if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


def setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24 if DRAFT else 260
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            if any(dev.type == backend for dev in prefs.devices):
                for dev in prefs.devices:
                    dev.use = dev.type == backend
                scene.cycles.device = "GPU"
                break
        except (TypeError, RuntimeError):
            continue
    scene.render.resolution_x, scene.render.resolution_y = SW, SH
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Dim studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.20, 0.19, 0.18, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.35
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.08
    return m


def printed(name, image, base, world_w, world_h, rough=0.36, glow=0.0):
    """Plastic that carries the flat print wherever it faces up; its walls stay the plain `base` colour. The print is
    laid straight down in WORLD x / y, so one picture dresses the body, the key caps and anything else. glow > 0: the
    printed top also shines (a lit key)."""
    m = material(name, base, 0.0, rough)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Location"].default_value = (0, 1, 0)
    mp.inputs["Scale"].default_value = (1.0 / world_w, 1.0 / world_h, 1)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    top = nt.nodes.new("ShaderNodeMapRange")
    top.inputs["From Min"].default_value = 0.55
    top.inputs["From Max"].default_value = 0.90
    mixc = nt.nodes.new("ShaderNodeMix")
    mixc.data_type = "RGBA"
    mixc.inputs["A"].default_value = (*base, 1)
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Z"], top.inputs["Value"])
    nt.links.new(top.outputs["Result"], mixc.inputs["Factor"])
    nt.links.new(tex.outputs["Color"], mixc.inputs["B"])
    nt.links.new(mixc.outputs["Result"], bsdf.inputs["Base Color"])
    if glow:
        nt.links.new(mixc.outputs["Result"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = glow
    return m


def finish(obj, name, mat, bevel=0.0, segments=4):
    obj.name = name
    obj.data.materials.append(mat)
    if bevel:
        mod = obj.modifiers.new("Rolled edge", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(40)
        normal = obj.modifiers.new("Moulded normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return obj


def box(name, loc, dims, mat, bevel=0.035, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def cyl(name, loc, r, h, mat, rot=(0, 0, 0), bevel=0.012, n=48):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=h, location=loc, rotation=rot)
    o = bpy.context.object
    for f in o.data.polygons:
        f.use_smooth = len(f.vertices) == 4
    return finish(o, name, mat, bevel)


def slab(scene, name, pts, z_top, z_bot, mat, bevel, segments=8):
    """A moulded body from its outline (world x, y, clockwise or not): flat top and bottom, smooth walls, rolled rims."""
    bm = bmesh.new()
    top = [bm.verts.new((x, y, z_top)) for x, y in pts]
    bot = [bm.verts.new((x, y, z_bot)) for x, y in pts]
    f = bm.faces.new(top)
    n = len(pts)
    walls = [bm.faces.new((top[i], bot[i], bot[(i + 1) % n], top[(i + 1) % n])) for i in range(n)]
    bm.faces.new(list(reversed(bot)))
    for w in walls:
        w.smooth = True
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    return finish(o, name, mat, bevel, segments)


def lathe(scene, name, x, y, z0, profile, mat, knurl=0, depth=0.0, seg=160):
    """A turned part from (z, r, knurl weight) rings; knurl > 0 cuts that many fine ribs where the weight is 1."""
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            rib = 1.0 - depth * kw * (0.5 - 0.5 * math.cos(knurl * a)) if knurl else 1.0
            loop.append(bm.verts.new((rf * rib * math.cos(a), rf * rib * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    cap = bm.verts.new((0, 0, profile[-1][0]))
    for i in range(seg):
        bm.faces.new((loops[-1][i], loops[-1][(i + 1) % seg], cap))
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = True
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def knob_profile(R, h):
    """The family's knob: a ribbed skirt, a short plain shoulder, a gently chamfered flat top."""
    return [(0.00, 0.97 * R, 1.0), (0.02 * h, R, 1.0), (0.70 * h, R, 1.0), (0.78 * h, 0.985 * R, 0.4), (0.90 * h, 0.95 * R, 0.0),
            (0.96 * h, 0.90 * R, 0.0), (0.99 * h, 0.84 * R, 0.0), (h, 0.78 * R, 0.0), (h, 0.0001, 0.0)]


def area(name, loc, power, color, size, height, aim=(6.4, -3.3, 0.0)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    ob = bpy.context.object
    ob.name = name
    ob.rotation_euler = (Vector(aim) - ob.location).to_track_quat("-Z", "Y").to_euler()
    ob.data.energy = power
    ob.data.color = color
    ob.data.shape = "RECTANGLE"
    ob.data.size = size
    ob.data.size_y = height


def build(page):
    S = json.loads((OUT / (page + "_scene.json")).read_text())
    scene = setup()
    tilt = math.radians(S["tilt"])
    COS, SIN = math.cos(tilt), math.sin(tilt)
    T = S["body_t"]
    WW, WH = SW / U, SH / U / COS

    def wxy(sx, sy, z=0.0):
        return sx / U, -(sy / U + z * SIN) / COS

    img = bpy.data.images.load(str(OUT / (page + "_print.png")))
    img_lit = bpy.data.images.load(str(OUT / (page + "_print_lit.png")))
    body_c = srgb(S["body"])
    body = printed("Ivory plastic", img, body_c, WW, WH, rough=0.40)
    floor = material("Table", srgb((0.105, 0.095, 0.088)), 0.0, 0.62)
    knobm = material("Warm grey knob", srgb((0.30, 0.275, 0.25)), 0.0, 0.36, 0.2)
    bezel = material("Plate bezel", srgb((0.20, 0.18, 0.165)), 0.0, 0.42)
    steel = material("Plate steel", (0.36, 0.36, 0.37), 1.0, 0.30)
    well = material("Plate well", srgb((0.10, 0.09, 0.085)), 0.0, 0.6)

    box("Table", (6.4, -3.3, -T - 0.05), (80, 80, 0.1), floor, 0)
    slab(scene, "Body", [wxy(x, y) for x, y in S["outline"]], 0.0, -T, body, 0.11)

    # keys: one moulded cap each, sunk a little into the face; the print gives each its colour and legend
    kz = S["key_z"]
    keys = []
    mats, mats_lit = {}, {}
    for i, k in enumerate(S["keys"]):
        cx, cy = wxy(k["x"] + k["w"] / 2, k["y"] + k["h"] / 2, kz)
        col = tuple(k["col"])
        if col not in mats:
            mats[col] = printed("Key %d" % len(mats), img, srgb(col), WW, WH, rough=0.34)
            mats_lit[col] = printed("Lit key %d" % len(mats), img_lit, srgb((1.0, 0.60, 0.16)), WW, WH, rough=0.34, glow=0.85)
        o = box("Key %d" % i, (cx, cy, (kz - 0.04) / 2), (k["w"] / U, k["h"] / U / COS, kz + 0.04), mats[col], 0.022, 4)
        keys.append((o, col))

    # knobs: the scale is in the print; the pointer is drawn live by the skin
    R, hz = S["knob_r"], S["knob_z"]
    for i, k in enumerate(S["knobs"]):
        x, y = wxy(k["x"], k["y"], hz)
        cyl("Knob collar", (x, y, 0.008), R * 0.86, 0.016, well, bevel=0.003)
        lathe(scene, "Knob %d" % i, x, y, 0.012, knob_profile(R, hz - 0.012), knobm, knurl=36, depth=0.045)

    # the strum plate: a dark bezel, a steel plate in it, a rib for every string
    pz = S["plate_z"]
    for p in S["plates"]:
        x0, y0 = wxy(p["x"], p["y"], pz)
        x1, y1 = wxy(p["x"] + p["w"], p["y"] + p["h"], pz)
        cx, cy, w, d = (x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y0 - y1
        box("Plate bezel", (cx, cy, 0.005), (w + 0.10, d + 0.10, 0.09), bezel, 0.03, 5)
        box("Plate steel", (cx, cy, pz - 0.035), (w, d, 0.03), steel, 0.004, 2)
        n = 49
        for i in range(n):
            ry = y1 + 0.16 / COS + (d - 0.32 / COS) * i / (n - 1)
            octave = i % 12 == 0
            cyl("String rib", (cx, ry, pz - 0.022), 0.024 if octave else 0.019, w - (0.10 if octave else 0.30), steel,
                rot=(0, math.pi / 2, 0), bevel=0.006, n=16)

    area("Key softbox", (-6, 6, 22), 3400, (1.0, 0.97, 0.93), 14, 10)
    area("Front fill", (8, -22, 12), 1000, (1.0, 0.98, 0.96), 18, 6)
    area("Right edge", (26, -2, 10), 900, (0.84, 0.91, 1.0), 6, 12)
    area("Back strip", (6, 18, 9), 700, (1.0, 0.92, 0.82), 20, 2)
    area("Overhead", (6.4, 2.0, 30.0), 1900, (1.0, 1.0, 1.0), 30, 22)

    view = Vector((0, SIN, -COS))
    centre = Vector((WW / 2, -(SH / 2 / U) / COS, 0))
    bpy.ops.object.camera_add(location=centre - view * 40, rotation=(tilt, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = WW
    cam.data.clip_end = 200
    scene.camera = cam

    tag = "_draft" if DRAFT else ""
    scene.render.filepath = str(OUT / (page + tag + ".png"))
    bpy.ops.render.render(write_still=True)
    for o, col in keys:
        o.data.materials[0] = mats_lit[col]
    scene.render.filepath = str(OUT / (page + "_lit" + tag + ".png"))
    bpy.ops.render.render(write_still=True)


for pg in ("play", "sound", "rhythm", "strum"):
    if ONLY in (None, pg):
        build(pg)
