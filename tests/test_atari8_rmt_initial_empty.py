#!/usr/bin/env python3
"""Check the first wrapped countdown of an initially empty stereo channel."""
import random
import subprocess
import sys
import tempfile
from pathlib import Path

from probe_atari8_rmt_patterns import generated


def main():
    if len(sys.argv) not in (2,3):
        raise SystemExit('usage: test_atari8_rmt_initial_empty.py REGISTER_DUMP [STEREO_FIXTURE]')
    fixture=Path(sys.argv[2]) if len(sys.argv)==3 else Path(sys.argv[1]).resolve().parent/'stereo.rmt'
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

    # A two-step envelope that loops on its second step makes each later
    # retrigger observable in AUDF, including on the other POKEY.
    data=bytearray(fixture.read_bytes())
    data[10]=0; data[11]=1; data[6+0x2a]=255
    data[6+0x17]=16; data[6+0x14+5]=0x3b
    sequence=int.from_bytes(data[20:22],'little')-0x4000+6
    data[sequence:sequence+8]=bytes((0,255,255,255,255,255,255,255))
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-empty-repeat-') as tmp:
        module=Path(tmp)/'module.rmt'
        module.write_bytes(data)
        run=subprocess.run([str(Path(sys.argv[1]).resolve()),str(module),'768'],
                           check=True,capture_output=True,text=True)
    rows=[[int(value,16) for value in line.split()[1:]]
          for line in run.stdout.splitlines()]
    if len(rows)!=768 or any(rows[frame][2]!=60 or rows[frame][11]!=60
                            for frame in (255,511,767)):
        raise RuntimeError('initial empty channels did not retrigger on later wraps')
    print('PASS: RMT initial empty channels retrigger across three long patterns')


if __name__=='__main__':
    main()
