#!/usr/bin/env python3
"""Compare authored v1 instruments with pinned original ASAP player registers.

SAP profiles are exported once by that same unmodified source. Only each
module segment is replaced, so zero-duration raw RMT discovery cannot hide
silent or unusual instruments. No tuning/phase fit, PCM or EOF acceptance.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess

from rmt_v1_instrument_fixture import COUNTS, SEEDS, control_fixtures, fixtures

PINS = {'asap.c': '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72',
        'asap.h': '5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f'}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def module_segment(sap):
    pos = sap.index(b'\xff\xff')
    found = []
    while pos < len(sap):
        if sap[pos:pos+2] == b'\xff\xff':
            pos += 2
            continue
        if len(sap)-pos < 4:
            raise ValueError('incomplete SAP segment')
        first, last = struct.unpack_from('<HH', sap, pos)
        end = pos+4+last-first+1
        if last < first or end > len(sap):
            raise ValueError('invalid SAP segment')
        if first == 0x4000:
            found.append((pos, end))
        pos = end
    if len(found) != 1:
        raise ValueError('expected exactly one original module segment')
    return found[0]


def register_rows(text, count, channels, indexed):
    lines = text.decode().splitlines()
    if len(lines) != count:
        raise ValueError('incorrect register row count')
    result = []
    for index, line in enumerate(lines):
        tokens = line.split()
        if indexed:
            if not tokens or tokens.pop(0) != str(index):
                raise ValueError('incorrect native row index')
        if len(tokens) != channels//4*9 or any(len(token) != 2 for token in tokens):
            raise ValueError('incorrect register row width')
        row = bytes.fromhex(' '.join(tokens))
        if len(row) != len(tokens):
            raise ValueError('incorrect register byte')
        result.append(row)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asap', type=Path, help='directory containing pinned asap.c/asap.h')
    parser.add_argument('output', type=Path, help='new directory, retained on failure')
    parser.add_argument('--matrix', choices=('all', 'controls', *COUNTS), default='all')
    parser.add_argument('--native', type=Path, help='supplied register probe, e.g. actual negative-control build')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    external = args.asap.resolve(strict=True)
    for name, digest in PINS.items():
        if sha(external/name) != digest:
            raise SystemExit('Unreviewed ASAP source: '+name)
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    report = {'scope': 'PAL engine1 logical registers only, fixed original player/default native tuning; no time/PCM/EOF acceptance',
              'seeds': SEEDS, 'source_pins': PINS, 'commands': [], 'rows': [],
              'tool_sha256': sha(Path(__file__)),
              'generator_sha256': sha(Path(__file__).with_name('rmt_v1_instrument_fixture.py')),
              'bridge_sha256': sha(Path(__file__).with_name('asap_rmt_matrix_bridge.inc'))}

    def save():
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')

    def run(command, log):
        command = list(map(str, command))
        with (out/log).open('wb') as stream:
            process = subprocess.run(command, env=env, stdout=stream, stderr=subprocess.STDOUT)
        report['commands'].append({'command': command, 'exit': process.returncode, 'log': log, 'log_sha256': sha(out/log)})
        save()
        if process.returncode:
            raise SystemExit('Build/export failed: '+log)

    flags = ['-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
             '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-no-pie']
    cc = os.environ.get('CC', 'cc')
    if args.native:
        native = args.native.resolve(strict=True)
        report['native_source_pins'] = None
    else:
        native = out/'native'
        files = [repo/'tests/dump_atari8_rmt_registers.c']+[
            repo/f'src/decoders/retro/atari8/atari8_{n}.c'
            for n in ('rmt', 'rmt_voice', 'rmt_cycle', 'rmt_player', 'rmt_stream', 'core', 'pokey', 'pcm')]
        report['native_source_pins'] = {str(p.relative_to(repo)): sha(p) for p in
                                       [*files, *(repo/'src/decoders/retro/atari8').glob('*.h')]}
        run([cc, *flags, *files, '-o', native], 'native-build.log')
    reference = out/'reference'
    combined = (external/'asap.c').read_bytes()+b'\n'+Path(__file__).with_name('asap_rmt_matrix_bridge.inc').read_bytes()
    (out/'reference.c').write_bytes(combined)
    report['combined_source_sha256'] = sha(out/'reference.c')
    run([cc, '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-O1', '-g', '-fsanitize=address,undefined',
         '-fno-sanitize=shift-base', '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(external),
         out/'reference.c', '-lm', '-o', reference], 'reference-build.log')
    report['native_sha256'], report['reference_sha256'] = sha(native), sha(reference)
    profiles = {}
    for index, data, metadata in fixtures('single'):
        if index > 1:
            break
        path = out/f'profile-{index}.rmt'; path.write_bytes(data)
        sap = out/f'profile-{index}.sap'
        run([reference, '--export', path, sap], f'profile-{index}.log')
        template = sap.read_bytes(); begin, end = module_segment(template)
        profiles[metadata['stereo']] = (template, begin, end)
    report['profiles_sha256'] = {str(i): sha(out/f'profile-{i}.sap') for i in (0, 1)}
    failed = []
    matrices = list(COUNTS) if args.matrix == 'all' else [args.matrix]
    for kind in matrices:
        (out/kind).mkdir()
        count = 1024 if kind == 'wrap' else 256
        if kind == 'controls':
            count = 64
        cases = control_fixtures() if kind == 'controls' else fixtures(kind)
        for index, data, metadata in cases:
            directory = out/kind/f'{index:04d}'; directory.mkdir()
            module = directory/'test.rmt'; module.write_bytes(data)
            template, begin, end = profiles[metadata['stereo']]
            sap = directory/'test.sap'; sap.write_bytes(template[:begin]+data[2:]+template[end:])
            row = dict(metadata, matrix=kind, index=index, count=count,
                       module_sha256=sha(module), sap_sha256=sha(sap))
            traces = {}
            for name, binary, path, tail in [('native', native, module, ['--logical', '--start-line', '0']),
                                              ('reference', reference, sap, [])]:
                command = [str(binary), str(path), str(count), *tail]
                process = subprocess.run(command, env=env, capture_output=True)
                (directory/(name+'.rows')).write_bytes(process.stdout)
                (directory/(name+'.stderr')).write_bytes(process.stderr)
                row[name] = {'command': command, 'exit': process.returncode,
                             'stdout_sha256': sha(directory/(name+'.rows')),
                             'stderr_sha256': sha(directory/(name+'.stderr'))}
                try:
                    traces[name] = register_rows(process.stdout, count, metadata['channels'], name == 'native')
                except (ValueError, UnicodeError) as error:
                    row[name]['parse_error'] = str(error)
            row['equal'] = (len(traces) == 2 and traces['native'] == traces['reference'] and
                            all(row[n]['exit'] == 0 and not (directory/(n+'.stderr')).read_bytes()
                                for n in ('native', 'reference')))
            row['first_difference'] = (next((i for i, (a, b) in enumerate(zip(traces['native'], traces['reference'])) if a != b), None)
                                       if len(traces) == 2 else None)
            report['rows'].append(row)
            if not row['equal']:
                failed.append(f'{kind}/{index:04d}')
            if kind != 'controls' or index % 64 == 63 or not row['equal']:
                save()
    if args.matrix == 'controls':
        keys = {(r['control'], r['table_mode'], r['channels']) for r in report['rows']}
        if len(report['rows']) != 2048 or keys != {(c, m, n) for c in range(256)
                                                   for m in range(4) for n in (4, 8)}:
            raise SystemExit('Incomplete control matrix')
    for path, digest in (report['native_source_pins'] or {}).items():
        if sha(repo/path) != digest:
            raise SystemExit('Source changed during matrix: '+path)
    report.update(finished=True, failures=failed, cases=len(report['rows']),
                  compared_rows=sum(r['count'] for r in report['rows'] if r['equal']))
    save()
    if failed:
        raise SystemExit('FAIL: original-player RMT instrument matrix: '+', '.join(failed))
    print(f'PASS: {report["cases"]} RMT v1 instrument cases, {report["compared_rows"]} original-player register rows; '+', '.join(matrices))


if __name__ == '__main__':
    main()
