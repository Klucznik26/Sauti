#!/usr/bin/env python3
"""Compare startup hypotheses using pinned local ASAP write-capture reports.

This diagnoses PCM differences, not conformance. No fitted delay, polarity,
clock change, reference-derived production default, or imported player code.
Music, independently supplied ASAP sources and PCM stay outside the repository.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def correlation(a, b):
    ma, mb = sum(a)/len(a), sum(b)/len(b)
    aa = sum((x-ma)**2 for x in a)
    bb = sum((x-mb)**2 for x in b)
    return sum((x-ma)*(y-mb) for x, y in zip(a, b))/math.sqrt(aa*bb) if aa and bb else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--renderer', required=True, type=Path)
    parser.add_argument('--capture-report', required=True, type=Path, action='append')
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    renderer = args.renderer.resolve()
    output = args.output.resolve()
    if output.exists():
        parser.error('output must be a new directory')
    # Validate independent capture provenance before rendering any variants.
    captures = []
    for path in args.capture_report:
        path = path.resolve()
        report = json.loads(path.read_text())
        if not (report.get('hooked_plain_pcm_identical') and report.get('converter_pcm_identical')):
            parser.error('capture must confirm hooked/plain/asapconv PCM identity')
        sources = report.get('sources', [])
        modules = [entry for entry in sources if Path(entry['path']).suffix.lower() == '.rmt']
        if len(modules) != 1:
            parser.error('capture must describe exactly one RMT module')
        module = Path(modules[0]['path'])
        selected = [entry for entry in sources if Path(entry['path']).name in ('asap.c', 'asap.h')]
        if len(selected) != 2:
            parser.error('capture must pin independent ASAP sources')
        selected += modules
        artifacts = report.get('artifacts', [])
        required = {name: next((entry for entry in artifacts if Path(entry['path']).name == name), None)
                    for name in ('trace.tsv', 'hooked.raw', 'plain.raw')}
        if not all(required.values()):
            parser.error('capture lacks trace and raw PCM artifacts')
        selected += list(required.values())
        for entry in selected:
            if sha(Path(entry['path'])) != entry['sha256']:
                raise ValueError('capture input/artifact changed: ' + entry['path'])
        if report.get('sample_rate') != 48000:
            parser.error('capture must use the renderer sample rate: 48000 Hz')
        song = report.get('song')
        if type(song) is not int or not 0 <= song <= 255:
            parser.error('capture must identify an RMT subsong in 0..255')
        seconds = min(2, report['milliseconds']//1000)
        channels = report['channels']
        if seconds < 1 or channels not in (1, 2):
            parser.error('capture needs at least one full second and mono/stereo PCM')
        reference = Path(required['hooked.raw']['path']).read_bytes()
        if reference != Path(required['plain.raw']['path']).read_bytes():
            raise ValueError('hooked and plain PCM no longer match')
        if len(reference) != report['milliseconds']*48*channels*2:
            raise ValueError('reference PCM shape differs from capture report')
        captures.append((path, module, Path(required['trace.tsv']['path']), seconds, channels, song, reference, selected))
    output.mkdir(parents=True)
    rows = []
    renderer_hash = sha(renderer)
    for index, (report_path, module, trace, seconds, channels, song, raw_reference, selected) in enumerate(captures):
        reference = struct.unpack('<' + str(seconds*48000*channels) + 'h', raw_reference[:seconds*48000*channels*2])
        row = {'module': module.name, 'module_sha256': sha(module),
               'capture_report': str(report_path), 'capture_report_sha256': sha(report_path),
               'trace_sha256': sha(trace), 'seconds': seconds, 'channels': channels, 'song': song, 'variants': {}}
        variants = [('default', []), ('timed', ['--timed-writes']),
                    ('approximate-init', ['--timed-writes', '--init-trace']),
                    ('observed-init', ['--timed-writes', '--init-events=' + str(trace)])]
        for name, options in variants:
            target = output/f'{index}-{name}.raw'
            command = [str(renderer), str(module), str(target), str(seconds), f'--subsong={song}', *options]
            proc = subprocess.run(command, capture_output=True, text=True, timeout=120)
            if proc.returncode:
                raise RuntimeError(f'{name} failed: {proc.stderr}')
            raw = target.read_bytes()
            if len(raw) != seconds*48000*channels*2:
                raise ValueError('rendered PCM shape mismatch')
            values = struct.unpack('<' + str(len(reference)) + 'h', raw)
            row['variants'][name] = {'pcm_sha256': sha(target), 'frames': seconds*48000,
                                     'command': command, 'stderr': proc.stderr.strip(),
                                     'sample_correlation': [correlation(values[ch::channels], reference[ch::channels]) for ch in range(channels)]}
        row['observed_equals_approximate_pcm'] = (row['variants']['observed-init']['pcm_sha256'] ==
                                                 row['variants']['approximate-init']['pcm_sha256'])
        for entry in selected:
            if sha(Path(entry['path'])) != entry['sha256']:
                raise ValueError('capture changed during rendering')
        rows.append(row)
        print(module.name, 'observed INIT == approximation:', row['observed_equals_approximate_pcm'], flush=True)
    if sha(renderer) != renderer_hash:
        raise ValueError('renderer changed during measurement')
    result = {'schema_version': 1, 'diagnostic_only': True, 'independent_pcm_conformance': False,
              'renderer_sha256': renderer_hash, 'rows': rows}
    (output/'report.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
