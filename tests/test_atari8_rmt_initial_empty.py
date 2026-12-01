#!/usr/bin/env python3
"""Check the first wrapped countdown of an initially empty stereo channel."""
import random
import subprocess
import sys
import tempfile
from pathlib import Path

from probe_atari8_rmt_patterns import generated


def main():
    if len(sys.argv)!=2:
        raise SystemExit('usage: test_atari8_rmt_initial_empty.py REGISTER_DUMP')
    rng=random.Random(902103)
    for _ in range(105):
        data=generated(rng,8,True,8,True,True,True)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-initial-empty-') as tmp:
        module=Path(tmp)/'module.rmt'
        module.write_bytes(data)
        run=subprocess.run([str(Path(sys.argv[1]).resolve()),str(module),'300'],
                           check=True,capture_output=True,text=True)
    rows=[[int(value,16) for value in line.split()[1:]]
          for line in run.stdout.splitlines()]
    if len(rows)!=300 or rows[261][11]!=0xac or rows[261][17]!=0xff:
        raise RuntimeError('initial empty channel did not initialize instrument 0 at row 255')
    print('PASS: RMT initial empty channel applies muted instrument AUDCTL')


if __name__=='__main__':
    main()
