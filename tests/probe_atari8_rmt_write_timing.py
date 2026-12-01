#!/usr/bin/env python3
"""Report direct POKEY store instruction times from a local ASAP CPU trace.

Times are instruction-entry cycles, not bus-write times. Indexed or indirect
stores are intentionally omitted; the output is diagnostic, not a player.
"""
import argparse
import re
import subprocess
from collections import defaultdict
from pathlib import Path


LINE=re.compile(r"^\s*(\d+)\s+(\d+)\s+A=([0-9A-F]{2}) X=([0-9A-F]{2}) Y=([0-9A-F]{2}).*"
                r"PC=[0-9A-F]{4}:\s+(8D|8E|8C)\s+([0-9A-F]{2})\s+D2\s+ST[AXY]\s+\$D2[0-9A-F]{2}\b",re.I)
TRAMPOLINE=re.compile(r"^\s*(\d+)\s+(\d+).*PC=(D200|D203):\s+([0-9A-F]{2})\b",re.I)


def direct_write(line):
    match=LINE.match(line)
    if not match:
        return None
    scan,cycle=int(match[1]),int(match[2])
    opcode=match[6].upper()
    value=int(match[{"8D":3,"8E":4,"8C":5}[opcode]],16)
    return scan,cycle,0xd200+int(match[7],16),value


class CallTracker:
    """Detect restarted ASAP SAP-B trampoline calls in a bounded trace."""
    def __init__(self):
        self.active=None
        self.completed=0
        self.interrupted=[]
        self.interrupted_at=[]
        self.last_instruction=None

    def observe(self, frame, line):
        match=TRAMPOLINE.match(line)
        if match:
            scan,cycle=int(match[1]),int(match[2])
            pc,opcode=match[3].upper(),match[4].upper()
            if pc=='D200' and opcode=='20':
                current=(frame,scan*114+cycle)
                if self.active is not None:
                    self.interrupted.append((self.active,current))
                    self.interrupted_at.append(self.last_instruction)
                self.active=current
            elif pc=='D203' and self.active is not None:
                self.completed+=1
                self.active=None
        self.last_instruction=line.strip()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("--frames",type=int,default=4)
    args=parser.parse_args()
    if not 1<=args.frames<=1000:
        parser.error("frames must be 1..1000")
    proc=subprocess.Popen([str(args.asapscan.resolve()),"-c",str(args.module.resolve())],
                          stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    rows=defaultdict(list)
    calls=CallTracker()
    frame=0
    previous=None
    reached=False
    try:
        for line in proc.stdout:
            fields=line.split(None,2)
            if len(fields)<2 or not fields[0].isdigit() or not fields[1].isdigit():
                continue
            scan=int(fields[0])
            if previous is not None and scan<previous:
                frame+=1
            previous=scan
            if frame>args.frames:
                reached=True
                break
            if frame:
                calls.observe(frame,line)
            write=direct_write(line)
            if frame and write and write[2]<=0xd218:
                rows[write[2]].append((frame,write[0]*114+write[1],write[3]))
    finally:
        proc.stdout.close()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()
        errors=proc.stderr.read()
        proc.stderr.close()
    if not reached or not rows:
        raise RuntimeError(f"incomplete trace: reached frame {frame}; {errors.strip()}")
    print(f"{args.frames} video frames; times are instruction-entry cycles, indexed stores omitted")
    print(f"SAP-B trampoline: {calls.completed} completed calls, {len(calls.interrupted)} interrupted; "
          f"first (start, restart) {calls.interrupted[:4]}")
    for instruction in calls.interrupted_at[:4]:
        print(f"  last observed instruction before restart: {instruction}")
    for address,events in sorted(rows.items()):
        times=[event[1] for event in events]
        print(f"${address:04X}: {len(events)} writes; cycle range {min(times)}..{max(times)}; "
              f"first (frame, cycle, value) {events[:4]}")


if __name__=="__main__":
    main()
