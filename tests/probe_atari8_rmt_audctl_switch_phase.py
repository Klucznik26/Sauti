#!/usr/bin/env python3
"""Compare a tone's phase after temporarily switching its POKEY clock."""
import argparse
import subprocess
import tempfile
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_pcm_transition import render, wrap
from test_atari8_rmt_audctl_phase import fixture


def switch_fixture(frequency, speed, changed, mask=0x40):
    data=fixture(mask,changed)
    m=memoryview(data)[6:]
    m[5]=speed
    for base in (0x18,0x2b):
        for offset in (13,16):
            m[base+offset+2]=frequency
    # The same note uses normal, then fast, then normal clocking. The
    # control fixture uses the same instruments with AUDCTL always zero.
    m[0x3e:0x46]=bytes((0xd8,7,0xd8,3,0xd8,7,0x3e,61))
    m[0x4e:0x56]=bytes((0,255,255,255,255,255,255,255))
    return data


def check_registers(module,directory,dump,asapscan,speed,mask):
    path=directory/'trace.rmt'
    path.write_bytes(module)
    frames=3*speed+2
    reference=read_reference(asapscan,path,frames)
    result=subprocess.run([str(dump),str(path),str(frames)],check=True,capture_output=True,text=True)
    actual=[[int(value,16) for value in line.split()[1:]] for line in result.stdout.splitlines()]
    expected=[0]*speed+[mask]*speed+[0]*(speed+2)
    if actual!=reference or [row[8] for row in reference]!=expected:
        raise RuntimeError('register sequence differs from reference or intended clock switch')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('--dump',type=Path)
    parser.add_argument('--asapscan',type=Path)
    parser.add_argument('--base-clock',action='store_true',help='switch between the two slow clocks')
    args=parser.parse_args()
    if (args.dump is None)!=(args.asapscan is None):
        parser.error('--dump and --asapscan must be supplied together')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-clock-phase-') as tmp:
        directory=Path(tmp)
        mask=0x01 if args.base_clock else 0x40
        for frequency in (6,12,31,60):
            for speed in (1,2,3,4):
                control=switch_fixture(frequency,speed,False,mask)
                changed=switch_fixture(frequency,speed,True,mask)
                if args.dump:
                    check_registers(changed,directory,args.dump.resolve(),args.asapscan.resolve(),speed,mask)
                baseline=render(control,args.renderer.resolve(),args.asapconv.resolve(),directory,'base')
                switched=render(changed,args.renderer.resolve(),args.asapconv.resolve(),directory,'switch')
                hz=1773447/(56*(frequency+1))
                phase=[]
                for original,variation in zip(baseline,switched):
                    before=relative_tone_phase(original,variation,int(.005*RATE),hz,count=240)
                    after=relative_tone_phase(original,variation,int(1.5*RATE),hz)
                    phase.append(wrap(after-before))
                print(f'AUDF={frequency} speed={speed}: Sauti={phase[0]:+.2f}°, '
                      f'ASAP={phase[1]:+.2f}°, difference={wrap(phase[0]-phase[1]):+.2f}°',flush=True)


if __name__=='__main__':
    main()
