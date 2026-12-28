"""Measure local VST3 binaries offline. One plugin per process."""

import argparse
import csv
import hashlib
import re
from math import gcd, log
from pathlib import Path

import numpy as np
import soundfile as sf
from pedalboard import load_plugin
from scipy.signal import resample_poly


def db(a):
    return 20 * np.log10(np.maximum(abs(a), 1e-10))


def level(x):
    return np.sqrt(np.sum(x * x))


def read(v):
    s = v.string_value
    return float(re.match(r"[-+0-9.]+", s).group()) * (1000 if " sec" in s else 1)


class Host:
    def __init__(self, path, ref):
        self.ref = ref
        self.p = load_plugin(str(path.resolve()))
        self.params = self.p.parameters
        self.cache = {}
        if ref:
            expected = {
                "filter_1_freq": "200.00 Hz",
                "filter_2_freq": "5000.0 Hz",
                "filter_1_shape": "High Pass",
                "filter_2_shape": "Low Pass",
                "filter_1_slope": "12 dB/oct",
                "filter_2_slope": "24 dB/oct",
                "num_active_slots": "10",
            }
            for key, text in expected.items():
                if self.params[key].string_value != text:
                    raise ValueError(f"Restore Timeless startup settings for {key}")
            for k in (
                "input_level",
                "output_level",
                "feedback_pan",
                "wet_pan",
                "input_pan",
                "output_pan",
            ):
                self.set(k, 0.5)
            for k in (
                "lo_fi_enabled",
                "pitch_shift_enabled",
                "diffuse_enabled",
                "dynamics_enabled",
                "delay_freeze",
                "ping_pong",
                "feedback_invert_left",
                "feedback_invert_right",
                "bypass",
            ):
                self.set(k, 0)
            for i in range(1, 16):
                self.set(f"delay_tap_{i}_used", 0)
            for i in range(3, 7):
                self.set(f"filter_{i}_used", 0)
            for i in range(1, 11):
                self.set(f"slot_{i}_bypassed", 1, "Bypassed")
            self.set("num_active_slots", 0, "0")
            self.set("delay_sync", 0, "Free")
            self.set("delay_read_mode", 0, "Tape")
            self.set("delay_time_pan", 0.5, "Left: 100% / Right: 100%")
            self.set("delay_offset", 0.5, "100%")
            self.set("drive_enabled", 0, "Off")
            for k in ("feedback_cross_mix", "drive", "diffuse", "lo_fi"):
                self.set(k, 0)
            self.set("wet_level", 1, "0.00 dB")
        else:
            self.set("sync", 0, "Off")

    def set(self, key, x, text=None):
        v = self.params[key]
        v.raw_value = x
        if abs(v.raw_value - x) > 1e-5 or (text and v.string_value != text):
            raise ValueError((key, v.raw_value, v.string_value, text))

    def time(self, ms):
        key = "delay_time" if self.ref else "time_left_ms"
        v = self.params[key]
        if ms not in self.cache:
            if self.ref:
                # Centre the interval with this millisecond readback.
                edges = []
                for upper in (False, True):
                    lo, hi = 0, 1
                    for _ in range(23):
                        v.raw_value = (lo + hi) / 2
                        value = read(v)
                        if value < ms or (upper and value == ms):
                            lo = (lo + hi) / 2
                        else:
                            hi = (lo + hi) / 2
                    edges.append(hi)
                x = sum(edges) / 2
            else:
                x = log(ms) / log(4000)
            self.cache[ms] = x
        self.set(key, self.cache[ms])
        if abs(read(v) - ms) > 0.051:
            raise ValueError(v.string_value)

    def config(self, ms=100, fb=35, mix=100, style="Clean", cuts=False):
        self.time(ms)
        self.set("feedback", fb / 200)
        self.set("mix", mix / 100)
        if (
            abs(read(self.params["feedback"]) - fb) > 0.051
            or abs(read(self.params["mix"]) - mix) > 0.051
        ):
            raise ValueError("feedback or mix")
        if self.ref:
            for i in (1, 2):
                self.set(
                    f"filter_{i}_used", float(bool(cuts)), "Used" if cuts else "Unused"
                )
        else:
            self.p.style = style
            if self.p.style != style:
                raise ValueError(style)
            if cuts == "stock":
                self.set("low_cut_hz", log(4) / log(100))
                self.set("tone_hz", log(6) / log(20))
                return
            self.set("low_cut_hz", 0.5 if cuts else 0)
            self.set("tone_hz", log(5) / log(20) if cuts else 1)

    def play(self, x, rate, block=512):
        y = self.p.process(x.astype(np.float32), rate, buffer_size=block)
        if (
            y.shape != x.shape
            or not np.isfinite(y).all()
            or self.p.reported_latency_samples
        ):
            raise ValueError(
                (
                    y.shape,
                    x.shape,
                    np.isfinite(y).all(),
                    self.p.reported_latency_samples,
                )
            )
        return y.astype(float)


def impulse(rate, ms, n, amp=0.1):
    d = round(ms * rate / 1000)
    start = rate // 2
    x = np.zeros((2, start + (n + 1) * d))
    x[0, start] = amp
    return x, start, d


