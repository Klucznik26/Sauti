#!/usr/bin/env python3
"""An AUDCTL change on a silent pair must not disturb another voice."""
import argparse
import subprocess
import tempfile
import wave
from pathlib import Path

from probe_atari8_rmt_polyphonic_effects import retrigger_fixture


def fixture(mask, changed, fast=0):
    data=bytearray(retrigger_fixture(1,switch=True))
    m=memoryview(data)[6:]
    m[3]=ord('4')
    m[0x18+5]=mask if changed else 0
    m[0x2b+5]=fast
    for base in (0x18,0x2b):
        for offset in (13,16):
            m[base+offset:base+offset+3]=bytes((0xff,0x1a,31))
    # Track 0 changes from a silent instrument with AUDCTL to one without;
    # track 1 sustains a tone on the independent channel pair.
    m[0x3e:0x46]=bytes((0x18,0,0x3e,1,0x18,4,0x3e,61))
    m[0x46:0x4e]=bytes((0xd8,7,0x3e,61,0xff,0,0,0))
    if fast:
        channels=(1,255,0,255) if fast==0x40 else (0,255,1,255)
    else:
        channels=(0,255,1,255) if mask in (0x40,0x10) else (1,255,0,255)
    m[0x4e:0x56]=bytes(channels+(255,255,255,255))
    return data


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('--asapconv',type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-audctl-phase-') as tmp:
        directory=Path(tmp)
        for mask,fast in ((0x40,0),(0x10,0),(0x20,0),(0x08,0),(0x01,0x40),(0x01,0x20)):
            local=[]; reference=[]
            for changed in (False,True):
                path=directory/f'{mask}-{fast}-{changed}.rmt'
                raw=path.with_suffix('.raw')
                path.write_bytes(fixture(mask,changed,fast))
                subprocess.run([str(args.renderer.resolve()),str(path),str(raw),'2'],check=True)
                local.append(raw.read_bytes())
                if args.asapconv:
                    wav=path.with_suffix('.wav')
                    subprocess.run([str(args.asapconv.resolve()),'-o',str(wav),'-t','00:02','-R','48000',str(path)],check=True)
                    with wave.open(str(wav),'rb') as audio:
                        if (audio.getnchannels(),audio.getsampwidth(),audio.getframerate())!=(1,2,48000):
                            raise RuntimeError('unexpected reference format')
                        reference.append(audio.readframes(audio.getnframes()))
            if local[0]!=local[1]:
                raise RuntimeError(f'AUDCTL {mask:02x} with fast {fast:02x} changed independent-channel PCM')
            if args.asapconv and reference[0]!=reference[1]:
                raise RuntimeError(f'ASAP changed independent-channel PCM for AUDCTL {mask:02x} with fast {fast:02x}')
    print('PASS: independent RMT voices preserve PCM across AUDCTL changes')


if __name__=='__main__':
    main()
