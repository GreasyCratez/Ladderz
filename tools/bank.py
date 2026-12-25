"""Factory programs of GreasyCratez Ladderz -> src/ld_bank.h.

    python tools/bank.py              writes the bank with the level trims of tools/bank_levels.json (if there is one)
    python tools/bank.py --no-level   writes it without trims (what tests/probe --level measures)

A program is the panel's defaults plus changes. Every setting is our own, made for this engine; no factory data of any instrument
is used. Short forms: src/dst names in c1..c4, step rows as lists (a pitch, b, k = row C, g = gate).
"""
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import panel  # noqa: E402

P = {p[0]: p for p in panel.params}
TRI, SHARK, SAW, RAMP, SQR, PUL, SIN = range(7)
F32, F16, F8, F4, F2 = range(5)
LOW, T32, T16, T8, T4, T2 = range(6)
MONO, DUO, ST4, ST8, P4, P6 = range(6)
L24, L12, M24, M12 = range(4)
PLAY, SLIDE, REST, SKIP = range(4)
OFF, KEYS, LATCH, UP, DOWN, UPDN = range(6)
D2, D4, D8D, D8, D8T, D16, D16T, D32 = range(8)
FREE, B4, B2, B1, H2, Q4, E8D, E8, E8T, S16, S32 = range(11)


def cab(n, src, dst, amt, lag=1):
    return {"c%dsrc" % n: panel.CSRC.index(src), "c%ddst" % n: panel.CDST.index(dst), "c%damt" % n: amt, "c%dlag" % n: lag}


def pins(*names, env=50, lfo=50, osc=50, touch=50):
    """Plugs pins on the patchbay, "Source > Target" each; the amounts of its four pairs of rows."""
    out = {"att1": env, "att2": lfo, "att3": osc, "att4": touch}
    for q in names:
        src, dst = q.split(" > ")
        out["pin%d%d" % (panel.PIN_ROWS.index(src), panel.PIN_COLS.index(dst))] = 1
    return out


def steps(a=None, b=None, k=None, g=None):
    out = {}
    for key, row in (("a", a), ("b", b), ("k", k), ("g", g)):
        for i, v in enumerate(row or []):
            out["%s%d" % (key, i + 1)] = v
    return out


def row(which, dst, amt, lag=1):
    return {which + "dst": panel.RDST.index(dst), which + "amt": amt, which + "lag": lag}


def bank(*v):
    return {"fb%d" % i: x for i, x in enumerate(v)}


def pr(name, *parts, **kw):
    d = {}
    for q in parts:
        d.update(q)
    d.update(kw)
    if "sus" in d:
        d["as"] = d.pop("sus")
    return name, d


BASS = dict(voices=MONO, r1=F16, r2=F16, r3=T32, smix=0, velf=35, vela=30, fkey=33, spread=0, drift=14, ar=90, bass=75)
LEAD = dict(voices=MONO, gmode=1, glide=70, smix=14, emix=22, etime=3, efb=34, ldelay=350, lpitch=16, vela=25, ar=140)
POLY = dict(voices=P6, spread=55, drift=30, smix=16)
SEQ = dict(voices=MONO, smode=KEYS, sdiv=D16, r1=F16, r2=F16, r3=T32, vela=20, fkey=20, spread=0, smix=6)
HIT = dict(voices=P4, sus=0, spread=20, vela=60)

