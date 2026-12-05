#!/usr/bin/env python3
"""Compare a simple four-track RMT module with channels isolated in turn."""
import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module',type=Path)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('--seconds',type=int,default=5)
    parser.add_argument('--diagnostic-clock',type=int,help='experimental renderer timebase in Hz')
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error('seconds must be 1..120')
    data=args.module.read_bytes()
    if len(data)<22 or data[:2]!=b'\xff\xff' or data[6:10]!=b'RMT4':
        parser.error('expected a mono RMT load segment')
    start,end=struct.unpack_from('<HH',data,2)
    sequence=struct.unpack_from('<H',data,20)[0]
    offset=6+sequence-start
    if end<start or len(data)<6+end-start+1 or sequence<start or offset+8>6+end-start+1:
        parser.error('invalid sequence')
    if 0xfe in data[offset:offset+4] or data[offset+4]!=0xfe or struct.unpack_from('<H',data,offset+6)[0]!=sequence:
        parser.error('expected one ordinary pattern followed by a jump to itself')
    comparator=Path(__file__).with_name('compare_atari8_rmt_pcm.py')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-isolate-') as tmp:
        module=Path(tmp)/'isolated.rmt'
        for ch in range(4):
            isolated=bytearray(data)
            for i in range(4):
                if i!=ch:
                    isolated[offset+i]=0xff
            module.write_bytes(isolated)
            command=[sys.executable,str(comparator),str(module),str(args.renderer),str(args.asapconv),
                     '--seconds',str(args.seconds)]
            if args.diagnostic_clock is not None:
                command.extend(('--diagnostic-clock',str(args.diagnostic_clock)))
            run=subprocess.run(command,capture_output=True,text=True)
            if run.returncode:
                raise RuntimeError(f'channel {ch}: {run.stderr.strip()}')
            print(f'POKEY channel {ch+1}:')
            for line in run.stdout.splitlines():
                if line.startswith(('channel ', '  one-second sample correlations:')):
                    print(f'  {line}')
    print('PASS: compared isolated channels; phase and mixing can still differ')


if __name__=='__main__':
    main()
