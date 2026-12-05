#!/usr/bin/env python3
"""Compare legacy and experimental POKEY timing on full-duration ASMA rows."""
import argparse
import csv
import math
import statistics
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from compare_atari8_sapb_pending import envelope


def metrics(left, right):
    if left[0] != right[0] or left[3] != right[3]:
        raise ValueError("PCM shapes differ")
    # Exclude partial final second, consistent with the Face A/B test.
    x, y = left[1], right[1]
    if left[3][-1] != 48000 * left[0]:
        x, y = x[:-1], y[:-1]

    def corr(a, b):
        if len(a) < 2 or min(a) == max(a) or min(b) == max(b):
            return None
        return statistics.correlation(a, b)

    ea, eb = sum(left[2]), sum(right[2])
    return corr(x, y), corr(x[-10:], y[-10:]), (
        10 * math.log10(ea / eb) if ea and eb else None)


def fmt(value):
    return "undefined" if value is None else f"{value:.6f}"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive", type=Path)
    p.add_argument("--asap", required=True, type=Path)
    p.add_argument("--renderer", type=Path, default=Path("build/render_atari8_sapb"))
    p.add_argument("--jobs", type=int, default=4)
    p.add_argument("--controls", type=int, default=0)
    p.add_argument("--split", action="store_true", help="also test STIMER-only and slow-IRQ-only")
    p.add_argument("--only", action="append", help="select path substring (repeatable, OR)")
    a = p.parse_args()
    if not 1 <= a.jobs <= 16 or not 0 <= a.controls <= 32:
        p.error("invalid jobs or controls")
    if not a.asap.is_file() or not a.renderer.is_file():
        p.error("missing executable")
    root = a.archive.resolve()
    rows, controls = {}, {}
    for report in sorted(Path("build").glob("*duration*.csv")):
        with report.open(newline="", encoding="utf-8") as f:
            for r in csv.DictReader(f):
                mode = r.get("mode")
                if r.get("result") == "rendered nonzero (frame-restart)" and mode == "frame-restart":
                    dest = rows
                elif r.get("result") == "rendered nonzero" and mode == "standard":
                    dest = controls
                else:
                    continue
                try:
                    song, ms = int(r["song"]), int(r["duration_ms"])
                    if not 0 <= song <= 255 or not 1 <= ms <= 5999999:
                        continue
                    key = r["file"], song
                except (KeyError, ValueError, TypeError):
                    continue
                val = ms, mode
                if key in dest and dest[key] != val:
                    p.error(f"conflicting report rows: {key}")
                dest[key] = val
    if not rows:
        p.error("no positive-duration compatibility rows")
    for key in sorted(controls.keys() - rows.keys())[:a.controls]:
        rows[key] = controls[key]

    if a.only:
        rows = {k: v for k, v in rows.items()
                if any(part.casefold() in k[0].casefold() for part in a.only)}
    if not rows:
        p.error("no selected rows")

    def run(item):
        (name, song), (ms, mode) = item
        src = (root / name).resolve()
        label = f"{name} song={song} mode={mode}"
        try:
            if not src.is_relative_to(root) or not src.is_file():
                raise ValueError("invalid input path")
            with tempfile.TemporaryDirectory(prefix="sauti-timing-") as tmp:
                wav = Path(tmp) / "out.wav"
                common = [str(a.renderer.resolve()), str(src), str(wav),
                          str(ms), str(song), "--milliseconds"]
                if mode == "frame-restart":
                    common.append("--frame-restart")
                asap = [str(a.asap.resolve()), "-o", str(wav), "-t",
                        f"{ms//60000:02d}:{ms//1000%60:02d}.{ms%1000:03d}",
                        "-R", "48000", "-s", str(song), str(src)]
                variants = [("legacy", []), ("combined", ["--experimental-timing"])]
                if a.split:
                    variants.extend([("STIMER only", ["--experimental-stimer"]),
                                     ("slow IRQ only", ["--experimental-slow-irq"])])
                result = []
                for cmd in [common + flags for _, flags in variants] + [asap]:
                    wav.unlink(missing_ok=True)
                    q = subprocess.run(cmd, capture_output=True, text=True,
                                       errors="replace", timeout=max(60, ms//1000*5+60))
                    if q.returncode:
                        raise ValueError((q.stderr + q.stdout).strip())
                    result.append(envelope(wav, ms*48))
                lines = [f"PASS {label}"]
                for (name, _), rendered in zip(variants, result[:-1]):
                    full, tail, db = metrics(rendered, result[-1])
                    lines.append(f"  {name:13} full={fmt(full)} tail={fmt(tail)} dB={fmt(db)}")
                return True, "\n".join(lines)
        except (OSError, ValueError, EOFError, subprocess.TimeoutExpired,
                statistics.StatisticsError) as e:
            return False, f"FAIL {label}: {e}"

    passed = 0
    print(f"Selected {len(rows)} subsongs; PASS means render/shape success, not fidelity.", flush=True)
    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        for ok, message in pool.map(run, sorted(rows.items())):
            passed += ok
            print(message, flush=True)
    print(f"TOTAL: {passed}/{len(rows)}")
    return 0 if passed == len(rows) else 1


if __name__ == "__main__":
    raise SystemExit(main())
