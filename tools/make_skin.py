"""Ladderz's skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/, checked in).
This script needs only Pillow and writes skins/ (TUI.json, Q-Links.json, PNGs):

  knobs      the plate holds the knob; one film strip holds the white line on its skirt
  read-outs  the live value is a warm Label straight on the black panel, under the name, and for some choices a small picture
  keys       cut from two bakes, at rest and lit: radio buttons on Voices; Classic, Repatch and Clear act once
  the carve  twenty bars, each a film strip on a display parameter the engine sets: what the mixer makes (outline) and what the
             filters let through (amber); the overload lamp the same way
  patchbay   64 jacks, each an on/off button cut from the same two bakes: empty, and with its coloured plug in

Six function keys, every page in vertical Q-Link columns (top knob = top control); the page lists and the parameter order come from
tools/panel.py, every position from tools/panel_geom.py.
"""
import argparse
import json
import math
import os
import sys
from pathlib import Path
from PIL import Image, ImageDraw

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import (  # noqa: E402
    Obj, obj, entry, component_definition as comp, action,
    knob_filmstrip_data, overlay_component, knob_overlay_data, dump_json, button_data,
)
import art, gc_mark, panel  # noqa: E402  # gc_mark prints the Greasy.wtf mark via panel_paint.py
import panel_geom as G  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)

P = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), \
    "tools/panel.py and %s disagree" % args.params

ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text(encoding="utf-8"))

WARM = G.WARM
FOCUS = G.AMBER
KNOB_BOX = 84                     # the pointer strip's frame: the whole knob is the drag area
POINTER_FRAMES = 101
VALUE_SIZE = 28

# ---- what the pictures in docs/ show in the places the engine fills in while it plays: a note held on the first program ------
SHOW = {ID["v%02d" % (n + 1)]: art.bar_index(r, c) / (art.BAR_FRAMES - 1.0) for n, (r, c) in enumerate(zip(art.SHOW_RAW, art.SHOW_CUT))}
SHOW.update({ID["overlamp"]: 0.5, ID["steplamp"]: 3 / 8.0})
SHOW_PINS = {(2, 3), (3, 7), (6, 5), (7, 3)}      # and on the patch page: what its Classic key plugs


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def norm(i): return SHOW.get(i, P[i]["default"])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff1a1c1c")}
tabs, links, touch = [], [], []
ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "knob overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def shown(i):
    """Preview only: what the MPC's value label shows. That is the engine's value text alone; the MPC does not add
    the parameter's unit field (SDK docs/host-contract.md), so a unit has to be in the text itself."""
    return P[i]["display"]


def value_label(col, size, just="left"):
    return obj(
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
            ("colour", argb(col)),
            ("justification", just + " verticallyCentred"),
            ("case", "Original"),
        )),
        ("type", "Value"),
        ("handleName", "Data"),
    )


def focus(w, h, col):
    return entry(
        "focus", "Focus",
        obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
            ("backgroundInset", 1.0), ("outlineThickness", 2.0)),
        rect(0, 0, w, h), "No", "Show", "WhenFocussed",
    )


def film(file, frames):
    return Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")])


def picture(name, file, frames, i, x, y):
    """A film strip that shows a parameter (no touch)."""
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def pointer_strip():
    """The knob's white line in the plate's own tilt, out along the skirt from the grip to its edge. One strip serves every
    knob: the camera is orthographic. What the grip hides from the camera is cut away."""
    s, n = 6, KNOB_BOX
    c = n * s / 2.0
    skirt = PTR["skirt"]
    gr, gz = PTR["grip"]
    frames = []
    for f in range(POINTER_FRAMES):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * f / (POINTER_FRAMES - 1))
        at = lambda r, z, off: (c + s * (r * math.sin(a) + off * math.cos(a)), c + s * (-(r * math.cos(a) - off * math.sin(a)) * G.CT - z * G.ST))

        def line(d, pts, w0, w1):
            k = len(pts) - 1
            ws = [w0 + (w1 - w0) * i / k for i in range(k + 1)]
            d.polygon([at(r, z, -w / 2) for (r, z), w in zip(pts, ws)] + [at(r, z, w / 2) for (r, z), w in reversed(list(zip(pts, ws)))], fill=(250, 250, 246, 255))
        im = Image.new("RGBA", (n * s, n * s), (250, 250, 246, 0))
        d = ImageDraw.Draw(im)
        line(d, [skirt[0], skirt[-1]], 4.6, 5.0)
        d.ellipse([c - gr * s, c - (gr * G.CT + gz * G.ST) * s, c + gr * s, c + (gr * G.CT - gz * G.ST) * s], fill=(250, 250, 246, 0))
        frames.append(im.resize((n, n), Image.LANCZOS))
    return art.strip(frames)


def live_text(x, y, w, h, s, size, col):
    """Preview only: roughly what the MPC's own value label will show."""
    ImageDraw.Draw(fg).text((x, y + h / 2.0), s, font=art.font(int(round(size * 0.72)), "bold"), fill=col, anchor="lm")


