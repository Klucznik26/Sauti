#!/usr/bin/env python3
"""Verify native sampler INIT timing at all 256 original MPT 2.4 code phases.

External source/player only. Changes ORG in a temporary copy, assembles with
xasm, runs the original CPU oracle; no player bytes are added to Sauti.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('probe', type=Path)
    p.add_argument('source', type=Path)
    p.add_argument('--xasm', default='xasm')
    args = p.parse_args()
    source = args.source.read_text()
    pattern = r'(?mi)^\s*org\s+\$0500\s*$'
    if len(re.findall(pattern, source)) != 1:
        p.error('expected one original ORG $0500')
    cases = frames = 0
    with tempfile.TemporaryDirectory(prefix='sauti-sampler-init-reloc-') as name:
        root = Path(name)
        assembly, binary, labels = (root / f'mpt.{ext}' for ext in ('asx', 'obx', 'labels'))
        for phase in range(256):
            assembly.write_text(re.sub(pattern, f' org ${0x500+phase:04X}', source))
            subprocess.run([args.xasm, str(assembly), '-q', '-o', str(binary), '-t', str(labels)],
                           check=True, capture_output=True)
            result = subprocess.run([str(args.probe.resolve()), str(binary), str(labels), '--short'],
                                    capture_output=True, text=True)
            match = re.search(r'original sampler INIT 3/5/6/7: (\d+) cases, (\d+) exact PCM frames', result.stdout)
            if result.returncode or not match:
                raise SystemExit(f'phase={phase:02x}:\n{result.stdout}{result.stderr}')
            cases += int(match[1])
            frames += int(match[2])
    print(f'PASS: original sampler INIT relocation: 256 code phases, {cases} cases, {frames} exact PCM frames; '
          'D8/D15 branch crossing, both dispatch table crossings, PAL/NTSC and raw/refresh')


if __name__ == '__main__':
    main()
