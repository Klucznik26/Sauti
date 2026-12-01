#!/usr/bin/env python3
"""Measure phase in stable pure-tone regions of a mono RMT module."""
import argparse
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_driver_tuning import read_reference


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module',type=Path)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('dump',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('asapscan',type=Path)
    parser.add_argument('--seconds',type=int,default=5)
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error('seconds must be 1..120')
    frames=args.seconds*50
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-note-phase-') as tmp:
        raw=Path(tmp)/'sauti.raw'; wav=Path(tmp)/'reference.wav'
        subprocess.run([str(args.renderer),str(args.module),str(raw),str(args.seconds)],check=True)
        subprocess.run([str(args.asapconv),'-o',str(wav),'-t',f'{args.seconds//60:02}:{args.seconds%60:02}',
                        '-R',str(RATE),str(args.module)],check=True)
        with wave.open(str(wav),'rb') as ref:
            if (ref.getnchannels(),ref.getsampwidth(),ref.getframerate(),ref.getnframes())!=(1,2,RATE,args.seconds*RATE):
                raise ValueError('expected mono 48 kHz reference PCM')
            b=ref.readframes(ref.getnframes())
        a=raw.read_bytes()
        if len(a)!=len(b):
            raise ValueError('PCM lengths differ')
        left=struct.unpack(f'<{len(a)//2}h',a)
        right=struct.unpack(f'<{len(b)//2}h',b)
        trace=subprocess.run([str(args.dump),str(args.module),str(frames)],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in line.split()[1:]] for line in trace.stdout.splitlines()]
        reference=read_reference(args.asapscan,args.module,frames)
        if len(actual)!=frames or actual!=reference or any(len(row)!=9 for row in actual):
            raise ValueError('mono register traces differ')
        count=0
        for i in range(1,frames-4):
            freq,control=actual[i][:2]
            # Require one audible, unlinked, pure first channel and four
            # stable frequency snapshots. Inter-frame writes may still vary.
            if actual[i][8] or not (control&15) or control&0xf0!=0xa0:
                continue
            if any(value&15 for value in actual[i][3:8:2]):
                continue
            if actual[i-1][0]==freq:
                continue
            if not all(row[0]==freq and row[1]&0xf0==0xa0 and not row[8] for row in actual[i:i+4]):
                continue
            hz=1773447/(56*(freq+1))
            phase=relative_tone_phase(left,right,i*960+100,hz,count=2800)
            print(f'frame={i} AUDF={freq} phase={phase:+.2f} degrees')
            count+=1
        if not count:
            raise ValueError('no stable pure-tone regions found')
        print(f'PASS: {count} stable-tone regions, {frames} matching register rows')


if __name__=='__main__':
    main()
