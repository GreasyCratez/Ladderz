"""Measures every program (tests/probe --level) and writes the trims that bring them to one loudness: tools/bank_levels.json.

    python tools/bank.py --no-level && python tools/level.py && python tools/bank.py --level
"""
import json
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import probe  # noqa: E402

import bank  # noqa: E402

BASSES = {n for n, d in bank.PROGRAMS if d.get("bass") == bank.BASS["bass"]}        # lows sound quieter than they measure: 3 dB more
TARGET, PEAK = -17.0, 0.90                  # dB RMS of the loudest 0.4 s of a chord; peak of the hardest, fully pressed one


def main():
    exe = probe.build()
    rows = [t.split("\t") for _, out in probe.spread(exe, [["--level", i, 8] for i in range(8)]) for t in out.splitlines() if t.count("\t") == 5]
    trims = {}
    for name, rms, pk, hard, cen, bal in sorted(rows, key=lambda r: float(r[1])):
        t = max(-14.0, min(12.0, TARGET + (3.0 if name in BASSES else 0.0) - float(rms), 20 * math.log10(PEAK / float(hard)) + 1.5))
        trims[name] = round(t, 1)
        print("%-24s %6.1f dB  trim %+5.1f  peak %.2f  pressed %.2f  centre %5s Hz  L/R %s dB" % (name, float(rms), t, float(pk), float(hard), cen, bal))
    (pathlib.Path(__file__).parent / "bank_levels.json").write_text(json.dumps(trims, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    print("level: %d programs" % len(trims))


if __name__ == "__main__":
    main()