PROGRAMS = [
    pr("Ladder Init"),
    # ----- basses
    pr("Three Rungs", BASS, l1=85, l2=80, l3=62, w1=SAW, w2=SAW, w3=SAW, drive=46, cutoff=130, emph=34, contour=46, fa=1, fd=330, fs=14, ad=1200, sus=70, fine2=7, fine3=-6),
    pr("Overload Bass", BASS, l1=90, l2=84, l3=70, w1=SAW, w2=SQR, w3=SAW, drive=74, loop=52, looptone=30, cutoff=110, emph=26, contour=44, fd=420, fs=20, bias=38, ad=1500, sus=75),
    pr("Round Tone", BASS, l1=88, l2=0, l3=54, w1=TRI, w3=SQR, drive=24, cutoff=210, emph=8, contour=16, fd=220, fs=30, sus=85),
    pr("Rubber Step", BASS, l1=86, l2=66, w1=SQR, w2=SAW, r2=F8, drive=36, cutoff=95, emph=62, contour=50, fa=1, fd=170, fs=6, ad=600, sus=45, trig=1),
    pr("Pedal Notes", BASS, l1=80, l2=78, w1=SHARK, w2=SHARK, drive=55, cutoff=170, emph=18, contour=22, fa=6, fd=900, fs=45, aa=5, ar=420, sus=88, smix=8, glide=25, gmode=1),
    pr("Pick Bass", BASS, l1=82, l2=70, w1=PUL, pw1=28, w2=SAW, drive=30, hpf=42, cutoff=240, emph=30, contour=52, fa=0.5, fd=85, fs=8, ad=700, sus=25, ar=60, velf=55),
    pr("Low End Growl", BASS, l1=86, l3=74, l2=40, w1=SAW, w3=PUL, pw3=34, drive=60, cutoff=180, emph=48, contour=20, fd=600, fs=40, lrate=5.8, llow=22, lwheel=0, wheel=1, circuit=M24, sus=85),
    pr("Pillow Sub", BASS, l1=0, l2=86, l3=60, w2=TRI, w3=SIN, drive=12, cutoff=160, emph=0, contour=8, fd=160, fs=30, sus=95, ar=150, vcadrive=38),
    pr("Bite the Cable", BASS, cab(1, "VCO 2", "Low Pass", 34), l1=88, l2=0, w1=SAW, w2=SQR, r2=F8, semi2=7, drive=50, cutoff=150, emph=52, contour=46, fd=260, fs=12, sus=50, circuit=M24),
    pr("Slack Bass", BASS, l1=84, l2=60, w1=PUL, pw1=40, pwm=28, pwmrate=0.4, w2=SAW, drive=34, cutoff=160, emph=40, contour=42, fdelay=60, fa=30, fd=300, fs=18, sus=70),
    # ----- leads
    pr("Lucky Lead", LEAD, l1=84, l2=74, w1=SAW, w2=SAW, fine2=9, r1=F8, r2=F8, drive=52, cutoff=640, emph=30, contour=34, fa=12, fd=700, fs=45, sus=90, glide=95),
    pr("Tall Square", LEAD, l1=86, l2=0, w1=SQR, drive=36, cutoff=900, emph=14, contour=20, fa=3, fd=300, fs=55, sus=90, fkey=80, glide=55),
    pr("Sync Tearer", LEAD, l1=0, l2=88, w2=SAW, sync=1, xpitch2=22, xa=2, xr=620, drive=44, cutoff=3400, emph=20, contour=8, sus=90, smix=18),
    pr("Hollow Whistle", LEAD, l1=0, l2=0, noise=11, ncolor=78, cutoff=262, fkey=100, emph=96, contour=0, circuit=M24, velf=0, pressf=0, drive=6, aa=40, ar=220, lpitch=22, lrate=5.4, vcadrive=4),
    pr("Fifth Avenue", LEAD, l1=82, l2=76, l3=50, w1=SAW, w2=SAW, semi2=7, r3=T16, w3=SQR, drive=56, cutoff=520, emph=36, contour=40, fa=6, fd=520, fs=36, sus=85),
    pr("Feedback Solo", LEAD, l1=80, l2=72, w1=SAW, w2=SQR, loop=74, looptone=62, drive=66, cutoff=1100, emph=24, contour=18, fs=60, sus=95, wheel=3, efb=48, emix=30, bias=44),
    pr("Pinched Reed", LEAD, l1=84, w1=PUL, pw1=16, l2=0, hpf=420, hpemph=30, drive=48, cutoff=1500, emph=34, contour=18, fa=22, fd=400, fs=60, aa=14, sus=88, hpkey=60, fkey=90),
    pr("Eight Stack", LEAD, voices=ST8, l1=84, l2=80, w1=SAW, w2=SAW, unidet=38, spread=90, drive=26, cutoff=2600, emph=10, contour=16, fs=50, sus=92, glide=40, lpitch=0),
    pr("Bent Nail", LEAD, l1=78, l2=70, ring=46, ringsrc=0, semi2=7, w1=SQR, w2=SQR, drive=60, cutoff=1300, emph=42, contour=26, fd=900, fs=40, sus=85),
    pr("Two Hands Duo", LEAD, voices=DUO, l1=82, l2=82, w1=SAW, w2=PUL, pw2=32, drive=36, cutoff=780, emph=38, contour=30, fa=4, fd=600, fs=42, hpf=90, gmode=0, glide=60, sus=88),
    pr("Duo Sync Voice", LEAD, voices=DUO, l1=30, l2=86, w2=SAW, sync=1, drive=44, cutoff=2200, emph=26, contour=22, shpitch2=0, xpitch2=9, xr=900, sus=90, hpf=140, gmode=0),
    # ----- brass, keys, strings
    pr("Panel Brass", POLY, l1=80, l2=76, w1=SAW, w2=SAW, fine2=8, drive=28, cutoff=310, emph=16, contour=44, fa=55, fd=700, fs=50, fr=200, aa=24, sus=90, ar=190, velf=40),
    pr("Soft Horns", POLY, l1=80, l2=70, w1=SAW, w2=SHARK, drive=18, cutoff=240, emph=10, contour=34, fa=120, fd=1100, fs=55, aa=70, sus=90, ar=320, pressf=45, smix=22),
    pr("Stab Section", POLY, l1=82, l2=78, l3=40, w1=SAW, w2=SAW, w3=SQR, drive=44, cutoff=360, emph=28, contour=50, fa=3, fd=240, fs=12, ad=500, sus=20, ar=110, smix=20),
    pr("Electric Clavier", POLY, l1=82, w1=PUL, pw1=18, l2=46, w2=PUL, pw2=12, r2=F4, hpf=170, drive=34, cutoff=520, emph=38, contour=50, fa=0.5, fd=300, fs=10, ad=900, sus=10, ar=70, velf=60, smix=6),
    pr("Tine Panel", POLY, l1=80, w1=SIN, l2=0, l3=0, w3=SIN, r3=T2, fm=26, fmmode=1, drive=14, cutoff=5200, emph=0, contour=0, ad=2200, sus=0, ar=260, velf=20, vela=65, smix=20),
    pr("Rock Organ", POLY, l1=78, l2=60, l3=54, w1=SQR, w2=SQR, w3=SQR, r1=F16, r2=F8, r3=T4, drive=40, cutoff=1500, emph=6, contour=10, fd=60, fs=10, aa=2, sus=100, ar=40, vela=10, velf=5, lamp=18, lrate=6.2, smix=24),
    pr("Plucked Wire", POLY, l1=82, w1=RAMP, l2=52, r2=F4, w2=PUL, pw2=24, cutoff=420, emph=22, contour=60, fa=0.5, fd=190, fs=0, ad=1100, sus=0, ar=400, drive=20, velf=55, smix=26, emix=14),
    pr("String Shelf", POLY, l1=76, l2=76, w1=SAW, w2=PUL, pw2=44, pwm=46, pwmrate=0.7, hpf=210, drive=14, cutoff=2300, emph=4, contour=6, aa=260, sus=95, ar=900, smix=26, bmix=60, bspread=80),
    pr("Bamboo Row", POLY, l1=70, w1=TRI, noise=26, ncolor=80, cutoff=700, emph=40, fkey=100, contour=18, fa=8, fd=160, fs=20, aa=18, sus=70, ar=200, circuit=M24, smix=30, drive=12),
    pr("Bell Tower", POLY, l1=0, l2=0, ring=84, ringsrc=0, w1=SIN, w2=SIN, r1=F4, r2=F4, semi2=5, fine2=30, drive=10, cutoff=9000, contour=0, emph=0, ad=3800, sus=0, ar=1900, smix=34, emix=16, vela=55),
    # ----- pads and slow things
    pr("Blue Enamel Pad", POLY, l1=76, l2=76, l3=40, w1=SAW, w2=SAW, w3=TRI, fine2=9, fine3=-8, drive=16, cutoff=420, emph=20, contour=30, fa=1400, fd=3000, fs=60, fr=1800, aa=700, sus=92, ar=1700, smix=30, spread=80),
    pr("Slow Tide", POLY, l1=74, l2=74, w1=SHARK, w2=SAW, drive=20, cutoff=380, emph=44, contour=0, llow=38, lrate=0.09, lshape=1, aa=900, sus=95, ar=2400, spread=85, smix=36, emix=18, efb=50),
    pr("Notch Walker", POLY, l1=78, l2=78, w1=SHARK, w2=TRI, couple=2, width=2.2, cutoff=700, emph=22, contour=0, llow=44, lrate=0.16, aa=350, sus=95, ar=1300, spread=70, smix=24),
    pr("Band of Glass", POLY, l1=70, l2=70, l3=50, w1=SAW, w2=SAW, r3=T4, w3=SQR, couple=1, width=1.0, cutoff=1100, emph=40, fkey=80, contour=14, fa=800, fd=2200, fs=40, aa=420, sus=90, ar=1800, smix=40, emix=20),
    pr("Twelve Windows", POLY, bank(80, 92, 25, 28, 96, 90, 20, 25, 95, 88, 28, 32, 80, 70), l1=80, l2=78, w1=SAW, w2=SAW, bmix=100, bspread=100, drive=24, cutoff=3200, emph=6, contour=0, aa=180, sus=95, ar=900, smix=30),
    pr("Rust and Velvet", POLY, l1=76, l2=66, noise=18, ncolor=20, w1=RAMP, w2=TRI, r2=F16, drive=58, loop=24, cutoff=520, emph=28, contour=24, fa=600, fd=2600, fs=50, aa=260, ar=1200, sus=88, smix=32, circuit=L12, hpf=60),
    pr("Shifted Choir", POLY, l1=74, l2=70, w1=TRI, w2=PUL, pw2=36, pwm=30, drive=14, cutoff=1100, emph=30, contour=12, fsmix=44, fshz=1.6, fsdir=2, fsfb=40, aa=320, sus=94, ar=1400, smix=36),
    pr("Night Watch", POLY, l1=70, l2=70, w1=SAW, w2=SAW, shsrc=0, shclock=3, shlow=22, shlag=90, shpan=40, drive=18, cutoff=560, emph=46, contour=10, aa=240, sus=90, ar=1500, smix=34, emix=26, efb=52),
    # ----- sequences and arpeggios
    pr("Eight Step Run", SEQ, steps([0, 0, 12, 0, 3, 0, 10, 7], [80, 25, 55, 20, 100, 30, 65, 45], None, [0] * 8), row("b", "Low Pass", 38), l1=86, l2=80, w1=SAW, w2=SAW, drive=46, cutoff=130, emph=40, contour=34, fd=170, fs=8, ad=500, sus=30, sgate=50),
    pr("Motorway at Night", SEQ, steps([0, 0, 0, 12, 0, 0, 10, 12], [30, 40, 50, 60, 70, 80, 90, 60]), row("b", "Low Pass", 30, 120), l1=84, l2=78, w1=SAW, w2=SQR, fine2=10, drive=40, cutoff=150, emph=46, contour=30, fd=130, fs=6, ad=380, sus=20, emix=30, etime=1, efb=46, spread=20),
    pr("Slide Rule", SEQ, steps([0, 0, 12, 3, 0, -2, 0, 7], [60, 30, 90, 40, 100, 20, 70, 50], [100, 40, 60, 100, 40, 60, 100, 50], [0, 0, 0, 1, 0, 0, 2, 1]), row("b", "Low Pass", 34), row("c", "Accent", 40), l1=90, l2=0, w1=SAW, drive=58, cutoff=170, emph=74, contour=34, fd=210, fs=0, ad=900, sus=20, sslide=55, circuit=L24, bass=40),
    pr("Latched Machine", SEQ, steps([0, 7, 12, 7, 0, 7, 15, 14], [20, 80, 40, 100, 30, 70, 50, 90]), row("b", "Low Pass", 32), smode=LATCH, l1=80, l2=74, w1=PUL, pw1=30, w2=SAW, r1=F8, r2=F16, drive=38, cutoff=260, emph=42, contour=28, fd=150, fs=10, ad=420, sus=22, emix=24, efb=42),
    pr("Climbing Rungs", POLY, smode=UP, sdiv=D16, soct=3, sgate=45, l1=80, l2=66, w1=SAW, w2=SQR, r2=F4, drive=26, cutoff=420, emph=30, contour=40, fd=200, fs=8, ad=520, sus=12, ar=160, emix=28, etime=3, efb=44, smix=18),
    pr("Up and Down Stairs", POLY, steps(None, [20, 40, 60, 80, 100, 80, 60, 40]), row("b", "Low Pass", 34, 60), smode=UPDN, sdiv=D16T, soct=2, sgate=60, l1=78, l2=70, w1=PUL, pw1=34, w2=PUL, pw2=20, drive=22, cutoff=520, emph=38, contour=22, fd=220, fs=12, sus=30, smix=24, slen=8),
    pr("Chord Conveyor", POLY, steps([0, 0, 0, 0, 0, 0, 0, 0], [90, 30, 60, 20, 100, 40, 70, 30], [100, 30, 60, 30, 90, 30, 70, 50], [0, 0, 2, 0, 0, 2, 0, 0]), row("b", "Low Pass", 36), row("c", "Accent", 50), smode=KEYS, sdiv=D16, sgate=35, l1=80, l2=78, w1=SAW, w2=SAW, drive=32, cutoff=360, emph=26, contour=36, fd=150, fs=6, ad=400, sus=16, ar=120, emix=20, spread=70),
    pr("Uneven Clock", SEQ, steps([0, 12, 7, 3, 0, 10, 5, 7], [50, 50, 50, 50, 50, 50, 50, 50], [30, 70, 50, 20, 90, 50, 40, 60]), row("b", "Low Pass", 0), row("c", "Step Time", 60), l1=82, l2=60, w1=SQR, w2=TRI, r1=F8, r2=F16, drive=30, cutoff=420, emph=44, contour=36, fd=140, fs=4, ad=340, sus=8, emix=34, efb=55, smix=26, sdiv=D8),
    pr("Pendulum Bells", POLY, steps([0, 4, 7, 11, 12, 16, 19, 23], [40] * 8), smode=KEYS, sdir=2, sdiv=D8, sgate=70, ring=66, l1=30, l2=0, w1=SIN, w2=SIN, semi2=7, r2=F4, drive=8, cutoff=7000, contour=0, ad=1400, sus=0, ar=900, smix=36, emix=26, efb=50),
    pr("Dice and Wires", SEQ, steps([0, 3, 5, 7, 10, 12, 15, 17], [10, 90, 30, 70, 50, 100, 20, 60], [80, 20, 60, 100, 40, 70, 30, 90]), row("b", "Low Pass", 44), row("c", "Pan", 60), sdir=3, sdiv=D16, l1=84, l2=50, w1=SAW, w2=SQR, r1=F8, sync=1, drive=40, cutoff=240, emph=50, contour=26, fd=120, fs=4, ad=300, sus=10, emix=26, smix=20),
    # ----- percussion
    pr("Tom Family", HIT, l1=90, l2=0, w1=SIN, r1=F16, xpitch=14, xa=0.5, xr=70, noise=14, ncolor=30, cutoff=900, contour=20, fd=60, fs=0, ad=420, ar=300, drive=44, smix=16, fkey=60),
    pr("Kick Circuit", HIT, voices=MONO, l1=92, l2=0, w1=SIN, r1=F32, xpitch=38, xa=0.5, xr=52, cutoff=1400, contour=0, emph=0, ad=460, ar=260, drive=58, vcadrive=60, bias=30, smix=0, fkey=0, noise=6),
    pr("Snare Wires", HIT, l1=70, l2=54, w1=TRI, w2=TRI, r2=F8, semi2=5, xpitch=9, xa=0.5, xr=30, noise=78, ncolor=88, hpf=130, cutoff=5200, contour=10, fd=80, fs=0, ad=190, ar=150, drive=52, smix=20, fkey=0),
    pr("Metal Hat", HIT, l1=0, l2=0, ring=70, w1=SQR, w2=SQR, r1=F2, r2=F2, semi2=6, fine2=37, noise=40, ncolor=100, hpf=5200, hpemph=40, cutoff=16000, contour=0, ad=70, ar=60, drive=40, smix=0, fkey=0),
    pr("Ladder Blip", HIT, noise=3, l1=0, l2=0, cutoff=262, fkey=100, emph=96, circuit=M24, contour=36, fa=0.5, fd=55, fs=0, ad=260, ar=200, velf=10, drive=4, smix=28, emix=16),
    pr("Wood Shop", HIT, l1=80, w1=TRI, l2=0, ring=34, xpitch=12, xa=0.5, xr=14, couple=1, width=1.4, cutoff=900, fkey=100, emph=50, contour=6, ad=110, ar=100, drive=40, smix=24, semi2=6),
    # ----- effects and drones
    pr("Robot Thinking", l1=84, l2=0, w1=SQR, voices=P4, shpitch=19, shclock=5, shlow=30, cutoff=900, emph=52, contour=0, drive=30, emix=30, efb=50, smix=22, sus=90, ar=200),
    pr("Wind Tunnel", POLY, l1=0, l2=0, noise=70, ncolor=78, cutoff=600, emph=74, fkey=100, llow=16, lrate=0.21, circuit=M24, contour=0, aa=900, sus=95, ar=1800, smix=40, shlow=12, shclock=0, shlag=600, drive=20),
    pr("Barber Drone", POLY, l1=80, l2=70, l3=56, w1=SAW, w2=SAW, fsmix=62, fshz=0.35, fsdir=2, fsfb=78, drive=30, cutoff=1500, emph=20, contour=0, aa=600, sus=95, ar=2600, smix=34),
    pr("Engine Room", POLY, cab(1, "VCO 3", "VCO 1", 46), cab(2, "Noise", "Low Pass", 28), cab(3, "S+H", "Loop", 40), l1=84, l2=50, l3=0, r3=T32, w3=SQR, r1=F16, drive=62, loop=30, cutoff=700, emph=34, contour=10, aa=80, sus=92, ar=700, smix=30, hpf=40),
    pr("Radio Between", POLY, cab(1, "VCO 3", "Level", 80), l1=80, l2=0, l3=0, w3=SIN, r3=T8, key3=0, semi3=5, ring=40, ringsrc=1, drive=34, couple=1, width=1.6, cutoff=1300, emph=30, contour=0, fsmix=30, fshz=140, fsdir=1, aa=40, ar=500, smix=36, emix=30, efb=60),
    pr("Spring Kicked", POLY, noise=88, ncolor=50, l1=0, l2=0, ad=14, sus=0, ar=14, cutoff=5000, contour=0, drive=50, smix=100, sdecay=86, stension=30, stone=70, vela=70),
    pr("Falling Ladder", POLY, cab(1, "Filt Env", "VCO 1", 60), cab(2, "Filt Env", "VCO 2", 58), l1=82, l2=80, fa=1, fd=2600, fs=0, fr=2600, w1=SAW, w2=SAW, cutoff=300, emph=40, contour=54, drive=44, sus=80, ar=2400, emix=34, efb=60, smix=36),
    pr("Repeat Trigger", SEQ, smode=OFF, repeat=1, lrate=9, lshape=3, cutoff=200, emph=56, contour=44, fa=0.5, fd=70, fs=0, ad=90, sus=0, l1=86, l2=74, w1=SAW, w2=PUL, pw2=24, drive=46, emix=28, efb=48, smix=18, lpitch=0, voices=MONO),
    # ----- the patchbay (added in 0.3.0, so they come last)
    pr("Pinboard Bass", BASS, pins("VCO 3 > Low Pass", "Velocity > Emphasis", osc=44, touch=30), l1=88, l2=70, l3=0, w1=SAW, w2=SQR, w3=TRI, r3=T16, fine2=6, drive=48, cutoff=140, emph=28, contour=46, fd=300, fs=16, ad=1100, sus=65),
    pr("Pressure Choir", POLY, pins("Press > Low Pass", "Press > Emphasis", "LFO > Pan", "LFO > Width", lfo=30, touch=40), w1=PUL, pw1=40, w2=PUL, pw2=34, l1=72, l2=70, l3=30, fine2=7, lrate=0.4, cutoff=620, emph=22, contour=18, fa=500, fd=1800, fs=60, aa=260, sus=92, ar=1300, smix=26, emix=16),
    pr("Noise in the Reed", LEAD, pins("Noise > Low Pass", "Noise > VCO 2", "Velocity > Low Pass", osc=40, touch=22), w1=PUL, pw1=22, w2=SHARK, l1=80, l2=58, l3=0, drive=38, cutoff=900, emph=36, contour=22, fa=30, fd=400, fs=55, aa=24, sus=90),
    pr("Eight Random Steps", SEQ, pins("S+H > Low Pass", "S+H > Pan", "S+H > Emphasis", lfo=36), steps(a=[0, 0, 12, 0, 7, 0, 10, 3], g=[PLAY, PLAY, PLAY, REST, PLAY, SLIDE, PLAY, PLAY]), l1=86, l2=68, w1=SAW, w2=SQR, drive=42, cutoff=420, emph=46, contour=36, fd=170, fs=8, ad=400, sus=30, shclock=2, shsrc=0, emix=20),
    pr("Bent Contour", LEAD, pins("Filt Env > VCO 2", "AR Env > Width", env=72), sync=1, w1=PUL, pw1=45, w2=SAW, l1=40, l2=88, l3=0, drive=44, cutoff=1500, emph=24, contour=26, fa=4, fd=900, fs=18, xa=300, xr=600, aa=2, sus=88),
    pr("Bell Through a Fence", HIT, pins("VCO 3 > Level", "VCO 3 > VCO 2", "Filt Env > High Pass", env=26, osc=58), w1=TRI, w2=SIN, w3=SIN, r2=F4, r3=T4, semi3=7, l1=70, l2=66, l3=0, drive=20, cutoff=3200, emph=12, contour=20, fd=900, ad=1500, ar=1100, smix=30, spread=50),
    pr("Breathing Cabinet", POLY, pins("LFO > Low Pass", "LFO > Level", "AR Env > High Pass", env=24, lfo=34), l1=80, l2=78, l3=44, w1=SAW, w2=SAW, w3=TRI, fine2=8, fine3=-7, lsync=B1, lshape=1, cutoff=780, emph=34, contour=12, drive=40, xa=900, xr=1500, aa=300, sus=94, ar=1500, smix=28),
    pr("Backward Brass", POLY, pins("AR Env > Low Pass", "Press > Pitch", env=-52, touch=18), l1=84, l2=80, l3=0, w1=SAW, w2=SAW, fine2=6, drive=50, cutoff=1900, emph=20, contour=10, fa=60, fd=700, fs=70, xa=12, xr=420, aa=26, sus=90, ar=260),
]


