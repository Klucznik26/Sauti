"""Compare register dumps from C and NASM builds, counting partial traces separately."""
import argparse
from collections import Counter
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("portable", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--ticks", type=int, default=1000)
    args = parser.parse_args()
    if args.ticks <= 0 or args.portable.samefile(args.native):
        parser.error("use positive ticks and two distinct dump_atari8_rmt_registers binaries")
    counts = Counter()
    for path in sorted(args.corpus.rglob("*.rmt")):
        results = [subprocess.run([exe, path, str(args.ticks), "--auto-start", "--skctl", "--logical"],
                                  capture_output=True, timeout=30)
                   for exe in (args.portable, args.native)]
        a, b = results
        if a.returncode < 0 or (a.returncode, a.stdout, a.stderr) != (b.returncode, b.stdout, b.stderr):
            print("Mismatch or crash:", path, a.returncode, b.returncode)
            counts["failed"] += 1
        elif a.returncode or a.stdout.count(b"\n") != args.ticks:
            print("Incomplete:", path, a.returncode, a.stdout.count(b"\n"))
            counts["incomplete"] += 1
        else:
            counts["complete"] += 1
    print(dict(counts), "ticks per trace:", args.ticks)
    return int(not counts["complete"] or counts["failed"] != 0 or counts["incomplete"] != 0)


if __name__ == "__main__":
    raise SystemExit(main())
