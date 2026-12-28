#!/usr/bin/env python3
"""Compare the POKEY registers which Sauti and ASAP set while playing a file.

ASAP's own tool `asapscan -d` prints the registers once per television frame.
The Sauti tracers print every player call (SAP) or every write (RMT). The state
at the end of each frame is compared, so a difference in sound with equal
registers comes from the phase of the voices or from the mixer, not from a wrong
note. The start may differ by up to three player calls.
For SAP, --sap-writes instead samples timestamped POKEY writes on exact
video frame boundaries, with no shift and no partial comparisons.

A register counts only if it can be heard: a frequency does not matter while the
volume is 0, unless the channel is joined with, or filters, another one. ASAP
prints a volume-only distortion of $E0 as $A0; both sides are treated alike.

SAP type D programs write registers all through the frame, so a state taken once
per frame says nothing about them. Players which use the random number register
differ by nature. Results: docs/ATARI8_ASAP_SPECTRUM.md.

usage: probe_atari8_asap_registers.py --asapscan ASAPSCAN --sap-trace TRACE_SAPB
           [--sap-writes] [--sap-scheduler format|auto] [--rmt-trace TRACE_RMT] [--frames 500] [--workers 8] FILE... (or -)
TRACE_SAPB is tests/trace_atari8_sapb.c, TRACE_RMT tests/trace_atari8_rmt_writes.c
"""
import argparse
import bisect
import math
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor


def alike(registers):
    r = list(registers)
    for base in range(0, len(r), 9):
        for i in range(base + 1, base + 8, 2):
            if r[i] & 0xE0 == 0xE0:
                r[i] &= 0xBF
    return tuple(r)


def audible(r):
    out = []
    for base in range(0, len(r), 9):
        control = r[base + 8]
        for i in range(4):
            linked = (i == 0 and control & 0x10) or (i == 2 and control & 0x08)
            filtering = (i == 2 and control & 0x04) or (i == 3 and control & 0x02)
            pair = r[base + 2 * i:base + 2 * i + 2]
            out.append(pair if pair[1] & 15 else pair[:1] if linked or filtering else ())
        out.append(control)
    return out


def header(name, frames=1):
    with open(name, 'rb') as source:
        head = source.read(16384).split(b'\xff\xff', 1)[0]
    fields = {}
    for line in head.splitlines():
        parts = line.split(None, 1)
        if parts:
            fields[parts[0]] = parts[1].strip() if len(parts) == 2 else b''
    lines = 262 if b'NTSC' in fields else 312
    period = 78 if fields.get(b'TYPE') == b'S' else lines
    fast = fields.get(b'FASTPLAY', b'').lstrip(b'0')
    song = fields.get(b'DEFSONG', b'').lstrip(b'0')
    if fast.isdigit() and len(fast) <= 5:
        period = int(fast)
    return song.decode() if song.isdigit() and len(song) <= 3 else '0', lines * 114, math.ceil(lines * frames / period)


def asap_frames(tool, name, song, frames):
    out = []
    with subprocess.Popen([tool, '-d', '-s', song, name], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True) as p:
        for line in p.stdout:
            m = re.match(r'\s*[\d.]+:(.*)', line)
            if m:
                out.append(alike(int(x, 16) for x in m.group(1).replace('|', ' ').split()))
            if len(out) >= frames:
                break
        p.kill()
    return out


def sap_write_frames(lines, frame, count):
    """Require consecutive complete snapshots from the first boundary."""
    states = []
    for line in lines:
        if not line.startswith('F\t'):
            continue
        _, cycle, *values = line.split()
        if int(cycle) != (len(states) + 1) * frame or len(values) not in (9, 18) or (states and len(values) != len(states[0])):
            raise RuntimeError('invalid SAP video frame')
        states.append(alike(int(x, 16) for x in values))
        if len(states) == count:
            return states
    raise RuntimeError(f'incomplete SAP video trace: {len(states)} of {count} frames')


def sap_states(tool, name, song, calls, *, boundaries=None, scheduler='format', physical_stimer=False):
    command = [tool, name, song, scheduler, '0', str(calls)]
    if boundaries:
        command.append('--video-frames')
    if physical_stimer and scheduler in ('standard', 'frame-restart'):
        command.append('--experimental-stimer')
    trace = subprocess.run(command, capture_output=True, text=True)
    if trace.returncode:
        raise RuntimeError(trace.stderr.strip() or f'SAP trace exit {trace.returncode}')
    text = trace.stdout
    if physical_stimer and '# stimer=physical' not in text.splitlines():
        raise RuntimeError('SAP trace did not confirm physical STIMER')
    if boundaries:
        return sap_write_frames(text.splitlines(), *boundaries)
    times, states, step = [], [], 1
    for line in text.splitlines():
        if line.startswith('# type'):
            step = int(re.search(r'interval=(\d+)', line).group(1))
        elif line.startswith('B\t'):
            t = line.split('\t')
            times.append(int(t[2]))
            states.append(alike(int(x, 16) for c in range(12, len(t), 7) for x in t[c].split()[:9]))
    return times, states, step


