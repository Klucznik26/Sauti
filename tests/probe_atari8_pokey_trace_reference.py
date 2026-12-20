#!/usr/bin/env python3
"""Replay validated ASAP capture reports against optional independent C012294.

Clock selection is explicit. Both models receive Init64, AUDF=7/AUDC=0,
AUDCTL=0, SKCTL=3 and STIMER4 before original trace clock zero. All observed
INIT/playback writes retain their order and timestamps. This controlled
digital experiment does not reconstruct ASAP's internal startup, validate
its CPU timestamps as physical bus timing, or prove analog PCM conformance.
IRQST and physical IRQ are observed separately, including immediate write
edges; counters distinguish genuinely active timer IRQ from disabled masks.
Exit 0 means equal digital traces; 1 means differences; 2 means invalid input.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import wave

ASAP_SHA256 = '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def number(text, base=10):
    require(re.fullmatch('[0-9]+' if base == 10 else '[0-9a-fA-F]+', text), 'invalid number')
    value = int(text, base)
    require(value <= 0xffffffff, 'number out of range')
    return value


def capture(path):
    report = json.loads(path.read_text())
    require(report['schema_version'] == 1 and report['hooked_plain_pcm_identical'] is True
            and report['converter_pcm_identical'] is True, 'capture needs hooked/plain/converter proof')
    pins = [{'path': str(path), 'sha256': sha(path)}]
    for row in report['sources'] + report['artifacts']:
        require(sha(Path(row['path'])) == row['sha256'], 'capture pin changed: ' + row['path'])
        pins.append(row)
    require(any(Path(row['path']).name == 'asap.c' and row['sha256'] == ASAP_SHA256
                for row in report['sources']), 'unreviewed ASAP source')
    trace = path.parent / 'trace.tsv'
    require(any(Path(row['path']) == trace and row['sha256'] == sha(trace)
                for row in report['artifacts']), 'unpinned trace')
    channels, frames = report['channels'], report['pcm_frames']
    require(channels in (1, 2) and report['sample_rate'] == 48000
            and 1 <= report['milliseconds'] <= 2000
            and frames == 48 * report['milliseconds'], 'capture shape')
    pcm = (path.parent / 'hooked.raw').read_bytes()
    require(len(pcm) == frames * channels * 2 and pcm == (path.parent / 'plain.raw').read_bytes(), 'capture PCM changed')
    with wave.open(str(path.parent / 'converter.wav'), 'rb') as wav:
        require((wav.getframerate(), wav.getsampwidth(), wav.getnchannels(), wav.getnframes())
                == (48000, 2, channels, frames) and wav.readframes(frames) == pcm, 'converter proof changed')
    events, boundaries, ends = [], [], []
    last, calls = 0, 0
    counts = [0, 0]
    for line in trace.read_text().splitlines():
        fields = line.split('\t')
        if fields[0] == 'W' and len(fields) == 6:
            phase, call, cycle = map(number, fields[1:4])
            address, value = (number(s, 16) for s in fields[4:])
            require(phase <= 1 and cycle >= last and 0xd200 <= address <= 0xd2ff
                    and value <= 255, 'invalid write')
            last = cycle
            counts[phase] += 1
            events.append((cycle, int(channels == 2 and bool(address & 16)), address & 15, value))
        elif fields[0] == 'P' and len(fields) == 4:
            phase, call, cycle = map(number, fields[1:])
            require(phase <= 1 and cycle >= last, 'invalid player dispatch')
            last, calls = cycle, calls + 1
        elif fields[0] in ('B', 'E') and len(fields) == 4:
            (boundaries if fields[0] == 'B' else ends).append(tuple(map(number, fields[1:])))
        else:
            raise ValueError('unknown trace record')
    require(len(boundaries) == len(ends) == 1 and events, 'incomplete trace')
    end = ends[0][0]
    require(0 < end <= 10000000 and last < end and len(events) <= 100000
            and ends[0][2] == len(pcm) and boundaries[0][0] == report['playback_open_cycle']
            and boundaries[0][0] < end and counts == [report['init_writes'], report['playback_writes']]
            and calls == report['player_calls'], 'trace summary differs')
    return report, events, end, pins


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reports', type=Path, nargs='+')
    parser.add_argument('--reference-dir', type=Path, required=True)
    parser.add_argument('--clock', choices=('pal', 'ntsc'), required=True)
    parser.add_argument('--output', type=Path, required=True, help='fresh directory')
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--cc', default='cc')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parent.parent
    output = args.output.resolve()
    reference = args.reference_dir.resolve()
    reports = [p.resolve() for p in args.reports]
    require(len(set(reports)) == len(reports), 'duplicate reports')
    validated = [capture(p) for p in reports]
    catalog_path = repo / 'tests/atari8_pokey_reference_sources.json'
    catalog = json.loads(catalog_path.read_text())
    pins = [{'path': str(catalog_path), 'sha256': sha(catalog_path)}]
    source_names = ['tests/probe_atari8_pokey_trace_reference.c',
                    'tests/probe_atari8_pokey_trace_reference.py',
                    'src/decoders/retro/atari8/atari8_pokey.c',
                    'src/decoders/retro/atari8/atari8_pokey.h']
    copies = [(repo / name, Path('frozen') / name) for name in source_names]
    for row in catalog['files']:
        source = reference / Path(row['path']).name
        require(sha(source) == row['sha256'], 'reference pin changed')
        copies.append((source, Path('reference') / source.name))
    output.mkdir(parents=True, exist_ok=False)
    frozen = {}
    for source, relative in copies:
        target = output / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(source.read_bytes())
        digest = sha(target)
        pins.append({'path': str(source), 'sha256': digest})
        frozen[str(relative)] = digest
    flags = ['-std=c11', '-O1' if args.sanitize else '-O2', '-Wall', '-Wextra', '-Werror']
    if args.sanitize:
        flags += ['-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-no-pie']
    command = [args.cc, *flags, '-I' + str(output / 'reference'),
               str(output / 'frozen/tests/probe_atari8_pokey_trace_reference.c'),
               str(output / 'frozen/src/decoders/retro/atari8/atari8_pokey.c'),
               str(output / 'reference/c012294.c'), '-lm', '-o', str(output / 'probe')]
    subprocess.run(command, check=True, capture_output=True, timeout=120)
    hz = 1773447 if args.clock == 'pal' else 1789773
    snapshot = dict(frozen=frozen, sources=pins, compile=command, binary_sha256=sha(output / 'probe'),
                    clock_hz=hz, sanitize=args.sanitize, scope=__doc__)
    (output / 'source-snapshot.json').write_text(json.dumps(snapshot, indent=2) + '\n')
    rows = []
    env = dict(os.environ)
    env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    for i, (path, (report, events, end, capture_pins)) in enumerate(zip(reports, validated)):
        events_path = output / f'{i:03}.events'
        events_path.write_text(f'{report["channels"]} {len(events)} {end} {hz}\n'
                               + ''.join(' '.join(map(str, event)) + '\n' for event in events))
        command = [str(output / 'probe'), str(events_path)]
        run = subprocess.run(command, capture_output=True, text=True, env=env, timeout=120)
        stdout, stderr = output / f'{i:03}.stdout', output / f'{i:03}.stderr'
        stdout.write_text(run.stdout)
        stderr.write_text(run.stderr)
        require(run.returncode in (0, 1), f'probe failed ({run.returncode}); see {stderr}')
        result = json.loads(run.stdout)
        require((result['writes'], result['clocks'], result['clock_hz'], len(result['chips']))
                == (len(events), end, hz, report['channels']), 'probe scope changed')
        equal = all(chip['prefix_mask'] == chip['first_clock'] == chip['first_mask'] == 0
                    and chip['mismatch_clocks_by_bit'] == [0] * 9
                    and chip['irq_write_status_mismatches'] == chip['irq_write_pin_mismatches'] == 0 for chip in result['chips'])
        require(run.returncode == (0 if equal else 1), 'probe status differs')
        rows.append(dict(capture_report=str(path), capture_pins=capture_pins, command=command,
                         events_sha256=sha(events_path), stdout_sha256=sha(stdout), stderr_sha256=sha(stderr),
                         exit=run.returncode, digital_equal=equal, result=result))
        print(f'{"PASS" if equal else "DIFFERENCE"}: {path.parent.name}, {len(events)} writes, {end} clocks', flush=True)
    for row in pins + [p for _, _, _, capture_pins in validated for p in capture_pins]:
        require(sha(Path(row['path'])) == row['sha256'], 'source changed during replay')
    for name, digest in frozen.items():
        require(sha(output / name) == digest, 'frozen file changed')
    require(sha(output / 'probe') == snapshot['binary_sha256'], 'binary changed')
    result = dict(pass_all=all(row['digital_equal'] for row in rows), rows=rows,
                  snapshot_sha256=sha(output / 'source-snapshot.json'),
                  clocks=sum(row['result']['clocks'] for row in rows),
                  chip_clocks=sum(row['result']['clocks'] * len(row['result']['chips']) for row in rows),
                  writes=sum(row['result']['writes'] for row in rows),
                  independent_analog_pcm_conformance=False, original_startup_conformance=False,
                  full_goal_complete=False, scope=__doc__)
    (output / 'report.json').write_text(json.dumps(result, indent=2) + '\n')
    return 0 if result['pass_all'] else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
        print(str(error), file=sys.stderr)
        sys.exit(2)
