#!/usr/bin/env python3
"""Isolate SAP B timing differences against the local full-frame ASAP scanner.

Run from the repository root. Only temporary copies are modified. A mask
combines three diagnostic simplifications, never playback settings:
1 abandon an idle IRQ at FASTPLAY, 2 group refresh at scanline start,
4 use the current IRQ level instead of the NMOS instruction poll.
Require one PLAYER per video frame, with no skipped calls.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from probe_atari8_asap_registers import asap_frames, header, sap_states
from probe_atari8_sap_full_frame import compare, scanners

CORE = Path('src/decoders/retro/atari8')


def build(tmp, native_init):
    # Compile a single diagnostic executable. Read the mask once at startup.
    sources = []
    edits = {
        'cpu': ('if (c->nmi_pending || c->irq_accepted)',
                'if (c->nmi_pending || ((probe_mask & 4) ? '
                'c->irq_line && !(c->p & ATARI8_CPU_I) : c->irq_accepted))'),
        'machine': ('if (h >= 25u && h <= 57u && (h - 25u) % 4u == 0)',
                    'if ((probe_mask & 2) ? h < 9u : '
                    'h >= 25u && h <= 57u && (h - 25u) % 4u == 0)'),
        'sapb': ('if (m->master_cycles-entered>budget)',
                 'if ((probe_mask & 1) && s->frame_restart && m->master_cycles>=deadline) '
                 'return ATARI8_MACHINE_OK;\n            if (m->master_cycles-entered>budget)'),
    }
    for unit, (old, new) in edits.items():
        path = CORE / f'atari8_{unit}.c'
        text = path.read_text()
        if text.count(old) != 1:
            raise ValueError(f'ambiguous instrumentation site in {path}')
        copy = tmp / path.name
        copy.write_text('extern int probe_mask;\n' + text.replace(old, new))
        sources.append(copy)
    trace = Path('tests/trace_atari8_sapb.c').read_text()
    site = '    TraceOutput o={0};'
    if trace.count(site) != 1:
        raise ValueError('ambiguous trace initialization')
    # Leave INIT unchanged when isolating the playback contribution.
    code = '''    if (s.info.type!='B' || !restart ||
        s.info.interval!=(s.info.ntsc ? 262u : 312u)*114u) {
        fputs("expected SAP B with one PLAYER per video frame\\n",stderr);
        return 2;
    }
'''
    start = '    Atari8Sapb s={0};'
    if trace.count(start) != 1:
        raise ValueError('ambiguous INIT site')
    anchor = site if native_init else start
    trace = trace.replace(anchor, '    probe_mask=atoi(getenv("SAP_IRQ_PROBE_MASK"));\n' + anchor)
    main = tmp / 'trace.c'
    main.write_text('int probe_mask;\n' + trace.replace(site, code + site))
    sources.extend(CORE / f'atari8_{unit}.c' for unit in
                   ('core', 'pokey', 'pcm', 'sapb_stream', 'sap_stream', 'sapr'))
    target = tmp / 'trace'
    subprocess.run(['cc', '-O2', '-std=c99', '-I', CORE, '-Itests', main,
                    *sources, '-lm', '-o', target], check=True)
    return target


def measure(tool, name, song, reference, period, mask):
    count = len(reference)
    os.environ['SAP_IRQ_PROBE_MASK'] = str(mask)
    options = dict(scheduler='frame-restart', physical_stimer=True)
    times, states, step = sap_states(tool, name, song, count, **options)
    if step != period or len(times) != count + 1 or times[0] != 0:
        raise ValueError('incomplete interval trace')
    if any(not 0 <= t - i * step < step for i, t in enumerate(times)):
        raise ValueError('skipped frame in interval trace')
    exact = sap_states(tool, name, song, count, boundaries=(period, count), **options)
    for label, rows in [('boundary', exact), ('completed', states[1:])]:
        result = compare(rows, reference, count)
        raw = sum(a == b for a, b in zip(rows, reference))
        print(f'song={song} mask={mask} sample={label} audible={result} '
              f'normalized={raw}/{count}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--frames', type=int, default=500)
    parser.add_argument('--song', type=int)
    parser.add_argument('--native-init', action='store_true', help='apply the mask only after INIT')
    parser.add_argument('--mask', type=int, action='append', choices=range(8))
    parser.add_argument('file')
    args = parser.parse_args()
    if not 1 <= args.frames <= 100000 or (args.song is not None and not 0 <= args.song <= 255):
        parser.error('expected 1..100000 frames and song in 0..255')
    song, period, _ = header(args.file)
    if args.song is not None:
        song = str(args.song)
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        reference = asap_frames(scanners(args.source, tmp)['full'], args.file, song, args.frames)
        if len(reference) != args.frames:
            raise ValueError('incomplete ASAP trace')
        tool = build(tmp, args.native_init)
        print('init=native' if args.native_init else 'init=profile')
        for mask in args.mask or range(8):
            measure(tool, args.file, song, reference, period, mask)


if __name__ == '__main__':
    main()
