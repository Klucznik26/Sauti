#!/usr/bin/env python3
"""Compare a locally supplied RMT corpus against an external ASAP build."""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("registers", type=Path)
    parser.add_argument("--frames", type=int, default=100)
    parser.add_argument("--auto-start", action="store_true", help="use the adapter's default entry")
    parser.add_argument("--logical", action="store_true", help="skip PCM generation when producing register rows")
    parser.add_argument("--progress-every", type=int, default=0, help="report progress every N modules")
    parser.add_argument("--min-duration", type=int, default=0,
                        help="compare only modules whose first ASAP TIME is longer than N seconds")
    args = parser.parse_args()
    if not args.corpus.is_dir() or not 1 <= args.frames <= 120000 or args.progress_every<0 or args.min_duration<0:
        parser.error("corpus must be a directory and frames must be 1..120000")
    modules = sorted(p for p in args.corpus.rglob("*") if p.is_file() and p.suffix.lower() == ".rmt")
    if not modules:
        parser.error("corpus contains no RMT files")
    if args.min_duration:
        converter = args.asapscan.resolve().with_name('asapconv')
        selected = []
        with tempfile.TemporaryDirectory(prefix='sauti-rmt-duration-') as tmp:
            converted = Path(tmp)/'reference.sap'
            for module in modules:
                run = subprocess.run([str(converter), '-o', str(converted), str(module)],
                                     capture_output=True, text=True)
                if run.returncode:
                    raise SystemExit(f'Cannot obtain duration for {module}: {run.stderr}')
                header = converted.read_bytes().split(b'\xff\xff', 1)[0]
                match = re.search(rb'(?m)^TIME ([0-9]+):([0-9]{2})(?:\.([0-9]{1,3}))?(?: LOOP)?\r?$', header)
                if not match:
                    raise SystemExit(f'Missing first ASAP TIME for {module}')
                seconds = int(match[1])*60 + int(match[2]) + int((match[3] or b'').ljust(3,b'0'))/1000
                if seconds > args.min_duration:
                    selected.append(module)
        print(f'Selected {len(selected)}/{len(modules)} modules with first ASAP TIME > {args.min_duration}s', flush=True)
        if not selected:
            raise SystemExit('No modules meet the duration filter')
        modules = selected
    comparator = Path(__file__).with_name("compare_atari8_rmt_registers.py")
    failures = 0
    for index,module in enumerate(modules,1):
        command=[sys.executable, str(comparator), str(module), str(args.asapscan),
                 str(args.registers), str(args.frames), "--strict", "--examples", "1"]
        if args.auto_start:
            command.append("--auto-start")
        if args.logical:
            command.append("--logical")
        run = subprocess.run(command,
                             capture_output=True, text=True)
        if run.returncode:
            failures += 1
            print(f"FAIL: {module.relative_to(args.corpus)}\n{run.stdout}{run.stderr}", flush=True)
        if args.progress_every and index%args.progress_every==0:
            print(f"Checked {index}/{len(modules)} modules; {failures} failures",flush=True)
    if failures:
        raise SystemExit(f"FAIL: {failures}/{len(modules)} modules differ")
    print(f"PASS: {len(modules)} RMT modules, {len(modules)*args.frames} register rows")


if __name__ == "__main__":
    main()
