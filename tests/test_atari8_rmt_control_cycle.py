#!/usr/bin/env python3
"""Check predicted RMT control cycles on reproducible effect combinations."""
import argparse
import random
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_polyphonic_effects import expand_tables, make_case, randomize_notes


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checker',type=Path)
    args=parser.parse_args()
    rng=random.Random(741205)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-control-cycle-') as tmp:
        module=Path(tmp)/'fixture.rmt'
        for case in range(120):
            tempo=bool(case&1)
            data=make_case(rng,False,not tempo,tempo,True)
            data=randomize_notes(data,rng,False,not tempo,tempo)
            module.write_bytes(expand_tables(data,rng))
            command=[str(args.checker.resolve()),str(module)]
            if case%3==0:
                command.append('--ntsc')
            if case%4==0:
                command.append('--tuning')
            if case==2:
                command.append('--reconfigure')
            result=subprocess.run(command,capture_output=True,text=True)
            if result.returncode:
                raise RuntimeError(f'control cycle case {case}: status {result.returncode}: {result.stderr}')
    print('PASS: 120 RMT control cycles and 122880 subsequent register rows')


if __name__=='__main__':
    main()
