#!/usr/bin/env python3
"""Independent-band BSAC PNS versus external ISO with explicit 32-bit RNG.
Long windows use mp4AudVm; grouped short windows use mp4AudVm_Rewrite.
Both oracles preserve their own normalization, with explicit 32-bit RNG wrap.
"""
import argparse
import array
import itertools
import math
from pathlib import Path
import subprocess
import os
import struct
import tempfile
ROOT = Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference',type=Path,default=ROOT/'build/bsac-reference/bsac_pns_ref')
    p.add_argument('--native',type=Path,default=ROOT/'build/bsac_pns_cases')
    p.add_argument('--short-reference',type=Path,default=ROOT/'build/bsac-reference/bsac_pns_short_ref')
    p.add_argument('--short-native',type=Path,default=ROOT/'build/bsac_pns_short_cases')
    p.add_argument('--pcm-reference',type=Path,default=ROOT/'build/bsac-reference/bsac_ref')
    p.add_argument('--pcm-native',type=Path,default=ROOT/'build/bsac_pcm')
    args=p.parse_args()
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-pns-') as tmp:
        work=Path(tmp);cases=work/'cases.txt';count=0
        with cases.open('w') as f:
            for r,block,ch,pattern,seed in itertools.product(range(12),(1024,960),(1,2),range(3),(0,1,4294967295)):
                f.write(f'{r} {block} {ch} 30 {pattern} 3 {seed}\n');count+=1
        expected,actual=work/'reference.f64',work/'native.f64'
        subprocess.run([str(args.reference.resolve()),str(cases),str(expected)],check=True,timeout=60)
        subprocess.run([str(args.native.resolve()),str(cases),str(actual)],check=True,timeout=60)
        x=array.array('d');x.frombytes(expected.read_bytes());y=array.array('d');y.frombytes(actual.read_bytes())
        if len(x)!=len(y) or not x or not all(math.isfinite(v) for v in x) or not all(math.isfinite(v) for v in y):
            raise AssertionError('invalid PNS output')
        error=sum((a-b)**2 for a,b in zip(x,y));energy=sum(a*a for a in x)
        if not energy or error/energy>1e-14:
            raise AssertionError('PNS differs from explicit 32-bit ISO reference')
        snr=10*math.log10(energy/error) if error else math.inf
        print(f'PASS BSAC independent PNS: {count} cases, {len(x)} spectral samples, {snr:.2f} dB vs ISO (32-bit RNG)')
        short_cases=work/'short-cases.txt';short_count=0
        with short_cases.open('w') as f:
            for r,group,ch,pattern,seed in itertools.product(range(12),(0,85,127),(1,2),range(3),(0,1,4294967295)):
                f.write(f'{r} {group} {ch} 8 {pattern} 3 {seed}\n');short_count+=1
        subprocess.run([str(args.short_reference.resolve()),str(short_cases),str(expected)],check=True,timeout=60)
        subprocess.run([str(args.short_native.resolve()),str(short_cases),str(actual)],check=True,timeout=60)
        x=array.array('d');x.frombytes(expected.read_bytes());y=array.array('d');y.frombytes(actual.read_bytes())
        if len(x)!=len(y) or not x or not all(math.isfinite(v) for v in x) or not all(math.isfinite(v) for v in y):
            raise AssertionError('invalid short-window PNS output')
        error=sum((a-b)**2 for a,b in zip(x,y));energy=sum(a*a for a in x)
        if not energy or error/energy>1e-14:raise AssertionError('short-window PNS differs from ISO Rewrite')
        snr=10*math.log10(energy/error) if error else math.inf
        print(f'PASS BSAC short PNS: {short_count} cases, {len(x)} spectral samples, {snr:.2f} dB vs ISO Rewrite (32-bit RNG)',flush=True)
        pcm_samples=0
        for index,block,ch in itertools.product((3,4),(1024,960),(1,2)):
            rate=48000 if index==3 else 44100
            bits=[]
            def put(n,value):
                bits.extend((value>>i)&1 for i in range(n-1,-1,-1))
            put(11,64);put(4,0);put(1,0);put(6,0);put(2,0)
            for _ in range(ch):put(8,100)
            put(5,31)
            for _ in range(ch):
                put(5,0);put(3,0);put(3,0);put(4,0)
            put(1,0);put(2,0);put(1,0);put(6,1);put(1,1);put(6,0)
            if ch==2:put(2,0)
            for _ in range(ch):put(1,0);put(1,0)
            au=bytearray(64)
            for i,b in enumerate(bits):au[i//8]|=b<<(7-i%8)
            asc=(22<<11)|(index<<7)|(ch<<3)|((block==960)<<2)
            (work/'in.asc').write_bytes(asc.to_bytes(2,'big')+b'\0')
            (work/'in.aus').write_bytes((struct.pack('>I',64)+au)*16)
            subprocess.run([str(args.pcm_reference.resolve()),str(work/'in.aus'),str(rate),str(ch),str(block),'0',str(work/'spec'),str(work/'pcm')],check=True,capture_output=True,timeout=60)
            subprocess.run([str(args.pcm_native.resolve()),str(work/'in.asc'),str(work/'in.aus'),str(work/'pcm.f32')],env=dict(os.environ,BSAC_VERIFY_HISTORY='1',BSAC_TARGET='0'),check=True,timeout=60)
            expected=array.array('d');expected.frombytes((work/'pcm').read_bytes())
            actual=array.array('f');actual.frombytes((work/'pcm.f32').read_bytes())
            if len(expected)!=16*ch*block or len(actual)!=len(expected) or not all(math.isfinite(v) for v in actual):
                raise AssertionError('PNS PCM length or finite values')
            reference=[expected[(frame*ch+channel)*block+i]/32768.0 for frame in range(16) for i in range(block) for channel in range(ch)]
            energy=sum(v*v for v in reference);error=sum((a-b)**2 for a,b in zip(reference,actual))
            if not energy or error/energy>1e-12:raise AssertionError('end-to-end PNS PCM mismatch')
            pcm_snr=10*math.log10(energy/error) if error else math.inf
            pcm_samples+=len(actual)
            print(f'PASS coded PNS PCM: {rate} Hz, {block} samples, {ch} channels, {pcm_snr:.2f} dB vs ISO',flush=True)
        print(f'PASS end-to-end PNS PCM: {pcm_samples} samples, real arithmetic payload, state-copy checks')
if __name__=='__main__':main()
