#!/usr/bin/env python3
"""Measure relative phase of two locally supplied mono RMT arrangements."""
import argparse
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_pcm_transition import wrap


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('control',type=Path)
    p.add_argument('variant',type=Path)
    p.add_argument('renderer',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapconv',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frame',type=int,required=True)
    p.add_argument('--audf',type=int,required=True)
    p.add_argument('--seconds',type=int,default=5)
    a=p.parse_args()
    if not 1<=a.seconds<=120 or not 0<=a.audf<=255 or not 0<=a.frame<a.seconds*50-4:
        p.error('invalid seconds, AUDF or measurement frame')
    frames=a.seconds*50
    results=[]
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-note-ab-') as tmp:
        for index,module in enumerate((a.control,a.variant)):
            raw=Path(tmp)/f'{index}.raw'; wav=Path(tmp)/f'{index}.wav'
            subprocess.run([str(a.renderer),str(module),str(raw),str(a.seconds)],check=True)
            subprocess.run([str(a.asapconv),'-o',str(wav),'-t',f'{a.seconds//60:02}:{a.seconds%60:02}',
                            '-R',str(RATE),str(module)],check=True)
            with wave.open(str(wav),'rb') as ref:
                if (ref.getnchannels(),ref.getsampwidth(),ref.getframerate(),ref.getnframes())!=(1,2,RATE,a.seconds*RATE):
                    raise ValueError('expected mono 48 kHz reference PCM')
                b=ref.readframes(ref.getnframes())
            x=raw.read_bytes()
            if len(x)!=len(b):
                raise ValueError('PCM lengths differ')
            trace=subprocess.run([str(a.dump),str(module),str(frames)],check=True,capture_output=True,text=True)
            rows=[[int(v,16) for v in line.split()[1:]] for line in trace.stdout.splitlines()]
            if len(rows)!=frames or rows!=read_reference(a.asapscan,module,frames):
                raise ValueError('reference register trace differs')
            for row in rows[a.frame:a.frame+4]:
                if len(row)!=9 or row[0]!=a.audf or row[1]&0xf0!=0xa0 or row[8] or any(v&15 for v in row[3:8:2]):
                    raise ValueError('expected isolated stable pure tone')
            results.append((struct.unpack(f'<{len(x)//2}h',x),struct.unpack(f'<{len(b)//2}h',b)))
    hz=1773447/(56*(a.audf+1))
    phase=[relative_tone_phase(results[0][i],results[1][i],a.frame*960+100,hz,count=2800) for i in range(2)]
    print(f'Sauti={phase[0]:+.2f}°, ASAP={phase[1]:+.2f}°, difference={wrap(phase[0]-phase[1]):+.2f}°')
    print(f'PASS: both {frames}-row register traces match ASAP')


if __name__=='__main__':
    main()
