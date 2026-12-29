#!/usr/bin/env python3
"""Compare bounded experimental RMT registers with external ASAP output."""
import argparse
import re
import subprocess
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument("module", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("sauti_dump", type=Path)
    p.add_argument("ticks", type=int)
    p.add_argument("--examples", type=int, default=0)
    p.add_argument("--compare-cycle", type=int, metavar="FRAMES",
                   help="also compare each Sauti row with the row this many frames earlier")
    p.add_argument("--strict", action="store_true", help="fail if any register differs")
    p.add_argument("--start-line", type=int, help="explicit Sauti sequence line")
    p.add_argument("--song", type=int, help="select an ASAP subsong (zero-based)")
    p.add_argument("--reference-module", type=Path,
                   help="read the original reference SAP/driver from this file; default is the native module")
    p.add_argument("--auto-start", action="store_true", help="select the adapter's default entry")
    p.add_argument("--logical", action="store_true", help="skip PCM generation when producing register rows")
    p.add_argument("--stepper",type=Path,help="external per-PLAY register reader")
    p.add_argument("--skctl",action="store_true",help="also check SKCTL after each PLAY")
    args = p.parse_args()
    if args.skctl and not args.stepper:
        p.error("--skctl requires --stepper")
    if not 1 <= args.ticks <= 120000:
        p.error("ticks must be 1..120000")
    if args.compare_cycle is not None and not 1 <= args.compare_cycle < args.ticks:
        p.error("cycle length must be between 1 and ticks-1")
    if args.start_line is not None and not 0 <= args.start_line <= 255:
        p.error("start line must be 0..255")
    if args.song is not None and not 0 <= args.song <= 255:
        p.error("song must be 0..255")
    if args.start_line is not None and args.auto_start:
        p.error("explicit and automatic start cannot be combined")
    command=[str(args.sauti_dump.resolve()), str(args.module), str(args.ticks)]
    if args.start_line is not None:
        command.extend(("--start-line",str(args.start_line)))
    if args.auto_start:
        command.append("--auto-start")
    if args.stepper:
        command.append("--per-play")
    elif args.logical:
        command.append("--logical")
    if args.skctl: command.append("--skctl")
    ours = subprocess.run(command,
                          capture_output=True, text=True)
    lines = ours.stdout.splitlines()
    reference_command=[str(args.asapscan.resolve()), "-d"]
    if args.song is not None:
        reference_command.extend(("-s",str(args.song)))
    reference_command.append(str(args.reference_module or args.module))
    if args.stepper:
        run=subprocess.run([args.stepper.resolve(),args.reference_module or args.module,
                            str(args.song or 0),str(args.ticks)]+(["--skctl"] if args.skctl else []),
                           capture_output=True,text=True,check=True)
        reference=run.stdout.splitlines()
        if len(reference)!=args.ticks:
            raise ValueError('incomplete PLAY trace')
        errors,reference_exit=run.stderr,run.returncode
    else:
        ref = subprocess.Popen(reference_command,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        reference = [ref.stdout.readline() for _ in lines]
        ref.stdout.close(); errors = ref.stderr.read(); ref.stderr.close(); reference_exit=ref.wait()
    totals = []
    mismatches = []
    examples = []
    for i, (left, right) in enumerate(zip(lines, reference)):
        a = left.split()
        if not right:
            detail=errors.strip() or "no diagnostic"
            raise SystemExit(f"ASAP reference ended before row {i} (exit {reference_exit}): {detail}")
        match = re.match(r"\s*[0-9.]+:\s*(.*)", right)
        if not match or int(a[0]) != i:
            raise RuntimeError(f"invalid trace row {i}: {left!r} {right!r} {errors}")
        b = match.group(1).replace("|", " ").split()
        if args.stepper and match.group(0).split(':',1)[0].strip()!=str(i):
            raise RuntimeError(f"out-of-order PLAY index at row {i}")
        if len(a)-1 != len(b) or len(b) not in ((10,20) if args.skctl else (9,18)):
            raise RuntimeError(f"unexpected mono/stereo register count at row {i}")
        if totals and len(b) != len(totals):
            raise RuntimeError(f"register count changed at row {i}")
        if not totals:
            totals = [0] * len(b)
            mismatches = [0] * len(b)
            examples = [[] for _ in b]
        for j, (x, y) in enumerate(zip(a[1:], b)):
            totals[j] += 1
            mismatches[j] += int(x, 16) != int(y, 16)
            if int(x, 16) != int(y, 16) and len(examples[j]) < args.examples:
                examples[j].append((i, x, y))
    print(f"compared {len(lines)}/{args.ticks} rows; Sauti exit={ours.returncode}")
    if args.compare_cycle is not None:
        pairs=zip(lines,lines[args.compare_cycle:])
        matches=sum(a.split()[1:]==b.split()[1:] for a,b in pairs)
        print(f"cycle-offset comparison: {matches}/{max(0,len(lines)-args.compare_cycle)} register rows match")
    for i, (count, different) in enumerate(zip(totals, mismatches)):
        print(f"reg {i}: {count-different}/{count} exact")
        if examples[i]:
            print(f"  tick, Sauti, ASAP: {examples[i]}")
    if ours.stderr:
        print("Sauti diagnostic:", ours.stderr.strip())
    if not lines or len(lines) != args.ticks or ours.returncode or (args.strict and any(mismatches)):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
