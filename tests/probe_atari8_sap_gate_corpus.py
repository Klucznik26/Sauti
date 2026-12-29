#!/usr/bin/env python3
"""Measure SAP B/C/D/S digital gates against C012294, one bounded window per song.

Default songs only unless --all-songs is specified. The restart retry is
explicit in the report. An inactive gate window can contain volume-only PCM.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import re
from pathlib import Path
import subprocess


def duration_ms(value):
    match = re.fullmatch(rb'(?:(\d{1,2}):([0-5]\d)|(\d{1,2}))(?:\.(\d{1,3}))?(?: LOOP)?', value)
    if not match:
        return None
    minutes, seconds, standalone, fraction = match.groups()
    return (int(minutes or 0) * 60 + int(seconds or standalone)) * 1000 + int((fraction or b'').ljust(3, b'0'))


def tasks(root, all_songs, types='BC', nonstandard=False, declared_max_ms=None):
    for path in sorted(root.rglob('*')):
        if path.suffix.lower() != '.sap' or not path.is_file():
            continue
        data = path.read_bytes()
        times = []
        fields = {}
        ntsc = False
        for line in data.split(b'\xff\xff', 1)[0].splitlines():
            parts = line.split()
            if parts[:1] == [b'TIME']:
                times.append(duration_ms(b' '.join(parts[1:])))
            if parts == [b'NTSC']:
                ntsc = True
            if len(parts) == 2:
                fields[parts[0]] = parts[1]
        kind = fields.get(b'TYPE')
        if not kind or kind not in [t.encode() for t in types]:
            continue
        count = int(fields.get(b'SONGS', b'1'))
        default = int(fields.get(b'DEFSONG', b'0'))
        if not 0 <= default < count <= 256:
            raise ValueError(f'invalid song range in {path}')
        default_period = 78 if kind == b'S' else 262 if ntsc else 312
        period = int(fields.get(b'FASTPLAY', default_period))
        if not 1 <= period <= 32767:
            raise ValueError(f'invalid FASTPLAY in {path}')
        if nonstandard and period == default_period:
            continue
        digest = hashlib.sha256(data).hexdigest()
        for song in range(count) if all_songs else [default]:
            ms = times[song] if song < len(times) else None
            if declared_max_ms is not None and not (ms and ms <= declared_max_ms):
                continue
            yield dict(duration_ms=ms, file=str(path.relative_to(root)), song=song, type=kind.decode(), sha256=digest,
                       service=kind == b'D' and b'PLAYER' in fields,
                       fastplay=period, clock=1789773 if ntsc else 1773447)


def irq_selection(rows, report):
    """Replay songs with either reference or native IRQ activity, including differences."""
    selected = {}
    with report.open() as stream:
        for line in stream:
            prior = json.loads(line)
            for attempt in prior['attempts']:
                chips = attempt['chips']
                if chips and (chips[0]['ref_irq_asserted'] or chips[0]['cpu_irq_asserted']):
                    selected[prior['file'], prior['song']] = prior['sha256']
                    break
    for row in rows:
        key = row['file'], row['song']
        if key in selected:
            if row['sha256'] != selected[key]:
                raise ValueError(f'changed SAP input for {key}')
            yield row


def classify(code, chips):
    if code not in (0, 1, 2) or len(chips) not in (1, 2):
        return 'error'
    if any(c['chip'] != i or c['checks'] <= 0 or c['checks'] != chips[0]['checks']
           for i, c in enumerate(chips)):
        return 'error'
    if not any(c['active'] for c in chips):
        if code != 2:
            return 'error'
        if any(any(c['raw'] + c['gate']) for c in chips):
            return 'inactive_diff'
        return 'volume_only' if any(c.get('volume_only') for c in chips) else 'inactive'
    if any(c['bad'] for c in chips):
        return 'active_diff' if code == 1 else 'error'
    if any(any(c['raw'] + c['gate']) for c in chips):
        return 'muted_diff' if code == 1 else 'error'
    return 'match' if code == 0 else 'error'


def classify_irq(chips):
    """Check the primary CPU input and both timer status registers separately."""
    if not chips:
        return 'error'
    base = chips[0]
    required = ('cpu_irq_delta_clocks', 'ref_irq_asserted', 'cpu_irq_asserted')
    if any(key not in base for key in required) or any(
            'timer_status_delta_clocks' not in chip for chip in chips):
        return 'unverified'
    if any(chip.get('serial_status_delta_clocks') for chip in chips):
        return 'serial_and_cpu_diff' if base['cpu_irq_delta_clocks'] else 'serial_diff'
    if any(chip['timer_status_delta_clocks'] for chip in chips):
        return 'timer_and_cpu_diff' if base['cpu_irq_delta_clocks'] else 'timer_diff'
    if base['cpu_irq_delta_clocks']:
        return 'cpu_diff'
    if base['ref_irq_asserted'] != base['cpu_irq_asserted']:
        return 'error'
    return 'match' if base['ref_irq_asserted'] else 'inactive'


def classify_random(chips):
    """Inactive POKEY voices can still supply RANDOM to the GTIA speaker."""
    if not chips:
        return 'error'
    if any('random_reads' not in c or 'random_bad' not in c for c in chips):
        return 'unverified'
    if any(not 0 <= c['random_bad'] <= c['random_reads'] for c in chips):
        return 'error'
    if any(c['random_bad'] for c in chips):
        return 'diff'
    return 'match' if any(c['random_reads'] for c in chips) else 'inactive'


def classify_entry(chips):
    """Report CPU frame checks independently of line activity and audio."""
    if not chips:
        return 'error'
    c = chips[0]
    if 'irq_entries' not in c or 'irq_entry_bad' not in c:
        return 'unverified'
    if c['irq_entry_bad']:
        return 'diff'
    return 'match' if c['irq_entries'] else 'inactive'


def classify_timing(row, intervals, chips):
    """Use header timing and measured clocks independent of decoder fields."""
    if not chips or 'grid_bad' not in chips[0]:
        return 'unverified'
    c = chips[0]
    if row.get('type') == 'S':
        if 'softsynth_checks' not in c or 'softsynth_bad' not in c:
            return 'unverified'
        if c['softsynth_checks'] != intervals or c['softsynth_bad'] or c['missed']:
            return 'diff'
    elapsed = c['checks'] - c['origin']
    period = row['fastplay'] * 114
    if 'grid_periods_requested' in row:
        target = row['grid_periods_requested'] * period
        if elapsed < target or intervals > row['grid_periods_requested']:
            return 'diff'
    generated = elapsed * 48000 // row['clock']
    expected = generated
    if c.get('declared_eof'):
        expected = row['duration_ms'] * 48
        if generated < expected or c['generated_frames'] != generated:
            return 'diff'
    if (c['period'] != period or c['grid_bad'] or c['pcm_clock_bad']
            or elapsed // period != intervals + c['missed']
            or expected != c['pcm_frames']):
        return 'diff'
    return 'match'


def video_intervals(row, frames):
    """Cover whole video frames, rounding up to the next service boundary."""
    lines = 262 if row['clock'] == 1789773 else 312
    return (frames * lines + row['fastplay'] - 1) // row['fastplay']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('probe', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--types', default='BC', help='subset of BCDS (default BC)')
    parser.add_argument('--all-songs', action='store_true')
    parser.add_argument('--irq-active-from', type=Path,
                        help='restrict selected songs to those with IRQ activity in a previous JSONL report')
    window = parser.add_mutually_exclusive_group()
    window.add_argument('--intervals', type=int)
    window.add_argument('--video-frames', type=int,
                        help='cover this many PAL/NTSC frames, rounded up to whole FASTPLAY intervals')
    parser.add_argument('--declared-max-ms', type=int,
                        help='run to EOF for positive TIME entries up to this duration')
    parser.add_argument('--nonstandard-fastplay', action='store_true',
                        help='only periods differing from the type and region default')
    parser.add_argument('--min-ms', type=int, default=0,
                        help='increase interval count to cover at least this much nominal time')
    parser.add_argument('--workers', type=int, default=4)
    args = parser.parse_args()
    if args.video_frames is not None and (not 1 <= args.video_frames <= 100000
                                          or args.declared_max_ms is not None or args.min_ms):
        parser.error('expected 1..100000 video frames without --declared-max-ms or --min-ms')
    if args.declared_max_ms is not None and (not 1 <= args.declared_max_ms <= 3600000
                                              or args.intervals is not None or args.min_ms):
        parser.error('expected 1..3600000 ms without --intervals or --min-ms')
    if args.intervals is None:
        args.intervals = 64
    if not 1 <= args.intervals <= 100000 or not 1 <= args.workers <= 32:
        parser.error('expected 1..100000 intervals and 1..32 workers')
    if not args.types or set(args.types) - set('BCDS'):
        parser.error('expected a nonempty subset of BCDS')
    if args.min_ms < 0:
        parser.error('expected nonnegative minimum duration')
    probe = args.probe.resolve(strict=True)
    identity = hashlib.sha256(probe.read_bytes()).hexdigest()

    def run(row):
        path = args.archive / row['file']
        unit = 114000 * row['fastplay']
        intervals = max(args.intervals, (args.min_ms * row['clock'] + unit - 1) // unit)
        if args.video_frames:
            intervals = video_intervals(row, args.video_frames)
        if intervals > 100000:
            raise ValueError(f'window exceeds probe limit for {path}')
        attempts = []
        modes = ['standard', 'restart'] if row['type'] == 'B' else ['standard']
        for mode in (['service-stack'] if row['service'] else modes):
            window_arg = 'declared' if args.declared_max_ms else str(intervals)
            if args.video_frames:
                window_arg = f'grid:{intervals}'
            command = [probe, path, window_arg, mode, str(row['song'])]
            result = subprocess.run(command, capture_output=True, text=True)
            chips = [json.loads(line) for line in result.stdout.splitlines()]
            status = classify(result.returncode, chips)
            irq = 'error' if status == 'error' else classify_irq(chips)
            attempts.append(dict(mode=mode, code=result.returncode, status=status, irq=irq,
                                 chips=chips, stderr=result.stderr))
            if result.returncode != 2 or chips:
                break
        if args.declared_max_ms:
            intervals = chips[0]['intervals'] if chips and chips[0].get('declared_eof') else None
        if args.video_frames:
            row['video_frames_requested'] = args.video_frames
            row['grid_periods_requested'] = intervals
            intervals = chips[0]['intervals'] if chips else None
        timing = classify_timing(row, intervals, chips) if intervals is not None else 'unverified'
        return dict(**row, intervals=intervals, timing=timing, probe=identity, attempts=attempts, status=status, irq=irq,
                    random=classify_random(chips) if status != 'error' else 'error',
                    entry=classify_entry(chips) if status != 'error' else 'error')

    counts = Counter()
    rows = tasks(args.archive, args.all_songs, args.types, args.nonstandard_fastplay, args.declared_max_ms)
    if args.irq_active_from:
        rows = irq_selection(rows, args.irq_active_from)
    with args.output.open('x') as out, ThreadPoolExecutor(args.workers) as pool:
        for row in pool.map(run, rows):
            print(json.dumps(row), file=out, flush=True)
            counts[row['type'], row['status']] += 1
            counts[row['type'], 'entry_' + row['entry']] += 1
            counts[row['type'], 'random_' + row['random']] += 1
            counts[row['type'], 'irq_' + row['irq']] += 1
            counts[row['type'], 'timing_' + row['timing']] += 1
    if not counts:
        parser.error('no matching SAP entries')
    for key, n in sorted(counts.items()):
        print(*key, n)


if __name__ == '__main__':
    main()
