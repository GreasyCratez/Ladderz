"""Ladderz's drawn parts (Pillow only): the bars behind the big glass, lamps, icons and the tile's background."""
import math
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel
import panel_geom as G

HERE = Path(__file__).resolve().parent
LV = panel.LEVELS
SEG = G.BAR_H // LV                 # one segment of a bar, 28 px
GLOW = [(196, 74, 34), (240, 124, 38), (255, 178, 74)]        # what comes through the filters, from the floor up
GHOST = (128, 130, 134)             # what the filters took away


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


def mix(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def fire(u):
    return mix(GLOW[0], GLOW[1], u * 2) if u < 0.5 else mix(GLOW[1], GLOW[2], u * 2 - 1)


def bar_index(raw, cut):
    """The frame that shows `raw` segments of mixer level with `cut` of them lit. ld_scope.h counts the same way."""
    return raw * (raw + 1) // 2 + min(raw, cut)


BAR_FRAMES = LV * (LV + 1) // 2


@lru_cache(None)
def _bar(raw, cut, w=G.BAR_W, seg=SEG):
    s = 4
    im = Image.new("RGBA", (w * s, seg * LV * s))
    d = ImageDraw.Draw(im)
    for n in range(raw):
        y1 = (seg * (LV - n) - 2) * s
        q = [1.5 * s, y1 - (seg - 4) * s, (w - 1.5) * s, y1]
        if n < cut:
            d.rounded_rectangle(q, 2.5 * s, fill=fire(n / (LV - 1.0)) + (255,))
        else:
            d.rounded_rectangle(q, 2.5 * s, outline=GHOST + (255,), width=int(1.6 * s), fill=GHOST + (34,))
    return im.resize((w, seg * LV), Image.LANCZOS)


def bar_strip():
    return strip([_bar(r, c) for r in range(LV) for c in range(r + 1)])


def spec_bed():
    """What is always in the glass: dim dots where a segment can light, and the frequencies underneath."""
    w, h = G.SPEC_GLASS[2] - G.SPEC_GLASS[0], G.SPEC_GLASS[3] - G.SPEC_GLASS[1]
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    x0, y0 = G.BAR_X - G.SPEC_GLASS[0], G.BAR_Y - G.SPEC_GLASS[1]
    for b in range(panel.BARS):
        for n in range(LV):
            cx, cy = x0 + G.BAR_W * (b + 0.5), y0 + SEG * (n + 0.5)
            d.ellipse([cx - 1, cy - 1, cx + 1, cy + 1], fill=(140, 140, 138, 80))
    for hz, label in ((50, "50"), (200, "200"), (1000, "1K"), (4000, "4K"), (12000, "12K")):
        x = x0 + G.BAR_W * (math.log2(hz / 40.0) / 0.4377 + 0.5)
        d.text((x, G.BAR_AXIS + 5 - G.SPEC_GLASS[1]), label, font=font(21), fill=(214, 212, 204, 255), anchor="mm")
    return im


def lamp(on, size=26):
    """A red lamp: on = 0 dark, 1/2 flickering, 1 lit."""
    s = 6
    n = size * s
    im = Image.new("RGBA", (n, n))
    if on:
        halo = Image.new("RGBA", (n, n))
        ImageDraw.Draw(halo).ellipse([n * .10, n * .10, n * .90, n * .90], fill=(255, 60, 36, int(170 * on)))
        im = Image.alpha_composite(im, halo.filter(ImageFilter.GaussianBlur(n * 0.07)))
    d = ImageDraw.Draw(im)
    d.ellipse([n * .20, n * .20, n * .80, n * .80], fill=(14, 12, 14, 255))
    c = mix((74, 14, 14), (255, 70, 44), on)
    d.ellipse([n * .26, n * .26, n * .74, n * .74], fill=c + (255,))
    d.ellipse([n * .34, n * .31, n * .50, n * .43], fill=mix(c, (255, 236, 224), 0.35 + 0.4 * on) + (255,))
    return im.resize((size, size), Image.LANCZOS)


def step_strip(step):
    return strip([lamp(1.0 if k == step else 0.0) for k in range(9)])


# ---- icons -------------------------------------------------------------------------------------------------------------
def _curve(pts, size, colour, fill=False):
    """A line through points in -1..1 (y up); None lifts the pen."""
    s = 4
    im = Image.new("RGBA", (size * s, size * s))
    d = ImageDraw.Draw(im)
    p = 7 * s
    run = []
    to = lambda x, y: (p + (x + 1) / 2 * (size * s - 2 * p), size * s - p - (y + 1) / 2 * (size * s - 2 * p))
    for q in list(pts) + [None]:
        if q is None:
            if len(run) > 1:
                if fill:
                    d.polygon(run, fill=colour + (255,))
                d.line(run, fill=colour + (255,), width=int(2.5 * s), joint="curve")
            run = []
        else:
            run.append(to(*q))
    return im.resize((size, size), Image.LANCZOS)


def icons(kind, size, colour):
    """A film strip of pictures, one per choice of the parameter kind."""
    sine = [(-1 + i / 20.0, math.sin(math.pi * i / 20.0)) for i in range(41)]
    hump = [(-1 + i / 20.0, 1.7 * math.exp(-((i / 20.0 - 1) / .38) ** 2) - .8) for i in range(41)]
    tri, saw, ramp = [(-1, -.8), (0, .8), (1, -.8)], [(-1, -.8), (.9, .8), (.9, -.8)], [(-.9, -.8), (-.9, .8), (1, -.8)]
    square, pulse = [(-1, -.8), (-1, .8), (0, .8), (0, -.8), (1, -.8), (1, .8)], [(-1, -.8), (-1, .8), (-.45, .8), (-.45, -.8), (1, -.8), (1, .8)]
    sets = {
        "wave": (panel.WAVES, [tri, [(-1, -.8), (.45, .8), (1, -.8)], saw, ramp, square, pulse, sine]),
        "lshape": (panel.LSHAPES, [tri, sine, saw, ramp, square]),
        "couple": (panel.COUPLES, [[(-1, .3), (1, .3)], hump, [(x, .1 - y) for x, y in hump]]),
        "gate": (panel.STEPS, [[(-.7, -.7), (-.7, .7), (.7, .7), (.7, -.7), (-.7, -.7)], [(-1, -.7), (-.3, -.7), (.4, .7), (1, .7)], [(-.8, -.7), (.8, -.7)],
                               [(-.6, -.6), (.6, .6), None, (-.6, .6), (.6, -.6)]]),
    }
    names, curves = sets[kind]
    assert len(names) == len(curves), kind
    return strip([_curve(c, size, colour, kind == "gate" and n == 0) for n, c in enumerate(curves)])


SHOW_RAW = [2, 5, 9, 6, 8, 7, 8, 7, 7, 7, 6, 6, 6, 5, 5, 5, 4, 4, 3, 3]          # the preview's held note
SHOW_CUT = [2, 5, 9, 6, 8, 7, 8, 7, 7, 7, 5, 3, 1, 0, 0, 0, 0, 0, 0, 0]


def tile_art(w=1080, h=440):
    """Background for the Sounds mode tile: the carve on a black module, held in the walnut of the baked cabinet."""
    im = Image.new("RGBA", (w, h), (26, 26, 28, 255))
    d = ImageDraw.Draw(im)
    lip = 46
    n = 24
    bw = w / float(n)
    for b in range(n):
        u = b / (n - 1.0)
        raw = 8.4 - 5.2 * u + 0.9 * math.sin(b * 2.1)
        cut = raw if u < 0.46 else max(0.0, raw - (u - 0.46) * 38)
        for k in range(int(raw)):
            y1 = h - lip - 14 - k * 40
            q = [b * bw + 5, y1 - 32, (b + 1) * bw - 5, y1]
            if k < cut:
                d.rounded_rectangle(q, 7, fill=fire(k / 9.0) + (255,))
            else:
                d.rounded_rectangle(q, 7, outline=(150, 150, 152, 255), width=4)
    veil = Image.new("L", (w, h))
    ImageDraw.Draw(veil).rounded_rectangle([w * .06, h * .30, w * .94, h * .70], 60, fill=175)
    im.paste((14, 14, 15), (0, 0), veil.filter(ImageFilter.GaussianBlur(38)))
    rail = Image.open(HERE / "chassis" / "plate_ladderz.png").convert("RGB").crop((4, 80, 30, 600)).rotate(90, expand=True).resize((w, lip), Image.LANCZOS)
    im.paste(rail, (0, 0))
    im.paste(rail.transpose(Image.FLIP_LEFT_RIGHT), (0, h - lip))
    d = ImageDraw.Draw(im)
    for y in (lip, h - lip - 6):
        d.rectangle([0, y, w, y + 5], fill=(196, 198, 200, 255))
    return im.convert("RGB")