def cell(i, q):
    """One knob with its live value: the whole cell selects its Q-Link column, the knob's own box turns it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    kind = G.ICONS.get(panel.params[i][0])
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 12 - (42 if kind else 0)
    key = "cell %d %d" % (w, text_w)
    if key not in defs:
        defs[key] = comp(
            ACTS,
            [
                focus(w, h, FOCUS),
                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                entry("value", "Label", value_label(WARM, VALUE_SIZE), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0), "No", "Show", "Always"),
            ],
            "00000000",
        )
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")),
                      rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    s = shown(i)
    assert art.font(int(round(VALUE_SIZE * 0.72)), "bold").getlength(s) <= text_w, "value too wide: %s" % s
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, s, VALUE_SIZE, WARM)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))
    if kind:                                                    # a picture of the choice, at the right end of its read-out
        file2 = asset("icon_%s.png" % kind, lambda: art.icons(kind, 38, WARM))
        picture(P[i]["name"] + " icon", file2, len(panel.params[i][7]), i, wx1 - 42, wy0 + (wy1 - wy0 - 38) // 2)


LIT = {}


def lit_crop(page, box):
    if page not in LIT:
        LIT[page] = Image.open(CHASSIS / G.plate(page, "platelit")).convert("RGBA")
    return LIT[page].crop(box)


def key_box(q):
    """A key and its shadow: a few pixels more than the key, moved up by how far it stands out."""
    return (q[0] - 5, q[1] - 6, q[2] + 5, q[3] + 5)


def button(name, on, off, k, n, pid, box):
    x0, y0, x1, y1 = box
    i = ID[pid]
    kids.append(entry(name, "Button", button_data(on, off, k, n), rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), name, x0, y0, x1 - x0, y1 - y0))
    placed_ids.add(i)


def radio_keys(page, pid, boxes):
    """Keys cut from the two bakes; the lit one is the choice."""
    i = ID[pid]
    now = int(round(norm(i) * (len(boxes) - 1)))
    for k, q in enumerate(boxes):
        b = key_box(q)
        on = asset("key_%s_%d_on.png" % (pid, k), lambda: lit_crop(page, b))
        off = asset("key_%s_%d_off.png" % (pid, k), lambda: bg.crop(b))
        button("%s %s" % (P[i]["name"], P[i]["choices"][k]), on, off, k, len(boxes), pid, b)
        if k == now:
            fg.alpha_composite(assets[on], b[:2])


def the_carve():
    bg.alpha_composite(art.spec_bed(), G.SPEC_GLASS[:2])
    file = asset("bar.png", art.bar_strip)
    for b in range(panel.BARS):
        picture("bar %d" % (b + 1), file, art.BAR_FRAMES, ID["v%02d" % (b + 1)], G.BAR_X + b * G.BAR_W, G.BAR_Y)
    x, y = G.OVER_LED
    picture("overload", asset("overload.png", lambda: art.strip([art.lamp(v) for v in (0, 0.55, 1)])), 3, ID["overlamp"], x - 13, y - 13)
    radio_keys("LADDERZ", "voices", G.VOICE_KEYS)


def the_patchbay():
    """64 pins and three keys, each a button of its own: a tap turns its parameter over. Both looks are cut from the two bakes."""
    def tap(pid, name, box, now=False):
        i = ID[pid]
        on, off = asset(name + "_on.png", lambda: lit_crop("PATCH", box)), asset(name + "_off.png", lambda: bg.crop(box))
        x0, y0, x1, y1 = box
        kids.append(entry(P[i]["name"], "Button", button_data(on, off, 1, 1), rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always", remap=[("Data", handle(i))]))
        touch.append((len(tabs), P[i]["name"], x0, y0, x1 - x0, y1 - y0))
        if now:
            fg.alpha_composite(assets[on], box[:2])
    for r in range(8):
        for c in range(8):
            tap("pin%d%d" % (r, c), "pin%d%d" % (r, c), G.pin_rect(r, c), (r, c) in SHOW_PINS)
    for (pid, _), q in zip(panel.PIN_KEYS, G.PATCH_KEYS):
        tap(pid, "key_" + pid, key_box(q))


# ---- page plumbing -------------------------------------------------------------------------------------------
placed_ids = set()


def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / G.plate(name)).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(
        ("version", 1),
        ("tabName", name),
        ("fnKeyIndex", key),
        ("fnKeySubIndex", sub),
        ("componentDefinition", comp([], kids, argb(G.ENAMEL), bg_image=file)),
        ("qlinkBoundsData", boxes),
    ))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy()
    im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(220, 60, 30), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


def build_page(name):
    begin(name)
    if name == "LADDERZ":
        the_carve()
    elif name == "PATCH":
        the_patchbay()
    elif name.startswith("STEPS"):
        for c in range(4):
            n = c + (5 if name.endswith("8") else 1)
            x, y = G.step_led(c)
            picture("step lamp %d" % n, asset("step_%d.png" % n, lambda: art.step_strip(n)), 9, ID["steplamp"], x - 13, y - 13)
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    finish(name, groups, boxes)


for name in G.PAGES:
    build_page(name)
art.tile_art().save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: the first page's three columns as they stand, then the loudness envelope.
PROGRAM_MODE = [[panel.params[i][0] for i in ids] for _, ids in panel.pages["LADDERZ"]] + [["aa", "ad", "as", "ar"]]

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
missing = [p[1] for i, p in enumerate(panel.params[:panel.SOUND]) if p[1] not in placed and i not in placed_ids]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
        if not name.startswith(("pin", "key_")):
            print("  %-16s %4d x %-6d %5.2f MB" % (name, im.width, im.height, im.width * im.height * 4 / 1e6))
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * G.W * G.H * 4 / 1e6))

strings = [obj(("key", handle(p["index"])), ("value", p["choices"]))
           for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(
    ("version", 1),
    ("componentDefinitions", obj(
        ("version", 2),
        ("importFiles", []),
        ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]),
    )),
    ("replacementStrings", strings),
    ("info", info),
    ("tabs", tabs),
)
q = obj(
    ("version", 4),
    ("info", info),
    ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
    ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])),
)
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")
