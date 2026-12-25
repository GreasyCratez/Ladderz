"""panel_paint.py - the print on Ladderz's black modules, one picture per page (3 x screen pixels).

    python tools/panel_paint.py          writes tools/chassis/print_<page>.png (and lit_<page>.png where there are keys)

White print: the Greasy.wtf mark (gc_mark.stamp, never the name in a font) and the LADDERZ wordmark on the title
panel, a title over a thin rule on every module, a numbered scale round every knob, the names, the notes. One accent, amber,
for the bipolar zeros. The keys' faces are printed here too: ivory at rest, amber when lit. Original lettering; no maker's marks but our own.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
OUT = G.CHASSIS


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def width(s, size, track=0.0, kind="semi"):
    f = font(size, kind)
    return sum(f.getlength(c) for c in s) / S + track * (len(s) - 1) if track else f.getlength(s) / S


def text(d, x, y, s, size, fill=G.INK, anchor="lm", track=0.0, kind="semi"):
    """Text at screen pixel x, y. Returns its width in screen pixels."""
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = width(s, size, track, kind)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def wrap(s, size, room, track, kind):
    lines, line = [], ""
    for word in s.split():
        t = (line + " " + word).strip()
        if line and width(t, size, track, kind) > room:
            lines.append(line)
            line = word
        else:
            line = t
    return lines + [line]


def frame(d, box, title):
    """A module's title between its two top screws, over a thin rule."""
    x0, y0, x1, y1 = box
    w = width(title, 20, 1.8)
    assert w + 60 < x1 - x0, "title too wide: " + title
    left = title in ("PATCHBAY", "THE CARVE")                     # these share their line with something else
    text(d, x0 + 30 if left else (x0 + x1) / 2.0, y0 + 15, title, 20, G.TAB_TEXT, "lm" if left else "mm", 1.8)
    if not left and title != "VOICES":
        d.line([(x0 + 10) * S, (y0 + 30) * S, (x1 - 10) * S, (y0 + 30) * S], fill=G.RULE, width=int(1.2 * S))


def scale(d, x, y, bipolar, steps=0):
    """The scale round a knob: 0 to 10 with every other mark numbered, or one mark per choice of a short list. A knob that goes both ways
    reads -, 0, + with its zero in amber. The numbers are ornament like a real panel's; the live value is the large text."""
    r = G.KNOB[0] * G.PPU
    n = steps if 2 <= steps <= 12 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or 2 <= steps <= 12
        centre = bipolar and n % 2 == 1 and i == n // 2
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r + 3, r + (9 if centre else 8 if major else 7))]
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=G.AMBER if centre else G.INK if major else G.RULE,
               width=int((3.4 if centre else 2.2 if major else 1.5) * S))
        if 2 <= steps <= 12 or (bipolar and i not in (0, 5, 10)) or (not bipolar and i % 2):
            continue
        q = r + 17.5
        mark = {0: "\u2212", 5: "0", 10: "+"}[i] if bipolar else str(i)
        text(d, x + q * math.sin(a), y - q * math.cos(a), mark, 14, G.AMBER if centre else G.SOFT, "mm")