def rmt_states(tool, name, calls, stereo):
    text = subprocess.run([tool, name, str(calls)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    m = re.search(r'interval=(\d+)', text.stdout + text.stderr)
    times, states, now = [], [], [0] * 18
    for line in text.stdout.splitlines():
        t = line.split()
        if len(t) != 3:
            continue
        clock, at = int(t[0]), int(t[1], 16) - 0xD200
        at = at if at < 9 else at - 7 if 16 <= at < 25 else -1
        if at < 0:
            continue
        now[at] = int(t[2], 16)
        if times and times[-1] == clock:
            states.pop()
        else:
            times.append(clock)
        states.append(alike(now if stereo else now[:9]))
    return times, states, int(m.group(1)) if m else 1


def judge(name, args):
    """(file, share of frames with equal audible registers or None, note)"""
    if name.lower().endswith('.rmt'):
        frame = 312 * 114
        theirs = asap_frames(args.asapscan, name, '0', args.frames)
        if not theirs or not args.rmt_trace:
            return name, None, 'does not open in ASAP' if args.rmt_trace else 'no --rmt-trace'
        times, ours, step = rmt_states(args.rmt_trace, name, 4 * args.frames, len(theirs[0]) > 9)
    else:
        song, frame, intervals = header(name, args.frames)
        theirs = asap_frames(args.asapscan, name, song, args.frames)
        try:
            if args.sap_writes:
                if len(theirs) != args.frames:
                    return name, None, f'ASAP supplied only {len(theirs)} frames'
                ours = sap_states(args.sap_trace, name, song, intervals, boundaries=(frame, args.frames),
                                  scheduler=args.sap_scheduler)
                if len(ours[0]) != len(theirs[0]):
                    return name, None, 'different POKEY counts'
                equal = sum(audible(a) == audible(b) for a, b in zip(ours, theirs))
                return name, equal / args.frames, ''
            times, ours, step = sap_states(args.sap_trace, name, song, intervals + 12, scheduler=args.sap_scheduler)
        except RuntimeError as error:
            return name, None, str(error)
    if not theirs or len(ours) < 50 or len(theirs[0]) != len(ours[0]):
        return name, None, 'nothing to compare: ASAP %d frames, Sauti %d states' % (len(theirs), len(ours))
    best = None
    for shift in range(-3, 4):
        equal = total = 0
        for k, state in enumerate(theirs):
            j = bisect.bisect_right(times, (k + 1) * frame + shift * step + 20) - 1
            if j >= len(ours) - 1:
                break
            if j >= 0:
                total += 1
                equal += audible(state) == audible(ours[j])
        if total >= 50 and (best is None or equal / total > best):
            best = equal / total
    return name, best, '' if best is not None else 'too short'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--asapscan', required=True)
    parser.add_argument('--sap-trace', required=True)
    parser.add_argument('--rmt-trace')
    parser.add_argument('--sap-scheduler', choices=('format', 'auto'), default='format')
    parser.add_argument('--sap-writes', action='store_true', help='sample SAP writes at exact frame boundaries')
    parser.add_argument('--frames', type=int, default=500)
    parser.add_argument('--workers', type=int, default=8)
    parser.add_argument('files', nargs='+')
    args = parser.parse_args()
    if args.frames < 1:
        parser.error('--frames must be positive')
    files = [x.rstrip('\n') for x in sys.stdin if x.strip()] if args.files == ['-'] else args.files
    with ThreadPoolExecutor(args.workers) as pool:
        rows = list(pool.map(lambda f: judge(f, args), files))
    for name, share, note in sorted(rows, key=lambda r: (r[1] is not None, r[1] or 0)):
        if share != 1:
            print('%s: %s' % (name, note if share is None else '%.4f of the frames equal' % share))
    shares = [r[1] for r in rows if r[1] is not None]
    print('%d files, %d compared: %d equal in every frame, %d in at least 99%%, %d below; %d not compared'
          % (len(rows), len(shares), sum(s == 1 for s in shares), sum(s >= 0.99 for s in shares), sum(s < 0.99 for s in shares), len(rows) - len(shares)))
    return 0 if shares else 1


if __name__ == '__main__':
    sys.exit(main())
