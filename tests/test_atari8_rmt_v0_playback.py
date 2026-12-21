#!/usr/bin/env python3
"""Check authored v0 modules against original-player register goldens."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
from rmt_v0_playback_fixture import fixture, command7_fixture


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('registers',type=Path)
    parser.add_argument('stream',type=Path)
    args=parser.parse_args()
    goldens=json.loads(Path(__file__).with_name('rmt_v0_playback_golden.json').read_text())
    with tempfile.TemporaryDirectory(prefix='sauti-v0-playback-') as name:
        temp=Path(name)
        for index,case in enumerate(goldens['cases']):
            data=(command7_fixture(case['stereo'],case['command7']) if 'command7' in case else
                  fixture(case['stereo'],case['multi'],case['control']))
            assert hashlib.sha256(data).hexdigest()==case['module_sha256']
            module=temp/f'{index}.rmt'; module.write_bytes(data)
            result=subprocess.run([str(args.registers.resolve()),str(module),'64','--logical','--start-line','0'],capture_output=True,text=True,check=True)
            rows=[' '.join(line.split()[1:]).upper() for line in result.stdout.splitlines()]
            expected=[row.upper() for row in case['rows']]
            if rows!=expected:
                raise SystemExit(f'FAIL: historical v0 register sequence, case {index}')
            # Both chips are exercised with a changing two-entry table.
            if case['multi'] and case['control']==192:
                subprocess.run([str(args.stream.resolve()),str(module)],check=True)
            if case.get('command7')==128:
                subprocess.run([str(args.stream.resolve()),str(module),'--silent'],check=True)
    print(f'PASS: {len(goldens["cases"])} historical v0 fixtures, {sum(len(c["rows"]) for c in goldens["cases"])} original-player register rows; mono/stereo stream controls and command 7 note semantics')


if __name__=='__main__':
    main()
