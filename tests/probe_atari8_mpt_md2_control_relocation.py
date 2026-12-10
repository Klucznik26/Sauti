#!/usr/bin/env python3
"""Original MPT 2.4 MD2 control timing over code/bank-header phases.

External source/player only. Changes ORG in a temporary copy. Compares native
R5/STOP and early drum timestamps; no observed CPU timing is fed to the clock.
"""
import argparse
import os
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
    cases = calls = drums = 0
    with tempfile.TemporaryDirectory(prefix='sauti-md2-control-clock-') as name:
        root = Path(name)
        assembly, binary, labels = (root / f'mpt.{ext}' for ext in ('asx', 'obx', 'labels'))
        for phase in range(256):
            assembly.write_text(re.sub(pattern, f' org ${0x500+phase:04X}', source))
            subprocess.run([args.xasm, str(assembly), '-q', '-o', str(binary), '-t', str(labels)],
                           check=True, capture_output=True)
            for refresh in (False, True):
                env = os.environ.copy()
                env['MPT_MD2_BANK_LOW'] = str(phase)
                env.pop('MPT_MD2_REFRESH', None)
                if refresh:
                    env['MPT_MD2_REFRESH'] = '1'
                result = subprocess.run([str(args.probe.resolve()), str(binary), str(labels), '--control-clock-only'],
                                        env=env, capture_output=True, text=True)
                checks = result.stdout.count('PASS: native MD2 control clock:')
                matches = re.findall(r'original MD2 PLAY: calls=(\d+).*drum_notes=(\d+)', result.stdout)
                if result.returncode or checks != 12 or len(matches) != 12:
                    raise SystemExit(f'phase={phase:02x} refresh={refresh}:\n{result.stdout}{result.stderr}')
                if refresh and 'PASS: original MD2 refreshed control clock:' not in result.stdout:
                    raise SystemExit(f'missing real refreshed control check: phase={phase:02x}\n{result.stdout}')
                calls += sum(int(m[0]) for m in matches)
                drums += sum(int(m[1]) for m in matches)
                cases += checks
    print(f'PASS: original MD2 control clock relocation: {cases} cases, {calls} calls, {drums} drum edges; '
          '256 code/header phases, raw/refresh, PAL/NTSC, bank 2/16 slots and normal/sample instruments')


if __name__ == '__main__':
    main()
