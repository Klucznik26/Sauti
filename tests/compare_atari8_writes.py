#!/usr/bin/env python3
"""Bounded write comparison for NTSC mono SAP-B, direct absolute STA only."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sap", type=Path)
    p.add_argument("trace", type=Path)
    p.add_argument("--asap", type=Path, required=True)
    p.add_argument("--replay-out", type=Path, help="write matched audio-only event timelines")
    args = p.parse_args()
    sw, aw = defaultdict(list), defaultdict(list)
    header = footer = None
    initial = None
    with args.trace.open() as f:
        for line in f:
            fields = line.rstrip().split("\t")
            if line.startswith("# type="):
                header = dict(t.split("=", 1) for t in line.split()[1:])
            elif line.startswith("# events="):
                footer = dict(t.split("=", 1) for t in line.split()[1:])
            elif fields[0] == "B" and fields[1] == "0":
                initial = dict(enumerate(int(v, 16) for v in fields[12].split()))
            elif fields[0] == "W":
                frame, cycle = map(int, fields[1:3])
                address, value = (int(v, 16) for v in fields[3:5])
                sw[frame].append((address, value, cycle - frame * 29868))
    if (not header or not footer or initial is None
            or header["type"] != "B" or header["stereo"] != "0"
            or header["mode"] != "frame-restart" or header["interval"] != "29868"
            or header["clock"] != "1789773" or header["origin"] != "29877"
            or footer["capped"] != "0"):
        raise SystemExit("Requires uncapped full trace from interval 0, NTSC mono SAP-B, origin 29877.")
    count = int(footer["completed"])
    if not 0 < count <= 100000:
        raise SystemExit("Invalid interval count")
    pattern = re.compile(r"\bA=([0-9A-F]{2})\b.*\bPC=[0-9A-F]{4}:\s+8D\s+[0-9A-F]{2}\s+D2\s+STA\s+\$([0-9A-F]{4})\b", re.I)
    frame = previous = 0
    reached = False
    proc = subprocess.Popen([str(args.asap.resolve()), "-c", "-s", header["song"],
                             str(args.sap)], stdout=subprocess.PIPE, text=True)
    try:
        for line in proc.stdout:
            fields = line.split(None, 2)
            if len(fields) < 3 or not fields[0].isdigit() or not fields[1].isdigit():
                continue
            scan, cycle = map(int, fields[:2])
            if scan < previous:
                frame += 1
            previous = scan
            interval = frame - 1
            if interval >= count:
                reached = True
                break
            if interval < 0:
                continue
            match = pattern.search(fields[2])
            if match:
                value, address = (int(v, 16) for v in match.groups())
                if 0xd200 <= address <= 0xd20f:
                    # Reference gives instruction entry, not actual bus write.
                    # +4 is nominal STA abs completion; -9 aligns to host grid.
                    aw[interval].append((address, value, scan * 114 + cycle + 4 - 9))
    finally:
        proc.stdout.close()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()
    if not reached:
        raise SystemExit(f"Reference trace ended at interval {frame-1}; comparison incomplete.")
    state = {0xd200 + k: v for k, v in initial.items()}
    matched_frames = mismatched_frames = matched_writes = 0
    changes = Counter()
    same = Counter()
    examples = []
    mismatches = []
    for frame in range(count):
        s, a = sw[frame], aw[frame]
        if [(x,y) for x,y,_ in s] != [(x,y) for x,y,_ in a]:
            mismatched_frames += 1
            if len(mismatches) < 8:
                mismatches.append((frame, s, a))
            for address, value, _ in s:
                state[address] = value
            continue
        matched_frames += 1
        for (address,value,sc), (_,_,ac) in zip(s,a):
            matched_writes += 1
            delta = sc-ac
            changed = state.get(address) != value or address >= 0xd209
            (changes if changed else same)[delta] += 1
            if changed and delta and len(examples)<15:
                examples.append((frame, f"{address:04X}", f"{value:02X}", sc, ac, delta))
            state[address] = value
    print(f"Matched frames: {matched_frames}/{count}; mismatch: {mismatched_frames}")
    print(f"Matched writes: {matched_writes}; Sauti total: {sum(map(len,sw.values()))}; ASAP direct STA total: {sum(map(len,aw.values()))}")
    print("Timing delta Sauti minus nominal ASAP (master cycles):")
    print("Changed register values or strobes:", sorted(changes.items()))
    print("Repeated values:", sorted(same.items()))
    print("First changed writes with timing difference (frame, reg, value, Sauti, ASAP estimated, delta):")
    for row in examples:
        print(*row)
    print("First mismatched frame sequences (actual Sauti vs direct STA reference):")
    for row in mismatches:
        print(row)
    print("Reference timestamps are nominal instruction completion, not observed bus cycles; unsupported store forms appear as mismatches.")
    if args.replay_out:
        if mismatched_frames:
            raise SystemExit("Refusing replay export: unequal write sequences")
        timelines = {}
        for name, rows in (("sauti", sw), ("asap", aw)):
            events = [(frame * 29868 + cycle, address, value)
                      for frame in range(count) for address, value, cycle in rows[frame]]
            if any(c < 0 or not 0xd200 <= addr <= 0xd208 for c, addr, val in events):
                raise SystemExit("Replay export supports only nonnegative audio register writes D200-D208")
            if any(b[0] < a[0] for a, b in zip(events, events[1:])):
                raise SystemExit("Nonmonotonic replay timeline")
            timelines[name] = events
        args.replay_out.mkdir(parents=True, exist_ok=True)
        for name, events in timelines.items():
            path = args.replay_out / f"{name}.txt"
            with path.open("w") as f:
                for cycle, address, value in events:
                    f.write(f"{cycle} {address:04X} {value:02X}\n")
            print(f"Replay: {path}, {len(events)} events")


if __name__ == "__main__":
    main()
