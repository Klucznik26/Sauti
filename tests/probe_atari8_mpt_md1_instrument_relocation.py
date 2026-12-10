#!/usr/bin/env python3
"""Original MD1 R5-relative instrument clock over all 256 code phases.

External player source only; no player/music bytes are bundled. The C probe
stages native pointer liveness before CPU execution and compares SKCTL/RANDOM
edges. This does not predict PLAY->R5 or arbitrary sampler/IRQ scheduling.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('source', type=Path)
    parser.add_argument('--xasm', default='xasm')
    args = parser.parse_args()
    source = args.source.read_text()
    pattern = r'(?mi)^\s*org\s+\$0500\s*$'
    if len(re.findall(pattern, source)) != 1:
        parser.error('expected one original ORG $0500')
    env = os.environ.copy()
    env['MPT_MD1_INSTRUMENT_CLOCK_ONLY'] = '1'
    skctl = random_reads = calls = writes = 0
    with tempfile.TemporaryDirectory(prefix='sauti-md1-instrument-') as name:
        root = Path(name)
        assembly, binary, labels = (root / f'mpt.{ext}' for ext in ('asx', 'obx', 'labels'))
        for phase in range(256):
            assembly.write_text(re.sub(pattern, f' org ${0x500+phase:04X}', source))
            subprocess.run([args.xasm, str(assembly), '-q', '-o', str(binary), '-t', str(labels)],
                           check=True, capture_output=True)
            result = subprocess.run([str(args.probe.resolve()), str(binary), str(labels)],
                                    env=env, capture_output=True, text=True)
            clock = re.search(r'original MD1 instrument clock: (\d+) SKCTL edges, (\d+) RANDOM reads', result.stdout)
            music = re.search(r'original MD1 music\+sampler: calls=(\d+) ordered_writes=(\d+)', result.stdout)
            if (result.returncode or not clock or not music or
                    int(clock[1]) != 128 or int(clock[2]) != 88 or int(music[1]) != 136):
                raise SystemExit(f'phase={phase:02x}:\n{result.stdout}{result.stderr}')
            skctl += int(clock[1])
            random_reads += int(clock[2])
            calls += int(music[1])
            writes += int(music[2])
    print(f'PASS: original MD1 instrument relocation: {calls} PLAY calls, {writes} ordered writes, '
          f'{skctl} SKCTL edges, {random_reads} RANDOM reads; all 256 code phases, '
          'D8/D15, bank 2/16 slots; R5-relative timing, no whole-PLAY/IRQ claim')


if __name__ == '__main__':
    main()
