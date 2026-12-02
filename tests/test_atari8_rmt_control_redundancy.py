#!/usr/bin/env python3
"""Check that an audible envelope can outlast the sequencer cycle."""
import argparse
import subprocess
import tempfile
from pathlib import Path


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('probe',type=Path)
    a=p.parse_args()
    data=bytearray(a.fixture.read_bytes())
    if len(data)!=6+0x33 or data[6:10]!=b'RMT4':
        p.error('expected the mono player fixture')
    data.extend(bytes(4))
    data[4]=0x36
    data[6+4]=1
    data[6+5]=3
    # Play one note, then loop an empty pattern. The instrument's two-step
    # frequency envelope keeps running across three-tick sequencer cycles.
    data[6+0x2b:6+0x37]=bytes((0,255,255,255,255,255,255,255,0xfe,1,0x2f,0x40))
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-control-redundancy-') as tmp:
        module=Path(tmp)/'fixture.rmt'
        module.write_bytes(data)
        result=subprocess.run([str(a.probe.resolve()),str(module)],check=True,capture_output=True,text=True)
    expected='sequence loop=3, control intro=4, control loop=6, differing register ticks=6, first=0'
    if result.stdout.strip()!=expected:
        raise RuntimeError(f'unexpected cycle comparison: {result.stdout!r}')
    print('PASS: audible envelope requires more than one sequencer cycle')


if __name__=='__main__':
    main()
