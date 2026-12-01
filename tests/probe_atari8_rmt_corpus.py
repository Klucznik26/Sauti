#!/usr/bin/env python3
"""Compare a locally supplied RMT corpus against an external ASAP build."""
import argparse
import subprocess
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("registers", type=Path)
    parser.add_argument("--frames", type=int, default=100)
    parser.add_argument("--auto-start", action="store_true", help="use the adapter's default entry")
    args = parser.parse_args()
    if not args.corpus.is_dir() or not 1 <= args.frames <= 15000:
        parser.error("corpus must be a directory and frames must be 1..15000")
    modules = sorted(p for p in args.corpus.rglob("*") if p.is_file() and p.suffix.lower() == ".rmt")
    if not modules:
        parser.error("corpus contains no RMT files")
    comparator = Path(__file__).with_name("compare_atari8_rmt_registers.py")
    failures = 0
    for module in modules:
        command=[sys.executable, str(comparator), str(module), str(args.asapscan),
                 str(args.registers), str(args.frames), "--strict", "--examples", "1"]
        if args.auto_start:
            command.append("--auto-start")
        run = subprocess.run(command,
                             capture_output=True, text=True)
        if run.returncode:
            failures += 1
            print(f"FAIL: {module.relative_to(args.corpus)}\n{run.stdout}{run.stderr}", flush=True)
    if failures:
        raise SystemExit(f"FAIL: {failures}/{len(modules)} modules differ")
    print(f"PASS: {len(modules)} RMT modules, {len(modules)*args.frames} register rows")


if __name__ == "__main__":
    main()
