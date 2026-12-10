#!/usr/bin/env python3
"""Check continuous native MD2 split/PLAY PCM against an external original player.

Three code/header layouts, three rates and raw/refreshed execution. The C probe
includes PAL/NTSC and 2/16-slot banks. This is explicit half-pair intervention,
not an IRQ scheduler or a hardware recording comparison.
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
    cases = calls = writes = frames = 0
    with tempfile.TemporaryDirectory(prefix='sauti-md2-split-pcm-') as name:
        root = Path(name)
        assembly, binary, labels = (root / f'mpt.{ext}' for ext in ('asx', 'obx', 'labels'))
        for origin in (0x500, 0x5c2, 0x5eb):
            assembly.write_text(re.sub(pattern, f' org ${origin:04X}', source))
            subprocess.run([args.xasm, str(assembly), '-q', '-o', str(binary), '-t', str(labels)],
                           check=True, capture_output=True)
            for rate in (8000, 44100, 192000):
                for refresh in (False, True):
                    env = os.environ.copy()
                    env['MPT_MD2_BANK_LOW'] = str(origin & 255)
                    env['MPT_MD2_PCM_RATE'] = str(rate)
                    env.pop('MPT_MD2_REFRESH', None)
                    if refresh:
                        env['MPT_MD2_REFRESH'] = '1'
                    result = subprocess.run([str(args.probe.resolve()), str(binary), str(labels), '--half-play-only'],
                                            env=env, capture_output=True, text=True)
                    continuous = result.stdout.count('PASS: native MD2 continuous split/PLAY PCM:')
                    halves = re.findall(r'original MD2 split/PLAY/resume: (\d+) interventions, (\d+) timed sampler writes', result.stdout)
                    pcm = re.search(r'native timed PCM vs original MD2 execution: (\d+) complete frames at (\d+) Hz', result.stdout)
                    if (result.returncode or continuous != 12 or len(halves) != 12 or
                            not pcm or int(pcm[2]) != rate or
                            result.stdout.count('PASS: native MD2 PLAY PCM:') != 12 or
                            (refresh and 'PASS: original MD2 refreshed pair clock:' not in result.stdout)):
                        raise SystemExit(f'origin={origin:04x} rate={rate} refresh={refresh}:\n{result.stdout}{result.stderr}')
                    cases += continuous
                    calls += sum(int(m[0]) for m in halves)
                    writes += sum(int(m[1]) for m in halves)
                    frames += int(pcm[1])
    print(f'PASS: original MD2 continuous split PCM: {cases} cases, {calls} PLAY interventions, '
          f'{writes} sampler writes, {frames} exact PCM frames; three code/header layouts, '
          '8/44.1/192 kHz, raw/refresh, PAL/NTSC, bank 2/16 slots; no IRQ scheduler claim')


if __name__ == '__main__':
    main()