def resolve(d):
    vals = {}
    for q, v in d.items():
        assert q in P, q
        lo, hi = P[q][3], P[q][4]
        assert lo <= v <= hi, (q, v)
        vals[q] = v
    return vals


def main():
    lev = HERE / "bank_levels.json"
    trims = json.loads(lev.read_text()) if lev.exists() and "--no-level" not in sys.argv else {}
    names = [e[0] for e in PROGRAMS]
    assert len(set(names)) == len(names) and all(len(n) <= 20 for n in names), [n for n in names if len(n) > 20]
    out = ["// Generated by tools/bank.py - do not hand-edit.", "#pragma once", '#include "ld_params.h"', "", "namespace ld {",
           "struct ProgramValue { int id; float v; };", "struct Program { const char* name; const ProgramValue* set; int count; };"]
    rows = []
    for n, (name, d) in enumerate(PROGRAMS):
        try:
            vals = resolve(d)
        except AssertionError as e:
            raise SystemExit("%s: %s" % (name, e))
        vals["volume"] = max(-40.0, min(6.0, round(-6.0 + trims.get(name, 0.0), 1)))
        out.append("constexpr ProgramValue kSet%d[] = {%s};" % (n, ", ".join("{p_%s, %.3ff}" % (k, v) for k, v in vals.items())))
        rows.append('    {"%s", kSet%d, %d},' % (name, n, len(vals)))
    out += ["constexpr Program kPrograms[] = {"] + rows + ["};", "constexpr int kProgramCount = %d;" % len(rows), "} // namespace ld"]
    (HERE.parent / "src/ld_bank.h").write_text("\n".join(out) + "\n", encoding="utf-8")
    print("bank: %d programs, %d trims" % (len(rows), len(trims)))


if __name__ == "__main__":
    main()
