#!/usr/bin/env python3
"""Compare every native staggered PAL store against actual ASAP dispatch.
Clocks count from the end of INIT in a half-open TIME window. No fitting.
Requires local sources and modules. Temporary PCM only checks observation.
"""
import argparse
import filecmp
import json
from itertools import zip_longest
from pathlib import Path
import subprocess
import tempfile

from probe_atari8_asap_writes import instrument, sha


def dispatch(lines, cycles, scanlines, pcm_bytes):
    base = end = None
    last = calls = 0
    for line in lines:
        fields = line.split()
        kind = fields[0]
        if end is not None:
            raise ValueError('data after end')
        if kind == 'B':
            _, stamp, count, rate = fields
            if base is not None or int(rate) != scanlines or int(count):
                raise ValueError('bad INIT boundary or FASTPLAY')
            base = int(stamp)
        elif kind == 'E':
            _, stamp, count, size = fields
            end = int(stamp)
            if int(count) != calls or int(size) != pcm_bytes:
                raise ValueError('truncated dispatch or PCM')
        elif kind in ('P', 'W'):
            phase, call, stamp = map(int, fields[1:4])
            if kind == 'P':
                calls += 1
            if call != calls or phase != int(base is not None):
                raise ValueError('phase or PLAY sequence mismatch')
            if kind == 'W':
                _, _, _, _, addr, value = fields
                if phase and not calls:
                    raise ValueError('write outside PLAY')
                if phase and int(stamp) < base + cycles:
                    yield int(stamp)-base, int(addr, 16), int(value, 16)
        else:
            raise ValueError('unknown event')
        if int(stamp) < last:
            raise ValueError('nonmonotonic trace')
        last = int(stamp)
    if base is None or end is None or end < base + cycles or not calls:
        raise ValueError('incomplete reference')


def compare(reference, native):
    first = None
    writes = different = 0
    for i, (expected, actual) in enumerate(zip_longest(reference, native)):
        writes += 1
        if actual != expected:
            different += 1
            if first is None:
                first = dict(index=i, expected=expected, actual=actual)
    if not writes:
        raise ValueError('empty comparison')
    return dict(writes=writes, different=different, first=first)


def check(root, path, entry, probe, reference=None, timing="staggered", *, frames=None, ntsc=False, mapped=False, reference_clock=False):
    song, ms = entry['song'], entry['duration_ms']
    line, rate = entry['start_line'], entry['scanlines_per_row']
    period, scale = (3579545, 2) if ntsc else (1773447, 1)
    cycles = (ms*period+1000*scale-1)//(1000*scale)
    if not 1 <= ms <= 600000 or entry['status'] != 'pass' or (cycles-1)//(114*rate)+1 != entry['requested_rows']:
        raise ValueError('invalid PLAY duration')
    if frames is not None:
        if not 0 < frames <= ms*48:
            raise ValueError('bad PCM length')
        cycles = (frames*period+48000*scale-1)//(48000*scale)
    trace, native = root/'dispatch.tsv', root/'native.txt'
    region = ['--ntsc'] if ntsc else []
    # A SAP header supplies its own clock. Forcing NTSC on top of it
    # also resets the player period, losing its explicit FASTPLAY.
    external = [] if reference_clock else region.copy()
    if mapped:
        external.append(f'--line={line}')
    for mode in ('plain', 'hooked'):
        subprocess.run([root/mode, reference or path, str(song), str(ms), root/(mode+'.pcm'),
                        trace if mode == 'hooked' else '-', *external], check=True, timeout=300)
    size = ms*48*2*{b'RMT4': 1, b'RMT8': 2}[path.read_bytes()[6:10]]
    if (root/'plain.pcm').stat().st_size != size or not filecmp.cmp(root/'plain.pcm', root/'hooked.pcm', shallow=False):
        raise ValueError('capture changed reference PCM')
    flag = {'staggered':'--timed-writes', 'staggered-40':'--timed-writes-40',
            'staggered-41':'--timed-writes-41'}[timing]
    with native.open('w') as stream:
        subprocess.run([probe, path, str(cycles), '--cycles', flag, f'--start-line={line}', *region],
                       stdout=stream, check=True, timeout=900)
    with trace.open() as ref, native.open() as actual:
        result = compare(dispatch(ref, cycles, rate, size),
                         ((int(t), int(a, 16), int(v, 16)) for t,a,v in (s.split() for s in actual)))
    return dict(module=path.name, timing=timing, song=song, start_line=line, cycles=cycles,
                reference_sha256=sha(trace), native_sha256=sha(native), **result)


def build_reference(root, source, bridge):
    for mode in ('plain', 'hooked'):
        code = instrument(source.read_bytes(), bridge.read_text(), mode == 'hooked')
        subprocess.run(['cc','-O2','-std=c99','-D_POSIX_C_SOURCE=200809L','-DAUDIT_MAX_MS=600000',
                        '-I'+str(source.parent),'-x','c','-','-lm','-o',root/mode],
                       input=code, text=True, check=True, timeout=120)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','play_report','probe','asap_source','output'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    manifest = here/'rmt_v1_reported_cases.json'
    bridge = here/'asap_pokey_write_bridge.inc'
    source = args.asap_source/'asap.c'
    files = [manifest, bridge, source, args.asap_source/'asap.h', args.probe,
             args.play_report, here/'probe_atari8_asap_writes.py', Path(__file__)]
    hashes = {str(f):sha(f) for f in files}
    full = json.loads(args.play_report.read_text())
    if not full['full_duration'] or not full['skctl'] or 'stepper' not in full['tools']:
        raise ValueError('need full PLAY comparison with SKCTL')
    modules = {m['module']:m for m in full['modules']}
    rows = []
    with tempfile.TemporaryDirectory(dir=args.output.resolve().parent) as d:
        root = Path(d)
        build_reference(root, source, bridge)
        for name, case in json.loads(manifest.read_text()).items():
            path = args.corpus/name.replace('.sap.rmt','.rmt')
            m = modules[path.name]
            if (sha(path) != case['sha256'] or m['sha256'] != case['sha256'] or
                m['status'] != 'compared' or m['reference_start_lines'] != case['lines'] or
                [s['start_line'] for s in m['songs']] != case['lines']):
                raise ValueError('input or map mismatch')
            hashes[str(path)] = case['sha256']
            for index, entry in enumerate(m['songs']):
                if entry['song'] != index:
                    raise ValueError('wrong song')
                result = check(root, path, entry, args.probe.resolve())
                print(result, flush=True)
                rows.append(result)
    if any(sha(Path(p)) != h for p,h in hashes.items()):
        raise ValueError('changed inputs')
    with args.output.open('x') as out:
        json.dump(dict(inputs=hashes, rows=rows),out,indent=2)
    if not rows or any(r['different'] for r in rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
