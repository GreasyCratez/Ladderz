"""The one contract of Ladderz: the parameter list (order and ids are permanent once released), which page and Q-Link
column each parameter is on, and src/ld_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/ld_params.h and refreshes plugin.json
"""
import json
import pathlib

VERSION = "0.3.1"
UID = "Ldrz"
DESCRIPTION = (
    "East Coast modular synthesizer: three oscillators driven into an overloading mixer with a feedback loop, a high-pass and a "
    "low-pass ladder that couple into band-pass or notch, snappy contours, sync, ring modulation, sample and hold, a tap-to-plug patchbay, four patch cables "
    "that also carry audio, a three-row eight-step sequencer with arpeggiator, a fourteen-band fixed filter bank, a frequency shifter, "
    "tape echo and a spring tank. Mono, two-note, unison and up to six voices."
)
root = pathlib.Path(__file__).resolve().parents[1]

RANGES = ["32'", "16'", "8'", "4'", "2'"]
RANGES3 = ["Low", "32'", "16'", "8'", "4'", "2'"]
WAVES = ["Triangle", "Shark", "Saw", "Ramp", "Square", "Pulse", "Sine"]
SYNCS = ["Off", "1 > 2", "1 > 3", "1 > 2+3"]
FMMODES = ["Expo", "Linear"]
RINGS = ["1 x 2", "1 x 3", "2 x 3"]
PHASES = ["Normal", "Flipped"]
CIRCUITS = ["Ladder 24", "Ladder 12", "Module 24", "Module 12"]
COUPLES = ["Off", "Band Pass", "Notch"]
TRIGS = ["Single", "Multi"]
REPEATS = ["Off", "LFO"]
LSHAPES = ["Triangle", "Sine", "Saw Up", "Saw Down", "Square"]
LSYNCS = ["Free", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/8 D", "1/8", "1/8 T", "1/16", "1/32"]
SHSRCS = ["Noise", "VCO 3", "LFO"]
SHCLOCKS = ["LFO", "Keys", "Seq", "1/4", "1/8", "1/16"]
CSRC = ["Off", "Filt Env", "AR Env", "LFO", "S+H", "VCO 2", "VCO 3", "Noise", "Keys", "Velocity", "Press", "Wheel"]
CDST = ["Off", "VCO 1", "VCO 2", "VCO 3", "Width", "Low Pass", "High Pass", "Emphasis", "Level", "Pan", "Loop", "FM"]
RDST = CDST + ["Accent", "Step Time"]
PIN_ROWS = ["Filt Env", "AR Env", "LFO", "S+H", "VCO 3", "Noise", "Velocity", "Press"]          # the patchbay: 8 sources by 8 targets, one pin each
PIN_COLS = ["Pitch", "VCO 2", "Width", "Low Pass", "High Pass", "Emphasis", "Level", "Pan"]
PIN_KEYS = [("mclassic", "Classic"), ("mrepatch", "Repatch"), ("mclear", "Clear Pins")]         # act once and spring back
SMODES = ["Off", "Keys", "Latch", "Arp Up", "Arp Down", "Arp Up-Dn"]
SDIVS = ["1/2", "1/4", "1/8 D", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"]
SDIRS = ["Forward", "Backward", "Pendulum", "Random"]
STEPS = ["Play", "Slide", "Rest", "Skip"]
ETIMES = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
FSDIRS = ["Up", "Down", "Stereo"]
VOICES = ["Mono", "Duo", "Stack 4", "Stack 8", "Poly 4", "Poly 6"]
PRIOS = ["Last", "Low", "High"]
GMODES = ["Always", "Legato"]
WHEELS = ["LFO", "Low Pass", "FM", "Loop"]
BANDS = [90, 125, 175, 250, 350, 500, 700, 1000, 1400, 2000, 2800, 4000, 5600, 7500]        # Hz: a low-pass, twelve bands, a high-pass

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(pid, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((pid, name, val, lo, hi, unit, kind, choices, dec))


def choice(pid, name, opts, index=0):
    add(pid, name, index, 0, len(opts) - 1, "", "choice", opts)


def ms(pid, name, val, lo, hi):
    add(pid, name, val, lo, hi, "ms", "log", dec=1)


def again(pid):
    """A control that also stands on an earlier page."""
    slots.append([p[0] for p in params].index(pid))


# Parameter 0 must be the volume: the MPC nudges it on every load. It stands last in the first page's last column.
page("LADDERZ")
col("OUT")
add("volume", "Volume", -6.0, -40, 6, "dB", dec=1)
out = slots
col("LADDER")
add("cutoff", "Cutoff", 620, 16, 18000, "Hz", "log")
add("emph", "Emphasis", 28)
add("contour", "Contour", 46, -100, 100)
add("fkey", "Key Follow", 50)
col("MIXER")
add("l1", "VCO 1", 80)
add("l2", "VCO 2", 72)
add("l3", "VCO 3", 0)
add("loop", "Feedback", 0)
slots = out
add("drive", "Drive", 30)
ms("glide", "Glide", 1, 1, 5000)
add("smix", "Spring", 12)
slots.append(slots.pop(0))
pages["LADDERZ"] = [pages["LADDERZ"][1], pages["LADDERZ"][2], pages["LADDERZ"][0]]

page("OSC")
col("VCO 1")
choice("r1", "VCO 1 Range", RANGES, 2)
choice("w1", "VCO 1 Wave", WAVES, 2)
add("pw1", "VCO 1 Width", 50, 4, 96)
add("drift", "Drift", 22)
col("VCO 2")
choice("r2", "VCO 2 Range", RANGES, 2)
choice("w2", "VCO 2 Wave", WAVES, 2)
add("semi2", "VCO 2 Tune", 0, -12, 12, "st", "int")
add("fine2", "VCO 2 Fine", 6, -100, 100, "ct")
col("VCO 3")
choice("r3", "VCO 3 Range", RANGES3, 2)
choice("w3", "VCO 3 Wave", WAVES, 2)
add("semi3", "VCO 3 Tune", 0, -12, 12, "st", "int")
add("fine3", "VCO 3 Fine", -5, -100, 100, "ct")
col("CROSS")
choice("sync", "Sync", SYNCS)
add("fm", "VCO 3 FM", 0)
choice("fmmode", "FM Type", FMMODES)
choice("key3", "VCO 3 Keys", ["Off", "On"], 1)

page("MIX")
col("PULSE")
add("pw2", "VCO 2 Width", 50, 4, 96)
add("pw3", "VCO 3 Width", 50, 4, 96)
add("pwm", "Width Mod", 0)
add("pwmrate", "Width Rate", 0.6, 0.05, 20, "Hz", "log", dec=2)
col("NOISE + RING")
add("noise", "Noise", 0)
add("ncolor", "Noise Color", 60)
add("ring", "Ring Mod", 0)
choice("ringsrc", "Ring Input", RINGS)
col("OVERLOAD")
add("bias", "Bias", 20)
add("looptone", "Loop Tone", 45)
choice("loopphase", "Loop Phase", PHASES)
add("vcadrive", "VCA Drive", 20)

page("FILTER")
col("LOW PASS")
choice("circuit", "Circuit", CIRCUITS)
add("bass", "Bass Keep", 60)
add("fmlp", "VCO 3 > Low", 0)
add("velf", "Velo > Low", 25)
col("HIGH PASS")
add("hpf", "High Pass", 10, 10, 6000, "Hz", "log")
add("hpemph", "HP Emphasis", 0)
add("hpenv", "HP Contour", 0, -100, 100)
add("hpkey", "HP Key", 0)
col("COUPLER")
choice("couple", "Coupler", COUPLES)
add("width", "Band Width", 1.5, 0.2, 5, "oct", dec=1)
col("TOUCH")
add("vela", "Velo > Loud", 45)
add("pressf", "Press > Low", 25)
choice("wheel", "Wheel To", WHEELS)
add("bend", "Bend", 2, 1, 24, "st", "int")

page("ENV")
col("FILTER CONTOUR")
ms("fa", "Filt Attack", 2, 0.5, 10000)
ms("fd", "Filt Decay", 420, 2, 20000)
add("fs", "Filt Sustain", 30)
ms("fr", "Filt Release", 260, 2, 20000)
col("LOUDNESS CONTOUR")
ms("aa", "Loud Attack", 1.5, 0.5, 10000)
ms("ad", "Loud Decay", 900, 2, 20000)
add("as", "Loud Sustain", 80)
ms("ar", "Loud Release", 180, 2, 20000)
col("AR CONTOUR")
ms("xa", "AR Attack", 1, 0.5, 10000)
ms("xr", "AR Release", 120, 2, 20000)
add("xpitch", "AR > Pitch", 0, -48, 48, "st", dec=1)
add("xpitch2", "AR > VCO 2", 0, -48, 48, "st", dec=1)
col("TRIGGER")
choice("trig", "Trigger", TRIGS, 1)
ms("fdelay", "Filt Delay", 1, 1, 3000)
choice("repeat", "Repeat", REPEATS)
add("envkey", "Keys > Time", 0)

page("PATCH")
col("AMOUNT")
amount = slots

page("CABLES")
for n in range(1, 5):
    col(["RED CABLE", "YELLOW CABLE", "GREEN CABLE", "WHITE CABLE"][n - 1])
    choice("c%dsrc" % n, "C%d From" % n, CSRC, 0)
    choice("c%ddst" % n, "C%d To" % n, CDST, 0)
    add("c%damt" % n, "C%d Amount" % n, 50, -100, 100)
    ms("c%dlag" % n, "C%d Lag" % n, 1, 1, 2000)

page("MOD")
col("LFO")
add("lrate", "LFO Rate", 5.2, 0.03, 60, "Hz", "log", dec=2)
choice("lshape", "LFO Shape", LSHAPES)
choice("lsync", "LFO Sync", LSYNCS)
ms("ldelay", "LFO Delay", 1, 1, 5000)
col("LFO TO")
add("lpitch", "LFO > Pitch", 0)
add("llow", "LFO > Low", 0)
add("lamp", "LFO > Level", 0)
add("lwheel", "Wheel LFO", 30)
col("SAMPLE + HOLD")
choice("shsrc", "S+H Input", SHSRCS)
choice("shclock", "S+H Clock", SHCLOCKS)
ms("shlag", "S+H Lag", 1, 1, 1000)
add("shpan", "S+H > Pan", 0)
col("S+H TO")
add("shpitch", "S+H > Pitch", 0, 0, 24, "st", dec=1)
add("shpitch2", "S+H > VCO 2", 0, 0, 24, "st", dec=1)
add("shlow", "S+H > Low", 0)
add("shpw", "S+H > Width", 0)

page("SEQ")
col("CLOCK")
choice("smode", "Seq Run", SMODES)
choice("sdiv", "Seq Step", SDIVS, 5)
add("sgate", "Seq Gate", 55, 5, 100)
add("swing", "Seq Swing", 0, 0, 75)
col("PATTERN")
add("slen", "Seq Length", 8, 1, 8, "", "int")
choice("sdir", "Seq Order", SDIRS)
ms("sslide", "Slide Time", 60, 5, 1000)
add("soct", "Arp Octaves", 1, 1, 4, "", "int")
col("ROW B")
choice("bdst", "Row B To", RDST, 5)
add("bamt", "Row B Amount", 0, -100, 100)
ms("blag", "Row B Lag", 1, 1, 1000)
col("ROW C")
choice("cdst", "Row C To", RDST, 12)
add("camt", "Row C Amount", 0, -100, 100)
ms("clag", "Row C Lag", 1, 1, 1000)

ROWA = [0, 0, 12, 0, 3, 0, 10, 7]
ROWB = [80, 30, 55, 20, 100, 35, 60, 45]
ROWC = [100, 40, 60, 30, 100, 40, 70, 50]
for n in range(8):
    if n % 4 == 0:
        page("STEPS 1-4" if n == 0 else "STEPS 5-8")
    col("STEP %d" % (n + 1))
    add("a%d" % (n + 1), "S%d Pitch" % (n + 1), ROWA[n], -24, 24, "st", "int")
    add("b%d" % (n + 1), "S%d Row B" % (n + 1), ROWB[n])
    add("k%d" % (n + 1), "S%d Row C" % (n + 1), ROWC[n])
    choice("g%d" % (n + 1), "S%d Gate" % (n + 1), STEPS)

page("FX")
col("SPRING TANK")
add("sdecay", "Spring Decay", 50)
add("stone", "Spring Tone", 50)
add("stension", "Tension", 45)
again("smix")
col("ECHO")
add("emix", "Echo", 0)
choice("etime", "Echo Time", ETIMES, 3)
add("efb", "Echo Repeat", 38, 0, 95)
add("etone", "Echo Tone", 45)
col("SHIFTER")
add("fsmix", "Shifter", 0)
add("fshz", "Shift", 3, 0.05, 2000, "Hz", "log", dec=2)
choice("fsdir", "Shift Way", FSDIRS, 2)
add("fsfb", "Shift Repeat", 0, 0, 90)

page("BANK")
_n = lambda f: "%.1fk" % (f / 1000) if f >= 1000 else "%d" % f
for c in range(4):
    col(("LOWS", "LOW MIDS", "HIGH MIDS", "HIGHS")[c])
    for b in range(c * 4, min(14, c * 4 + 4)):
        nm = "Below 90" if b == 0 else "Above 7.5k" if b == 13 else _n(BANDS[b]) + (" Hz" if BANDS[b] < 1000 else "")
        add("fb%d" % b, "Bank " + nm, 70)
add("bmix", "Bank Mix", 0)
add("bspread", "Bank Spread", 40)

page("PLAY")
col("KEYS")
choice("prio", "Priority", PRIOS)
choice("gmode", "Glide Mode", GMODES)
add("tune", "Fine Tune", 0, -100, 100, "ct")
add("octave", "Octave", 0, -3, 3, "", "int")
col("STACK")
add("unidet", "Stack Detune", 26)
add("spread", "Stereo Spread", 35)

page("LOOSE")
col("LOOSE")
choice("voices", "Voices", VOICES, 4)               # the six keys on the first page
for _i, _name in enumerate(["Contours", "LFO + S+H", "VCO 3 + Noise", "Touch"], 1):       # one amount for two rows of pins, on PATCH's knobs
    add("att%d" % _i, "Pins " + _name, 50, -100, 100)
    amount.append(slots[-1])
for _r, _s in enumerate(PIN_ROWS):
    for _c, _t in enumerate(PIN_COLS):
        add("pin%d%d" % (_r, _c), "Pin %s > %s" % (_s, _t), 0, 0, 1, "", "bool")
for _k, _name in PIN_KEYS:
    add(_k, _name, 0, 0, 1, "", "bool")

# Display parameters, after the sound. Not on a Q-Link, not automatable, no value text; Ladderz.cpp sets them.
BARS, LEVELS = 20, 10
page("LIVE")
col("LIVE")
for n in range(1, BARS + 1):
    add("v%02d" % n, "Bar %d" % n, 0, 0, 1, "")      # (level before the filters, level after) as one number, see art.bar_index
add("overlamp", "Overload Lamp", 0, 0, 1, "")            # 0, 1/2, 1
add("steplamp", "Step Lamp", 0, 0, 1, "")            # 0 = none, 1..8 over 8

ID = {p[0]: i for i, p in enumerate(params)}
SOUND = ID["v01"]
TABS = [("LADDERZ", 0, 0), ("OSC", 1, 0), ("MIX", 1, 1), ("FILTER", 2, 0), ("ENV", 2, 1), ("PATCH", 3, 0), ("CABLES", 3, 1), ("MOD", 3, 2),
        ("SEQ", 4, 0), ("STEPS 1-4", 4, 1), ("STEPS 5-8", 4, 2), ("FX", 5, 0), ("BANK", 5, 1), ("PLAY", 5, 2)]


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text(encoding="utf-8"))
    p.update(name="Ladderz", manufacturer="GreasyCratez", author="GreasyCratez", kind="instrument", version=VERSION, uid=UID, category="Synth",
             license="MIT", url="https://greasy.wtf/cratez", description=DESCRIPTION)
    path.write_text(json.dumps(p, indent=2) + "\n", encoding="utf-8")
    assert len(ID) == len(params) and len({p[1] for p in params}) == len(params)
    used = [i for t, _, _ in TABS for _, c in pages[t] for i in c]
    assert set(used) | {ID["voices"]} | {i for i, q in enumerate(params) if q[6] == "bool"} == set(range(SOUND)), "a control is on no page"
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "#include <array>", "namespace ld {", "enum Param { " + ", ".join("p_" + a[0] for a in params) + ", Count };",
           "constexpr int kSound = p_v01, kBars = %d, kLevels = %d, kBands = %d, kSources = %d, kTargets = %d, kRowTargets = %d;" % (
               BARS, LEVELS, len(BANDS), len(CSRC), len(CDST), len(RDST)),
           "constexpr float kBandHz[kBands] = {" + ", ".join("%.1ff" % b for b in BANDS) + "};",
           "typedef std::array<float, Count> Patch;",
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (pid, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)                       # the unit is part of the value's text (kUnit), so no host shows it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "bool":
            a = "true" if v else "false"
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, pid, name, a))
    src += ["    default: return {};", "    }", "}",
            "constexpr const char* kUnit[] = {" + ",".join('"%s"' % p[5] for p in params) + "};",
            "constexpr int kDecimals[] = {" + ",".join("%d" % p[8] for p in params) + "};", "}"]
    (root / "src/ld_params.h").write_text("\n".join(src) + "\n", encoding="utf-8")
    print("panel: %d parameters (%d sound + %d display), %d pages" % (len(params), SOUND, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
