"""panel_geom.py - where everything sits on Ladderz's fourteen pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one file, so
the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees: a rectangle on the panel stays a rectangle on the screen and a point
of the panel's top lands exactly where it is written here. Things that stand up shift upwards by height * sin(TILT) * PPU pixels.

The instrument: a 1970s studio modular in a walnut cabinet. Every Q-Link column is a module of its own: a black panel with
aluminium edges, screws and white print; fluted black knobs on a skirt with a white line and a spun aluminium cap, a printed 0 to 10
scale round each. Ivory keys that light up amber. Original drawing, no maker's names or marks but our own.
"""
import math
import os

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
ST = math.sin(math.radians(TILT))
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each side of the case, in screen pixels
KNOB = (0.37, 0.24)               # skirt radius and height, in units (1 unit = PPU pixels). Low: a tall knob hides its own line at 12 o'clock
GRIP = 0.64                       # the fluted grip's radius, in skirt radii
CAP = 0.44                        # the aluminium cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock
KEY_Z = 0.10                      # how far a key stands out of the panel

HEADER = (44, 12, W - 44, 57)      # the title panel; walnut shows above it
HEADER_Y = 34                     # centre line of its print
TRUNKS = [838, 876, 914]          # its hardware, all for show: three trunk jacks, the mains switch and its jewel lamp
MAINS, JEWEL = 960, 1002
LIP_TOP, LIP_BOT = 8, 623         # the cabinet's edge above and below
COL_TOP, COL_BOT = 64, 620        # a column's printed frame
TAB_H = 26                        # its title tab
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42                        # a read-out's glass

# ---- the colours every tool shares (RGB) -----------------------------------------------------------------------------
ENAMEL = (30, 30, 32)              # the modules' black as painted; the bake lands near it
INK = (250, 251, 250)             # print
SOFT = (226, 226, 222)            # notes, the page's description
RULE = (150, 151, 152)            # frames' thin lines, small scale marks
TAB = (12, 12, 13)                # outlines on the black
TAB_TEXT = (250, 250, 246)
BLACK = (22, 23, 26)              # the knobs
AMBER = (246, 150, 52)            # what the filters let through, the focus outline, the bipolar zeros
IVORY = (226, 220, 202)           # the keys
KEY_INK = (28, 30, 34)
WARM = (252, 242, 222)            # live text on dark glass


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if page == "LADDERZ" else (986, 250, 8) if page == "PATCH" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 57, y0 + 70), name=(x0 + 120, y0 + 46), window=(x0 + 111, y0 + 62, x1 - 5, y0 + 62 + WIN_H))