SOURCES = {
    "drums": "Loops/Drums/Full/Drum and Bass Rolling 170 bpm.wav",
    "vocal": "Loops/Tonal/Vocal/Vocal Patience Main and Harmonies.wav",
    "guitar": "Loops/Tonal/Guitar/Guitar Loop Abmin 160 bpm.wav",
    "bass": "One Shots/Instrument/Bass/Bass Guitar Feel.wav",
    "synth": "Loops/Tonal/Synth/Ambient Swells.wav",
}


def clips(root, rate):
    paths = {k: root / "Core Library/Samples" / v for k, v in SOURCES.items()}
    paths["mix"] = (
        root
        / "Max/Max.app/Contents/Resources/C74/packages/MaxIntroLessons/media/RUWA - HELLO MY NAME IS.mp3"
    )
    for key, path in paths.items():
        with sf.SoundFile(path) as f:
            sr = f.samplerate
            if key == "mix":
                f.seek(20 * sr)
            a = f.read(sr * 3, always_2d=True).mean(axis=1)
            start = max(0, int(np.argmax(abs(a) > max(abs(a)) * 0.1)) - sr // 100)
            a = a[start : start + sr // 5]
            if len(a) != sr // 5 or max(abs(a)) < 1e-7:
                raise ValueError(key)
        g = gcd(rate, sr)
        a = resample_poly(a, rate // g, sr // g)[: rate // 5]
        fade = np.hanning(rate // 100)
        a[: len(fade) // 2] *= fade[: len(fade) // 2]
        a[-len(fade) // 2 :] *= fade[len(fade) // 2 :]
        yield key, a * 10 ** (-12 / 20) / max(abs(a))


def capture(h, root):
    for rate in [48000, 96000]:

        def run(
            case,
            fb=35,
            ms=350,
            mix=100,
            style="Clean",
            cuts=False,
            vol=-20,
            n=4,
            block=512,
            src=None,
            route="L",
            rate=rate,
        ):
            h.config(ms, fb, mix, style, cuts)
            x, start, d = impulse(rate, ms, n, 10 ** (vol / 20))
            if src is not None:
                x[0, start : start + len(src)] = src
            if route == "R":
                x = x[::-1].copy()
            elif route in ("same", "opposite"):
                x[1] = x[0] * (1 if route == "same" else -1)
            if route == "ping":
                if h.ref:
                    h.set("ping_pong", 0.5)
                else:
                    h.p.delay_mode = "Ping-Pong"
            # Let the host prepare at this rate and commit parameter changes before reset.
            h.play(np.zeros((2, rate)), rate, block)
            y = h.play(x, rate, block)
            if route == "ping":
                if h.ref:
                    h.set("ping_pong", 0)
                else:
                    h.p.delay_mode = "Single"
            for i in range(n + 1):
                t = start + i * d
                w = rate // 20
                a = y[:, t - w : t + w + (0 if src is None else len(src))]
                row = {
                    "case": case,
                    "rate": rate,
                    "ms": ms,
                    "feedback": fb,
                    "mix": mix,
                    "input_db": vol,
                    "block": block,
                    "route": route,
                    "echo": i,
                }
                for j, ch in enumerate("LR"):
                    row[ch] = db(level(a[j]) / level(x[0 if route != "R" else 1]))
                row["peak_db"] = db(abs(a).max() / 10 ** (vol / 20))
                row["offset"] = (
                    int(np.argmax(abs(a)) % a.shape[1]) - w
                    if row["peak_db"] > -120
                    else ""
                )
                if src is None:
                    spec = np.fft.rfft(a[0])
                    for hz in (30, 100, 500, 1000, 5000, 10000, 20000):
                        row[f"hz{hz}"] = db(abs(spec[hz // 10]) / 10 ** (vol / 20))
                yield {
                    k: round(float(v), 5) if isinstance(v, np.floating) else v
                    for k, v in row.items()
                }

        yield from run("stock-cuts", style="Tape", cuts="stock", vol=-6)
        for fb, n in ((50, 13), (75, 28), (90, 70)):
            yield from run("decay", fb, 125, n=n)
        for fb in (0, 10, 25, 35, 50, 75, 90, 95, 99, 100):
            yield from run("loop", fb, 125, n=12)
        for mix in (0, 25, 50, 75, 100):
            yield from run("mix", mix=mix)
        for route in ("R", "same", "opposite", "ping"):
            yield from run("stereo", route=route)
        for block in (64, 512, 1024):
            yield from run("timing", block=block)
        for style in ["Tape"] if h.ref else ["Clean", "Tape", "Analog", "Lo-Fi"]:
            for vol in (-60, -36, -20, -6, 0):
                yield from run(style, style=style, vol=vol, cuts=True)
        if root:
            for key, src in clips(root, rate):
                for cuts in (False, True):
                    yield from run(
                        key + ("-cuts" if cuts else "-flat"),
                        src=src,
                        vol=-12,
                        style="Tape" if cuts else "Clean",
                        cuts=cuts,
                    )

        for fb in (110, 200):
            yield from run("loop", fb, 125, n=12)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("plugin", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--timeless", action="store_true")
    p.add_argument("--media", type=Path)
    args = p.parse_args()
    binary = args.plugin / "Contents/MacOS" / args.plugin.stem
    print(hashlib.sha256(binary.read_bytes()).hexdigest(), flush=True)
    host = Host(args.plugin, args.timeless)
    rows = list(capture(host, args.media))
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
