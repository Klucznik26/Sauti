#!/usr/bin/env python3
"""Compare SAP register snapshots against CPU-only and full-frame ASAP.

Build two temporary scanners from the same local source. Neither the installed
scanner nor Sauti is patched. Only register snapshots leave the subprocesses.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

from probe_atari8_asap_registers import asap_frames, audible, header, sap_states

HASHES = {
    'asapscan.c': '9952de85e1c6f7854c18af7868a3aeef27ffc0585df8ba4594539663a45afa7b',
    'asap-asapscan.c': 'f9f4a15e8b4998205fa96d21cfcd5ae2e6d229b3928c663e28ad8e03d905b0cb',
}


def scanners(source, tmp):
    for name, digest in HASHES.items():
        data = (source / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'unexpected revision of {name}')
        (tmp / name).write_bytes(data)
    path = tmp / 'asapscan.c'
    original = path.read_bytes()
    call = b'ASAP_Do6502Frame(asap);'
    if original.count(call) != 1:
        raise ValueError('ambiguous scanner frame loop')
    tools = {}
    for mode in ('cpu', 'full'):
        if mode == 'full':
            path.write_bytes(original.replace(call, b'ASAP_DoFrame(asap);'))
        tools[mode] = tmp / mode
        subprocess.run(['cc', '-O2', '-I', source, path, source / 'asap-stdio.c',
                        '-lm', '-o', tools[mode]], check=True)
    return tools


def compare(ours, reference, frames, show_ranges=False):
    if len(ours) != frames or len(reference) != frames:
        raise ValueError(f'incomplete trace: Sauti={len(ours)} ASAP={len(reference)} expected={frames}')
    ranges = []
    equal = 0
    for index, (a, b) in enumerate(zip(ours, reference), 1):
        if len(a) != len(b):
            raise ValueError('different POKEY counts')
        if audible(a) == audible(b):
            equal += 1
        elif ranges and ranges[-1][1] == index - 1:
            ranges[-1][1] = index
        else:
            ranges.append([index, index])
    first = ranges[0][0] if ranges else '-'
    result = f'{equal}/{frames} first_diff={first}'
    if show_ranges:
        spans = ','.join(str(a) if a == b else f'{a}-{b}' for a, b in ranges)
        result += f' ranges={spans or "-"}'
    return result


def completed_frames(trace, name, song, period, calls, frames):
    """Sample SAP S after the instruction crossing each video deadline."""
    head = Path(name).read_bytes().split(b'\xff\xff', 1)[0].splitlines()
    if b'TYPE S' not in head:
        raise ValueError('completed-interval comparison requires SAP S')
    times, states, step = sap_states(trace, name, song, calls, scheduler='format', physical_stimer=True)
    if not step or period % step or calls != frames * (period // step):
        raise ValueError('FASTPLAY must divide the video period')
    if len(times) != calls + 1 or len(states) != len(times) or times[0] != 0:
        raise ValueError('incomplete interval trace')
    if any(not 0 <= t - i * step < step for i, t in enumerate(times)):
        raise ValueError('skipped FASTPLAY deadline')
    stride = period // step
    return states[stride::stride]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--sap-trace', required=True)
    parser.add_argument('--completed-s', action='store_true',
                        help='also compare SAP S after finishing the boundary instruction')
    parser.add_argument('--ranges', action='store_true', help='show all differing frame spans (1-based, inclusive)')
    parser.add_argument('--song', type=int)
    parser.add_argument('--frames', type=int, default=500)
    parser.add_argument('--scheduler', choices=('format', 'auto', 'frame-restart'), default='format')
    parser.add_argument('files', nargs='+')
    args = parser.parse_args()
    if args.frames < 1 or (args.song is not None and not 0 <= args.song < 256):
        parser.error('expected positive frame count and song in 0..255')
    if args.completed_s and args.scheduler != 'format':
        parser.error('--completed-s requires the format scheduler')
    with tempfile.TemporaryDirectory() as directory:
        tools = scanners(args.source, Path(directory))
        for name in args.files:
            song, period, calls = header(name, args.frames)
            if args.song is not None:
                song = str(args.song)
            ours = sap_states(args.sap_trace, name, song, calls,
                              boundaries=(period, args.frames), scheduler=args.scheduler, physical_stimer=True)
            completed = (completed_frames(args.sap_trace, name, song, period, calls, args.frames)
                         if args.completed_s else None)
            for mode, tool in tools.items():
                reference = asap_frames(tool, name, song, args.frames)
                result = compare(ours, reference, args.frames, args.ranges)
                if completed is not None:
                    result += ' completed=' + compare(completed, reference, args.frames, args.ranges)
                print(f'{name} song={song} scheduler={args.scheduler} stimer=physical ASAP={mode} {result}')


if __name__ == '__main__':
    main()