# ---- LADDERZ's left side: the picture and the six voice keys -----------------------------------------------------------
SPEC_FRAME = (44, COL_TOP, 462, 436)
SPEC_GLASS = (58, 98, 448, 424)
BAR_X, BAR_Y, BAR_W, BAR_H = 83, 106, 17, 280        # twenty bars of ten segments
BAR_AXIS = 404                                        # centre line of the frequencies under them
VOICE_FRAME = (44, 444, 462, 620)
VOICE_KEYS = [(60 + 134 * (i % 3), 478 + 68 * (i // 3), 178 + 134 * (i % 3), 534 + 68 * (i // 3)) for i in range(6)]
OVER_LED = (430, 79)
# ---- PATCH's left side: the patchbay, 8 sources by 8 targets, and its three keys ------------------------------------------
FIELD = (44, COL_TOP, 978, COL_BOT)
PIN_X = [232 + 98 * c for c in range(8)]
PIN_Y = [125 + 55 * r for r in range(8)]
PIN_BOX = (43, 27, 25)            # a pin's touch area: half its width, how far up, how far down
PIN_COLORS = [(214, 62, 46), (232, 122, 44), (238, 186, 56), (98, 176, 98), (64, 168, 172), (84, 128, 208), (156, 112, 200), (232, 226, 208)]
PIN_SOURCES = ["FILT EG", "AR EG", "LFO", "S+H", "VCO 3", "NOISE", "VELOCITY", "PRESSURE"]
PIN_TARGETS = ["PITCH", "VCO 2", "WIDTH", "LO-PASS", "HI-PASS", "EMPH", "LEVEL", "PAN"]
PIN_AMOUNTS = ["CONTOURS", "LFO + S+H", "VCO + NOISE", "TOUCH"]
PATCH_KEYS = [(60 + 182 * i, 550, 230 + 182 * i, 606) for i in range(3)]


def pin_rect(r, c):
    x, y = PIN_X[c], PIN_Y[r]
    return (x - PIN_BOX[0], y - PIN_BOX[1], x + PIN_BOX[0], y + PIN_BOX[2])

def step_led(c):
    x0, w, gap = columns_x("STEPS 1-4")
    return (x0 + (w + gap) * c + w - 36, COL_TOP + 15)


def glasses(page):
    return [SPEC_GLASS] if page == "LADDERZ" else []


def keys(page):
    """[(rectangle, label, colour of its stripe or None)] for the keys baked into a page."""
    if page == "LADDERZ":
        return [(q, v.upper(), None) for q, v in zip(VOICE_KEYS, panel.VOICES)]
    if page == "PATCH":
        return [(q, n, None) for q, n in zip(PATCH_KEYS, ["CLASSIC", "REPATCH", "CLEAR"])]
    return []


def frames(page):
    """Frames that are not Q-Link columns."""
    return [(SPEC_FRAME, "THE CARVE"), (VOICE_FRAME, "VOICES")] if page == "LADDERZ" else [(FIELD, "PATCHBAY")] if page == "PATCH" else []


# ---- what is on each page -------------------------------------------------------------------------------------------
PAGES = [t[0] for t in panel.TABS]
SUBTITLE = {
    "LADDERZ": "east coast modular synthesizer", "OSC": "three oscillators", "MIX": "pulse width, noise, ring and overload",
    "FILTER": "two ladders and the coupler between them", "ENV": "three contours and what sets them off", "PATCH": "eight sources, eight targets",
    "CABLES": "four extra cables, any source to any target", "MOD": "LFO, sample and hold", "SEQ": "eight steps, three rows, arpeggiator",
    "STEPS 1-4": "pitch, two free rows, gate", "STEPS 5-8": "pitch, two free rows, gate", "FX": "spring tank, echo, frequency shifter",
    "BANK": "fourteen fixed filters", "PLAY": "keys, stacking, tuning",
}
# Notes: (column, title, paragraphs). They fill the columns a page does not use; panel_paint breaks the lines.
NOTES = {
    "MIX": [(3, "WHY IT GROWLS", ["Drive on the first page pushes the mixer. It bends before the filters, so the filters have more to carve.",
                                  "Feedback sends the output back in. A little thickens, a lot snarls. Loop Tone and Phase set how.",
                                  "Bias makes the bend lopsided: warmer, more even harmonics."])],
    "FX": [(3, "IN THIS ORDER", ["Filter bank, frequency shifter, echo, spring tank.",
                                 "Shift under 1 Hz with Repeat up: endless rising or falling. Stereo sends one side up and the other down.",
                                 "A slack spring chirps low and slow, a tight one quick and bright."])],
    "PLAY": [(2, "START HERE", ["Hold a note. Turn Cutoff, then Contour, then Emphasis. The amber bars are what the filters let through.",
                                "Raise Drive and Feedback until the red lamp flickers.", "Stack 4 and 8 play one fat note. Duo gives two hands an oscillator each."]),
             (3, "TRY THIS", ["Emphasis at full, no oscillators, Key Follow at 100: the filter is the voice.",
                              "On PATCH, VCO 3 into LO-PASS: grit.", "Row B to Low Pass, then draw a tune with the B knobs."])],
}
# A few words in the free cells under a short column: (page, column) -> lines
SMALL = {
    ("FILTER", 2): ["Band Pass and Notch tie", "the high-pass to Cutoff.", "Width is the distance", "between the two filters.", "", "Off: two filters in a row,",
                    "each with its own knob."],
    ("SEQ", 2): ["Any row can go to", "any of 13 places."],
    ("SEQ", 3): ["Accent and Step Time", "are only for the rows."],
}
NOTE_SIZE, NOTE_PITCH, NOTE_GAP = 23, 29, 14

NAMES = {
    "fkey": "KEY FOLLOW", "smix": "SPRING", "loop": "FEEDBACK", "fm": "VCO 3 FM", "fmmode": "FM TYPE", "key3": "VCO 3 KEYS", "pwm": "WIDTH MOD", "pwmrate": "WIDTH RATE",
    "noise": "NOISE", "ncolor": "COLOR", "ring": "RING MOD", "ringsrc": "RING INPUT", "fmlp": "VCO 3 > LOW", "velf": "VELO > LOW", "hpf": "HIGH PASS", "hpemph": "EMPHASIS",
    "hpenv": "CONTOUR", "hpkey": "KEY FOLLOW", "couple": "COUPLER", "width": "WIDTH", "vela": "VELO > LOUD", "pressf": "PRESS > LOW", "xpitch": "TO PITCH", "xpitch2": "TO VCO 2",
    "fdelay": "FILTER DELAY", "envkey": "KEYS > TIME", "lpitch": "TO PITCH", "llow": "TO LOW", "lamp": "TO LEVEL", "lwheel": "WHEEL ADDS", "shsrc": "INPUT",
    "shclock": "CLOCK", "shlag": "LAG", "shpan": "TO PAN", "shpitch": "TO PITCH", "shpitch2": "TO VCO 2", "shlow": "TO LOW", "shpw": "TO WIDTH", "smode": "RUN", "sdiv": "STEP",
    "sgate": "GATE", "swing": "SWING", "slen": "LENGTH", "sdir": "ORDER", "sslide": "SLIDE TIME", "soct": "OCTAVES", "bdst": "TO", "bamt": "AMOUNT", "blag": "LAG", "cdst": "TO",
    "camt": "AMOUNT", "clag": "LAG", "sdecay": "DECAY", "stone": "TONE", "stension": "TENSION", "emix": "ECHO", "etime": "TIME", "efb": "REPEAT", "etone": "TONE",
    "fsmix": "SHIFTER", "fshz": "SHIFT", "fsdir": "WAY", "fsfb": "REPEAT", "bmix": "BANK MIX", "bspread": "SPREAD", "prio": "PRIORITY", "gmode": "GLIDE MODE",
    "tune": "FINE TUNE", "octave": "OCTAVE", "unidet": "DETUNE", "spread": "SPREAD", "fb0": "BELOW 90", "fb13": "ABOVE 7.5K", "pw1": "WIDTH", "pw2": "VCO 2 WIDTH", "pw3": "VCO 3 WIDTH",
}
for _n in "123":
    NAMES.update({"r" + _n: "RANGE", "w" + _n: "WAVE", "semi" + _n: "TUNE", "fine" + _n: "FINE"})
for _k in "fax":
    NAMES.update({_k + "a": "ATTACK", _k + "d": "DECAY", _k + "s": "SUSTAIN", _k + "r": "RELEASE"})
for _n in range(1, 9):
    NAMES.update({"a%d" % _n: "PITCH", "b%d" % _n: "ROW B", "k%d" % _n: "ROW C", "g%d" % _n: "GATE"})
for _n in range(1, 5):
    NAMES.update({"c%dsrc" % _n: "FROM", "c%ddst" % _n: "TO", "c%damt" % _n: "AMOUNT", "c%dlag" % _n: "LAG"})
for _b in range(1, 13):
    NAMES["fb%d" % _b] = panel._n(panel.BANDS[_b]).upper() + (" HZ" if panel.BANDS[_b] < 1000 else "")
ICONS = {"w1": "wave", "w2": "wave", "w3": "wave", "lshape": "lshape", "couple": "couple"}
ICONS.update({"g%d" % n: "gate" for n in range(1, 9)})


def short(i, page=""):
    pid, name = panel.params[i][:2]
    if page == "PATCH":
        return PIN_AMOUNTS[int(pid[3]) - 1]
    return NAMES.get(pid, name.upper())


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle, printed name)."""
    return [(i, q, short(i, page)) for _, _, col in columns(page) for i, q in col]


def modules(page):
    """Every black panel on a page: (rectangle, title, screws at the bottom too)."""
    return ([(q, t, True) for t, q, _ in columns(page)] + [(q, t, False) for q, t in frames(page)] +
            [(n[0], n[1], True) for n in notes(page)])


SCREW = 13                        # a module's screws, from its corners


def notes(page):
    """(frame rectangle, title, x, first line's centre y, text width, paragraphs) for each block of notes."""
    x0, w, gap = columns_x(page)
    out = []
    for c, title, paragraphs in NOTES.get(page, []):
        assert c >= len(panel.pages[page]), "notes go in a spare column"
        x = x0 + (w + gap) * c
        out.append(((x, COL_TOP, x + w, COL_BOT), title, x + 18, COL_TOP + 54, w - 34, paragraphs))
    return out


def plate(page, kind="plate"):
    return "%s_%s.png" % (kind, page.lower().replace(" ", ""))


CHASSIS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "chassis")
