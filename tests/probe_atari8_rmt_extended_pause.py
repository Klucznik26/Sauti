#!/usr/bin/env python3
"""Compare a 256-row RMT pattern and maximum extended pause with ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=1100)
    p.add_argument('--empty-track',action='store_true',help='retain empty channels to diagnose reference-driver underflow')
    a=p.parse_args()
    if not 1<=a.frames<=15000:
        p.error('frames must be 1..15000')
    data=bytearray(a.fixture.read_bytes())
    if len(data)!=6+0x33 or data[6:10]!=b'RMT4':
        p.error('expected mono RMT player fixture')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-extended-pause-') as tmp:
        path=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'reference.sap'
        path.write_bytes(data)
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap_path),str(path)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError('reference SAP must contain one module segment')
        start,end=matches[0]
        data[10]=0       # 256 rows in a pattern
        data[6+0x2a]=255 # note followed by a 255-row pause
        if not a.empty_track:
            data[6+0x2b:6+0x2f]=bytes(4) # avoid reference empty-track underflow
        path.write_bytes(data)
        header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',sap[:start])
        if n!=1:
            raise RuntimeError('unexpected SAP TIME header')
        sap_path.write_bytes(header+data[2:]+sap[end:])
        ref=read_reference(a.asapscan.resolve(),sap_path,a.frames)
        run=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames)],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
        if len(actual)!=a.frames:
            raise RuntimeError('incorrect trace length')
        for frame,(left,right) in enumerate(zip(actual,ref)):
            if left!=right:
                raise RuntimeError(f'frame={frame}: Sauti={left} ASAP={right}')
    print(f'PASS: 256-row pattern, {a.frames} register rows')


if __name__=='__main__':
    main()