def enamel():
    """Black enamel: all but flat, with the faintest cloud and speck so it does not look like a computer's fill."""
    rng = np.random.default_rng(12)
    h, w = G.H * S, G.W * S
    cloud = Image.fromarray((rng.random((h // 96 + 2, w // 96 + 2)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    speck = Image.fromarray((rng.random((h // 2, w // 2)) * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR).filter(ImageFilter.GaussianBlur(1.0))
    v = (np.asarray(cloud, np.float32) - 127) * 0.012 + (np.asarray(speck, np.float32) - 127) * 0.022
    im = np.array(G.ENAMEL, np.float32)[None, None] + v[..., None] * np.array([1, .97, .9], np.float32)
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8))


def header(im, d, page):
    gc_mark.stamp(im, 64 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, G.INK)
    x = 182 + text(d, 182, G.HEADER_Y - 1, "LADDERZ", 31, G.INK, "lm", 5.5, "black") + 20
    d.line([x * S, (G.HEADER_Y - 14) * S, x * S, (G.HEADER_Y + 14) * S], fill=G.SOFT, width=int(1.4 * S))
    end = x + 20 + text(d, x + 20, G.HEADER_Y, G.SUBTITLE[page], 22, G.SOFT, "lm", 0.4, "medium")
    w = text(d, G.W - 74, G.HEADER_Y, "MAIN" if page == "LADDERZ" else page, 22, G.INK, "rm", 3.2)
    # the instrument in miniature: a little ladder, two rails and four rungs
    cx = G.W - 74 - w - 30
    assert end < G.TRUNKS[0] - 20 and G.JEWEL + 20 < cx - 8, "header text collides on " + page
    for dx in (-8, 8):
        d.line([(cx + dx) * S, (G.HEADER_Y - 13) * S, (cx + dx) * S, (G.HEADER_Y + 13) * S], fill=G.INK, width=int(2.2 * S))
    for n in range(4):
        y = G.HEADER_Y - 9 + 6 * n
        d.line([(cx - 8) * S, y * S, (cx + 8) * S, y * S], fill=G.AMBER if n == 1 else G.INK, width=int(2.0 * S))


def patchbay(d):
    """Targets along the top, sources down the side, and a thin line in each source's colour through its eight jacks."""
    x0, y0, x1, _ = G.FIELD
    d.line([(x0 + 10) * S, (y0 + 30) * S, (x1 - 10) * S, (y0 + 30) * S], fill=G.RULE, width=int(1.2 * S))
    for x, name in zip(G.PIN_X, G.PIN_TARGETS):
        assert text(d, x, y0 + 15, name, 22, G.INK, "mm", 0.4) < 90, name
        d.line([x * S, (y0 + 34) * S, x * S, (G.PIN_Y[-1] + 20) * S], fill=(62, 62, 64), width=int(1.4 * S))
    for y, name, c in zip(G.PIN_Y, G.PIN_SOURCES, G.PIN_COLORS):
        dim = tuple(int(0.62 * v + 0.38 * q) for v, q in zip(c, G.ENAMEL))
        d.line([(G.PIN_X[0] - 40) * S, y * S, G.PIN_X[-1] * S, y * S], fill=dim, width=int(2.4 * S))
        dot(d, x0 + 22, y, c)
        assert text(d, x0 + 36, y, name, 22, G.INK, "lm", 0.3) < 112, name
        for x in G.PIN_X:
            d.ellipse([(x - 23) * S, (y - 23) * S, (x + 23) * S, (y + 23) * S], fill=G.ENAMEL, outline=dim, width=int(2.4 * S))
    x = G.PATCH_KEYS[-1][2] + 26
    for n, line in enumerate(("Tap a jack to plug it in or pull it out.", "The knobs set how much, either way.")):
        assert x + text(d, x, 565 + 27 * n, line, 22, G.SOFT, "lm", 0.2, "medium") < x1 - 16, line


def dot(d, x, y, c, r=7):
    d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=c, outline=G.TAB, width=int(1.2 * S))


def key_faces(im, page, lit):
    d = ImageDraw.Draw(im)
    for (x0, y0, x1, y1), label, stripe in G.keys(page):
        face = G.AMBER if lit else G.IVORY
        d.rectangle([(x0 - 4) * S, (y0 - 4) * S, (x1 + 4) * S, (y1 + 4) * S], fill=face)
        cx = (x0 + x1) / 2.0
        if stripe:
            d.ellipse([(x0 + 16) * S, ((y0 + y1) / 2 - 10) * S, (x0 + 36) * S, ((y0 + y1) / 2 + 10) * S], fill=stripe, outline=G.KEY_INK, width=int(2 * S))
            cx += 16
        text(d, cx, (y0 + y1) / 2.0, label, 24, G.KEY_INK, "mm", 1.2)
    return im


def paint(page, ground):
    im = ground.copy()
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for caption, box, _ in G.columns(page):
        frame(d, box, caption)
    for box, title in G.frames(page):
        frame(d, box, title)
    if page == "LADDERZ":
        text(d, G.OVER_LED[0] - 18, G.OVER_LED[1], "OVERLOAD", 20, G.INK, "rm", 1.0)
    if page == "PATCH":
        patchbay(d)
    for i, cell, name in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        steps = len(par[7]) if par[6] == "choice" else par[4] - par[3] + 1 if par[6] == "int" else 0      # one mark per choice or whole step
        scale(d, p["knob"][0], p["knob"][1], par[3] == -par[4], steps)
        nx = p["name"][0]
        if page == "PATCH":
            for k in range(2):                                  # the two rows this knob is for
                dot(d, cell[2] - 32 + 18 * k, (p["window"][1] + p["window"][3]) / 2.0, G.PIN_COLORS[2 * G.PIN_AMOUNTS.index(name) + k])
        assert nx + text(d, nx, p["name"][1], name, 22, G.INK, "lm", 0.3) <= cell[2] - 1, "name too wide: " + name
    for (pg, c), lines in G.SMALL.items():
        if pg == page:
            x0, y0, _, _ = G.cell_rect(page, c, len(panel.pages[page][c][1]))
            for n, line in enumerate(lines):
                assert text(d, x0 + 14, y0 + 30 + 29 * n, line, 23, G.SOFT, "lm", 0.2, "medium") < 262, line
    for box, title, x, y, room, paragraphs in G.notes(page):
        frame(d, box, title)
        for n, para in enumerate(paragraphs):
            y += G.NOTE_GAP if n else 0
            for line in wrap(para, G.NOTE_SIZE, room, 0.2, "medium"):
                text(d, x, y, line, G.NOTE_SIZE, G.SOFT, "lm", 0.2, "medium")
                y += G.NOTE_PITCH
        assert y - G.NOTE_PITCH + 12 < box[3] - 6, "notes too long on " + page
    if G.keys(page):
        key_faces(im.copy(), page, True).save(os.path.join(OUT, G.plate(page, "lit")))
        key_faces(im, page, False)
    im.save(os.path.join(OUT, G.plate(page, "print")))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    ground = enamel()
    for page in G.PAGES:
        paint(page, ground)
    print("print: %d pages" % len(G.PAGES))
