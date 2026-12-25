"""Ladderz's panel, rendered in Blender 5.x (Cycles).

    python tools/panel_paint.py
    blender -b -P tools/render_plates.py -- --all [--draft]
    blender -b -P tools/render_plates.py -- --page LADDERZ [--page PATCH ...] [--draft]

Writes tools/chassis/plate_<page>.png (draft_<page>.png with --draft), platelit_<page>.png for the pages with keys (every key lit:
make_skin.py cuts the lit keys out of it) and chassis/pointer.json: where a knob's cap sits relative to its place on the panel.
The normal MPC build never runs Blender; the plates are checked in.

A 1970s studio modular: black modules with aluminium edges and screws in a walnut cabinet, fluted black knobs on a lined skirt with a
spun aluminium cap, ivory keys, nickel jacks, dark glass. Positions come from panel_geom.py in screen pixels; the camera is orthographic,
tilted G.TILT degrees. All geometry is original. Same route as Strataz (handbook references/synth-panel.md).
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
RUN_ALL = "--all" in ARGS
PAGES_TO_RENDER = G.PAGES if RUN_ALL else [b for a, b in zip(ARGS, ARGS[1:]) if a == "--page"]
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = G.PANEL_Z
LIP_Z = Z + 0.12                  # the walnut edge above and below the modules
KNOB_BODY = (17, 17, 18)          # what the material is given; the light lifts it
EXPOSURE = 0.86


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def setup_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48 if DRAFT else 192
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
    scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Warm studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.18, 0.17, 0.19, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = EXPOSURE
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.10
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def walnut(along="Y"):
    """Oiled walnut, grain along Y or X."""
    m = material("Walnut " + along, (0.10, 0.06, 0.035), 0.0, 0.52, 0.0, 0.18)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (5.2, 0.30, 5.0) if along == "Y" else (0.30, 5.2, 5.0)
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "BANDS"
    wave.bands_direction = "X" if along == "Y" else "Y"
    wave.inputs["Scale"].default_value = 1.5
    wave.inputs["Distortion"].default_value = 9.0
    wave.inputs["Detail"].default_value = 4.5
    wave.inputs["Detail Scale"].default_value = 1.4
    fine = nt.nodes.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 26.0
    fine.inputs["Detail"].default_value = 6.0
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = "MULTIPLY_ADD"
    add.inputs[1].default_value = 0.75
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.05, (*srgb((58, 33, 20)), 1)
    e[1].position, e[1].color = 1.0, (*srgb((136, 86, 52)), 1)
    ramp.color_ramp.elements.new(0.50).color = (*srgb((100, 61, 37)), 1)
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.05
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], fine.inputs["Vector"])
    nt.links.new(fine.outputs["Fac"], add.inputs[0])
    soft = nt.nodes.new("ShaderNodeMath")          # the bands stay quiet under the fine figure
    soft.operation = "MULTIPLY"
    soft.inputs[1].default_value = 0.42
    nt.links.new(wave.outputs["Fac"], soft.inputs[0])
    nt.links.new(soft.outputs["Value"], add.inputs[2])
    nt.links.new(add.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(add.outputs["Value"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    out = ramp.outputs["Color"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0),
               ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(scene, name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=200):
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def render_page(page_name, lit=False):
    scene = setup_scene()
    PANEL = srgb(G.ENAMEL)
    black = material("Knob black", srgb(KNOB_BODY), 0.0, 0.34, 0.0, 0.50)          # moulded black, a soft shine on the flutes
    cap = material("Spun cap", (0.50, 0.50, 0.495), 1.0, 0.42)                     # aluminium, turned: the light fans out on it
    cap.node_tree.nodes["Principled BSDF"].inputs["Anisotropic"].default_value = 0.88
    alu = material("Module edge", (0.70, 0.71, 0.72), 1.0, 0.30)
    bezel = material("Bezel", (0.016, 0.015, 0.016), 0.0, 0.42, 0.15)
    slot = material("Slot", (0.002, 0.002, 0.003), 0.0, 0.8)
    lens = material("Big glass", (0.004, 0.004, 0.004), 0.0, 0.45, 0.0, 0.05)
    steel = material("Screw", (0.60, 0.58, 0.54), 1.0, 0.34)
    base = material("Chassis", (0.010, 0.009, 0.012), 0.0, 0.6)

    R, KH = G.KNOB
    GR = G.GRIP

    def knob(px, py):
        x, y = wx(px), wy(py, Z)
        h = KH
        lathe(scene, "Knob skirt", x, y, Z, [
            (0, 0.97 * R, 0), (0.03 * h, R, 0), (0.14 * h, R, 0),
            (0.20 * h, 0.97 * R, 0), (0.34 * h, 0.70 * R, 0), (0.36 * h, 0.60 * R, 0),
        ], black)
        lathe(scene, "Knob grip", x, y, Z, [
            (0.30 * h, (GR + 0.03) * R, 1), (0.36 * h, (GR + 0.02) * R, 1),
            (0.92 * h, GR * R, 1), (0.985 * h, (GR - 0.03) * R, 0.6), (1.0 * h, (GR - 0.07) * R, 0), (1.0 * h, G.CAP * R, 0),
        ], black, flutes=24, depth=0.085, seg=384)
        lathe(scene, "Knob cap", x, y, Z, [
            (0.98 * h, (G.CAP + 0.01) * R, 0), (1.02 * h, (G.CAP + 0.005) * R, 0), (1.035 * h, (G.CAP - 0.025) * R, 0),
            (1.028 * h, 0.30 * R, 0), (1.022 * h, 0.10 * R, 0), (1.022 * h, 0.01 * R, 0),
        ], cap)

    nickel = material("Nickel", (0.70, 0.69, 0.66), 1.0, 0.26)

    def jack(px, py, k=1.0):
        x, y = wx(px), wy(py, Z)
        turn = lambda name, prof, mat, seg: lathe(scene, name, x, y, Z, [(z, r * k, 0) for z, r in prof], mat, seg=seg)
        turn("Jack nut", [(0, 0.190), (0.030, 0.190), (0.040, 0.180), (0.040, 0.135)], nickel, 6)
        turn("Jack ring", [(0.03, 0.150), (0.075, 0.150), (0.085, 0.138), (0.085, 0.105), (0.060, 0.095)], nickel, 64)
        turn("Jack hole", [(0.05, 0.100), (0.070, 0.100), (0.070, 0.01)], slot, 48)

    def plug(px, py, color):
        """A shorting plug in a jack: a ribbed coloured body, a nickel tip."""
        x, y = wx(px), wy(py, Z)
        lathe(scene, "Plug", x, y, Z + 0.05, [(0, 0.190, 1), (0.03, 0.200, 1), (0.11, 0.192, 1), (0.145, 0.168, 0.4), (0.160, 0.128, 0), (0.163, 0.07, 0)], color,
              flutes=16, depth=0.07, seg=256)
        lathe(scene, "Plug tip", x, y, Z + 0.20, [(0, 0.066, 0), (0.030, 0.062, 0), (0.045, 0.045, 0), (0.048, 0.01, 0)], nickel, seg=48)

    def mains(px, py):
        """A bat-handle toggle switch, thrown up."""
        x, y = wx(px), wy(py, Z)
        lathe(scene, "Switch nut", x, y, Z, [(0, 0.150, 0), (0.035, 0.150, 0), (0.045, 0.140, 0), (0.045, 0.10, 0)], nickel, seg=6)
        lathe(scene, "Switch bush", x, y, Z, [(0.03, 0.095, 0), (0.10, 0.095, 0), (0.115, 0.080, 0), (0.115, 0.01, 0)], nickel, seg=48)
        bat = lathe(scene, "Bat", x, y, Z + 0.09, [(0, 0.030, 0), (0.06, 0.034, 0), (0.13, 0.050, 0), (0.165, 0.050, 0), (0.185, 0.036, 0), (0.19, 0.01, 0)], nickel, seg=48)
        bat.rotation_euler = (math.radians(-30), 0, 0)

    def jewel(px, py):
        """The mains lamp: a faceted red jewel in a turned bezel, lit."""
        x, y = wx(px), wy(py, Z)
        lathe(scene, "Jewel bezel", x, y, Z, [(0, 0.165, 0), (0.05, 0.165, 0), (0.075, 0.148, 0), (0.075, 0.115, 0)], nickel, seg=96)
        red = material("Jewel", (0.30, 0.004, 0.004), 0.0, 0.16, 0.8)
        p = red.node_tree.nodes["Principled BSDF"]
        p.inputs["Emission Color"].default_value = (1.0, 0.025, 0.012, 1)
        p.inputs["Emission Strength"].default_value = 0.16
        gem = lathe(scene, "Jewel", x, y, Z, [(0.05, 0.118, 0), (0.090, 0.114, 0), (0.150, 0.076, 0), (0.175, 0.036, 0), (0.176, 0.01, 0)], red, seg=10)
        for f in gem.data.polygons:
            f.use_smooth = False

    def big_glass(q):
        x0, y0, x1, y1 = q
        slab("Big well", x0 - 3, y0 - 3, x1 + 3, y1 + 3, Z + 0.005, 0.02, slot, 0)
        slab("Big glass", x0, y0, x1, y1, Z + 0.014, 0.02, lens, 0)
        b = 6
        for a in ((x0 - b, y0 - b, x1 + b, y0), (x0 - b, y1, x1 + b, y1 + b),
                  (x0 - b, y0 - b, x0, y1 + b), (x1, y0 - b, x1 + b, y1 + b)):
            slab("Big bezel", *a, Z + 0.065, 0.09, bezel, 0.020, 4)

    def screw(px, py, r=0.075):
        x, y = wx(px), wy(py, Z)
        lathe(scene, "Screw", x, y, Z, [
            (0, r, 0), (0.02, r, 0), (0.035, 0.8 * r, 0), (0.04, 0.5 * r, 0), (0.04, 0.01, 0),
        ], steel, seg=48)
        box("Screw slot", (x, y, Z + 0.04), (1.5 * r, 0.22 * r, 0.02), slot, 0)

    def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
        bpy.ops.object.light_add(type="AREA", location=loc)
        o = bpy.context.object
        o.name = name
        o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
        o.data.energy, o.data.color = power, color
        o.data.shape = "RECTANGLE"
        o.data.size, o.data.size_y = size, height

    slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, base, 0)
    panel_m = grain(
        projected(material("Enamel panel", PANEL, 0.0, 0.70, 0.0, 0.12),
                  G.plate(page_name, "print"), 0, 0, G.W, G.H, Z, top_only=PANEL),
        420.0, 0.025,
    )
    slab("Behind the modules", 0, 0, G.W, G.H + 90, Z - 0.12, 0.2, slot, 0)
    for (x0, y0, x1, y1), _, low in G.modules(page_name):
        slab("Module edge", x0 - 2.5, y0 - 2, x1 + 2.5, y1 + 2, Z - 0.006, 0.16, alu, 0.010, 3)
        slab("Module", x0, y0, x1, y1, Z, 0.16, panel_m, 0.012, 3)
        for sy in ((y0 + G.SCREW, y1 - G.SCREW + 2) if low else (y0 + G.SCREW,)):
            for sx in (x0 + G.SCREW, x1 - G.SCREW):
                screw(sx, sy, 0.056)
    x0, y0, x1, y1 = G.HEADER
    slab("Title edge", x0 - 2.5, y0 - 2, x1 + 2.5, y1 + 2, Z - 0.006, 0.16, alu, 0.010, 3)
    slab("Title panel", x0, y0, x1, y1, Z, 0.16, panel_m, 0.012, 3)
    screw(x0 + 11, G.HEADER_Y, 0.056)
    screw(x1 - 11, G.HEADER_Y, 0.056)
    for x in G.TRUNKS:
        jack(x, G.HEADER_Y, 0.86)
    mains(G.MAINS, G.HEADER_Y)
    jewel(G.JEWEL, G.HEADER_Y)
    side, lip = walnut("Y"), walnut("X")
    slab("Cheek L", -80, -90, G.CHEEK, G.H + 140, Z + 0.34, 0.9, side, 0.06, 8)
    slab("Cheek R", G.W - G.CHEEK, -90, G.W + 80, G.H + 140, Z + 0.34, 0.9, side, 0.06, 8)
    slab("Lip top", G.CHEEK - 6, -90, G.W - G.CHEEK + 6, G.LIP_TOP, LIP_Z, 0.5, lip, 0.02, 5)
    slab("Lip bottom", G.CHEEK - 6, G.LIP_BOT, G.W - G.CHEEK + 6, G.H + 90, LIP_Z, 0.5, lip, 0.02, 5)

    if G.keys(page_name):
        # A key's face is printed where it lies on the screen, so its picture is projected at the key's own height.
        face = projected(material("Key face", srgb(G.IVORY), 0.0, 0.42, 0.0, 0.3), G.plate(page_name, "lit" if lit else "print"), 0, 0, G.W, G.H, Z + G.KEY_Z,
                         top_only=srgb(G.AMBER if lit else (176, 170, 152)), emit=0.55 if lit else 0.0)
        for (x0, y0, x1, y1), _, _ in G.keys(page_name):
            slab("Key well", x0 - 4, y0 - 4, x1 + 4, y1 + 5, Z + 0.006, 0.02, slot, 0)
            slab("Key", x0, y0, x1, y1, Z + G.KEY_Z, G.KEY_Z, face, 0.03, 5)
    if page_name == "PATCH":
        for y, color in zip(G.PIN_Y, G.PIN_COLORS):
            plastic = material("Plug", srgb(color), 0.0, 0.30, 0.35, 0.5) if lit else None
            if lit:
                p = plastic.node_tree.nodes["Principled BSDF"]
                p.inputs["Emission Color"].default_value = (*srgb(color), 1)
                p.inputs["Emission Strength"].default_value = 0.16
            for x in G.PIN_X:
                jack(x, y)
                if lit:
                    plug(x, y, plastic)

    for _, cell, _ in G.cells(page_name):
        knob(*G.parts(cell)["knob"])
    for q in G.glasses(page_name):
        big_glass(q)

    # Studio 4-point lighting (warm key, soft front, cool edge from the right, back strip)
    area("Key softbox", (-8, 6, 15), 760, (1.0, 0.97, 0.92), 9, 6)
    area("Front fill", (2, -12, 9), 300, (1.0, 0.98, 0.96), 14, 4)
    area("Right edge", (12, 2, 7), 230, (0.90, 0.95, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 220, (1.0, 0.95, 0.88), 13, 1.2)

    bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = G.W / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam

    # where the white line runs, as (radius, height) in screen pixels before the tilt; and the grip that can hide it
    (OUT / "pointer.json").write_text(json.dumps(dict(
        grip=[round(GR * R * G.PPU, 2), round(0.93 * KH * G.PPU, 2)],
        skirt=[[round(q * R * G.PPU, 2), round(z * KH * G.PPU, 2)] for q, z in ((GR + 0.03, 0.37), (0.96, 0.21), (0.995, 0.14))],
    ), indent=1) + "\n")
    scene.render.filepath = str(OUT / G.plate(page_name, ("draft" if DRAFT else "plate") + ("lit" if lit else "")))
    bpy.ops.render.render(write_still=True)


for pname in PAGES_TO_RENDER:
    print("Rendering 3D plate:", pname, flush=True)
    render_page(pname)
    if G.keys(pname):
        render_page(pname, True)
