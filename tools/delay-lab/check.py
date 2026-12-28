"""Check saved captures with Python alone, including optional media rows."""

import argparse
import csv
import itertools
from math import isfinite, log10
from pathlib import Path
from statistics import median


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def check(path, ref):
    with path.open() as f:
        rows = list(csv.DictReader(f))
    groups = {}
    for r in rows:
        key = tuple(
            r[k]
            for k in ("rate", "case", "feedback", "mix", "input_db", "route", "block")
        )
        require(
            all(
                isfinite(float(v))
                for k, v in r.items()
                if k not in ("case", "route") and v != ""
            ),
            r,
        )
        group = groups.setdefault(key, [])
        require(int(r["echo"]) == len(group), key)
        group.append(r)
    print(path)
    media = any(k[1].endswith("-flat") for k in groups)
    for rate in (48000, 96000):

        def get(case, fb=35, mix=100, vol=-20, route="L", block=512, n=4, rate=rate):
            key = tuple(map(str, (rate, case, fb, mix, vol, route, block)))
            a = groups.pop(key)
            require(
                len(a) == n + 1
                and all(
                    int(r["ms"]) == (125 if case in ("decay", "loop") else 350)
                    for r in a
                ),
                key,
            )
            return a

        def hz(r):
            return float(r["hz1000"])

        for fb in (0, 10, 25, 35, 50, 75, 90, 95, 99, 100, 110, 200):
            a = get("loop", fb, n=12)
            require(abs(hz(a[1])) < 0.1 and a[1]["offset"] == "0", a[1])
            if not fb:
                require(max(map(hz, a[2:])) < -60, a[2])
            elif fb <= 100:
                step = 20 * log10(fb / 100)
                for i, r in enumerate(a[2:], 1):
                    if i * step >= -30:
                        require(abs(hz(r) - hz(a[i]) - step) < 0.1, r)
                        require(r["offset"] == "0", r)
        for fb, n in ((50, 13), (75, 28), (90, 70)):
            a = get("decay", fb, n=n)[1:]
            step = -20 * log10(fb / 100)
            slope = median(
                hz(x) - hz(y)
                for i, (x, y) in enumerate(itertools.pairwise(a), 1)
                if i * step <= 40
            )
            require(abs(step / slope - 1) < 0.02, (rate, fb, slope))
            crossing = next(i for i, r in enumerate(a) if hz(r) - hz(a[0]) <= -60)
            print(
                rate,
                fb,
                round(7.5 / slope, 3),
                "s estimated, first -60 dB crossing",
                crossing,
                "passes",
            )
        for mix in (0, 25, 50, 75, 100):
            a = get("mix", mix=mix)
            for r, m in zip(a, (100 - mix, mix)):
                gain = min(1, m / (50 if ref else 100))
                require(abs(hz(r) - 20 * log10(gain)) < 0.1 if gain else hz(r) < -60, r)
        for block in (64, 512, 1024):
            a = get("timing", block=block)
            require(all(r["offset"] == "0" for r in a[1:]), a[1])
        for route in ("R", "same", "opposite", "ping"):
            a = get("stereo", route=route)
            for i, r in enumerate(a[1:], 1):
                for ch in ("L", "R"):
                    active = route in ("same", "opposite") or (
                        ch == ("R" if route == "R" or i % 2 == 0 else "L")
                    )
                    require((float(r[ch]) > -50) == active, r)
        require(abs(hz(get("stock-cuts", vol=-6)[1])) < 0.1, "startup calibration")
        for style in ["Tape"] if ref else ["Tape", "Clean", "Analog", "Lo-Fi"]:
            for vol in (-60, -36, -20, -6, 0):
                a = get(style, vol=vol)
                if not ref:
                    require(abs(float(a[1]["L"])) < 0.01, a[1])
        if media:
            for clip in ("drums", "vocal", "guitar", "bass", "synth", "mix"):
                for suffix in ("-flat", "-cuts"):
                    a = get(clip + suffix, vol=-12)
                    require(-40 < float(a[1]["L"]) < 1, a[1])
    require(not groups, list(groups))
    return rows


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("delay", type=Path, nargs="?", default=Path("after.csv"))
    p.add_argument("reference", type=Path, nargs="?", default=Path("timeless.csv"))
    p.add_argument("--unchanged", type=Path)
    args = p.parse_args()
    rows = check(args.delay, False)
    check(args.reference, True)
    if args.unchanged:
        require(rows == check(args.unchanged, False), "delay1 measurements changed")
