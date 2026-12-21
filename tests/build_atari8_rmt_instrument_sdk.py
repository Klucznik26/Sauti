#!/usr/bin/env python3
"""Build the two public-SDK instrument probes, retaining source/build receipts.

This command builds programs only. Run probe_atari8_rmt_instrument_sdk.py
separately for the full acceptance matrix. Requires an x86-64 NASM toolchain.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new build directory, retained on failure')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=False)
    files = [repo/'tests/probe_atari8_rmt_recovered_host.c',
             repo/'src/decoders/retro/atari8/maktabasauti_rmt.c']
    files += [repo/f'src/decoders/retro/atari8/atari8_{n}.c' for n in
              ('rmt', 'rmt_voice', 'rmt_cycle', 'rmt_player', 'rmt_stream', 'core', 'pokey', 'pcm')]
    files += [repo/f'src/maktabasauti/mks_{n}.c' for n in
              ('alloc', 'pcm', 'reader', 'io', 'core', 'nolegacy', 'registry', 'decoder')]
    assembly = repo/'src/decoders/retro/atari8/sauti_pokey_dac.asm'
    inputs = [*files, assembly, Path(__file__), Path(__file__).with_name('probe_atari8_rmt_instrument_sdk.py')]
    for directory in ('src/decoders/retro/atari8', 'include/maktabasauti', 'src/maktabasauti'):
        inputs += list((repo/directory).glob('*.h'))
    report = {'scope': 'build receipts only, not a test result',
              'source_pins': {str(p.relative_to(repo)): sha(p) for p in inputs}, 'commands': []}

    def save():
        (out/'build.json').write_text(json.dumps(report, indent=2)+'\n')

    def run(command, label):
        command = list(map(str, command))
        row = {'command': command, 'log': label+'.log'}
        report['commands'].append(row); save()
        with (out/row['log']).open('wb') as log:
            process = subprocess.run(command, cwd=repo, stdout=log, stderr=subprocess.STDOUT)
        row['exit'] = process.returncode; row['log_sha256'] = sha(out/row['log']); save()
        if process.returncode:
            raise SystemExit('Build failed; see retained '+str(out/row['log']))

    cc, nasm = os.environ.get('CC', 'cc'), os.environ.get('NASM', 'nasm')
    flags = ['-std=c11', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
             '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-no-pie',
             '-Iinclude', '-Isrc/maktabasauti']
    run([nasm, '-f', 'elf64', assembly, '-o', out/'dac.o'], 'nasm-assemble')
    run([cc, '-DSAUTI_POKEY_DAC_EXTERNAL', *flags, *files, out/'dac.o', '-lm', '-o', out/'sdk-nasm'], 'nasm-build')
    run([cc, *flags, *files, '-lm', '-o', out/'sdk-portable'], 'portable-build')
    for path, digest in report['source_pins'].items():
        if sha(repo/path) != digest:
            raise SystemExit('Source changed during build: '+path)
    report.update(built=True, binaries={name: sha(out/name) for name in ('sdk-nasm', 'sdk-portable')},
                  object_sha256=sha(out/'dac.o'))
    save()
    print('BUILT: SDK NASM and portable probes; full test matrix has not been run by this command')


if __name__ == '__main__':
    main()
