#!/usr/bin/env python3
"""Compare a tone's phase after temporarily switching its POKEY clock."""
import argparse
import subprocess
import tempfile
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_pcm_transition import render, wrap
from probe_atari8_rmt_write_timing import CallTracker, direct_write
from test_atari8_rmt_audctl_phase import fixture


def switch_fixture(frequency, speed, changed, mask=0x40, base_mask=0):
    data=fixture(mask,changed)
    m=memoryview(data)[6:]
    m[5]=speed
    m[0x18+5]=base_mask | (mask if changed else 0)
    m[0x2b+5]=base_mask
    for base in (0x18,0x2b):
        for offset in (13,16):
            m[base+offset+2]=frequency
    # The same note uses normal, then changed, then normal clocking.
    # The control keeps the baseline AUDCTL throughout.
    m[0x3e:0x46]=bytes((0xd8,7,0xd8,3,0xd8,7,0x3e,61))
    m[0x4e:0x56]=bytes((0,255,255,255,255,255,255,255))
    return data


def check_registers(module,directory,dump,asapscan,speed,mask,base_mask=0):
    path=directory/'trace.rmt'
    path.write_bytes(module)
    frames=3*speed+2
    reference=read_reference(asapscan,path,frames)
    result=subprocess.run([str(dump),str(path),str(frames)],check=True,capture_output=True,text=True)
    actual=[[int(value,16) for value in line.split()[1:]] for line in result.stdout.splitlines()]
    expected=[base_mask]*speed+[base_mask|mask]*speed+[base_mask]*(speed+2)
    if actual!=reference or [row[8] for row in reference]!=expected:
        raise RuntimeError('register sequence differs from reference or intended clock switch')


def check_write_timing(module, directory, asapscan, frames=8):
    """Verify instruction-entry timing; this does not assert bus-write cycles."""
    path=directory/'timing.rmt'
    path.write_bytes(module)
    expected=[(0xd200+i, cycle) for i,cycle in enumerate((34,38,50,54,66,70,82,86,90))]
    proc=subprocess.Popen([str(asapscan),'-c',str(path)],stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,text=True)
    rows={frame: [] for frame in range(1,frames+1)}
    calls=CallTracker()
    frame=0
    previous=None
    reached=False
    try:
        for line in proc.stdout:
            fields=line.split(None,2)
            if len(fields)<2 or not fields[0].isdigit() or not fields[1].isdigit():
                continue
            scan=int(fields[0])
            if previous is not None and scan<previous:
                frame+=1
            previous=scan
            if frame>frames:
                reached=True
                break
            if frame:
                calls.observe(frame,line)
                write=direct_write(line)
                if write and 0xd200<=write[2]<=0xd208:
                    rows[frame].append((write[2],write[0]*114+write[1]))
    finally:
        proc.stdout.close()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()
        errors=proc.stderr.read()
        proc.stderr.close()
    if not reached or calls.interrupted or calls.completed!=frames:
        raise RuntimeError(f'incomplete or interrupted reference calls: {calls.completed}, {errors.strip()}')
    for frame,observed in rows.items():
        if observed!=expected:
            raise RuntimeError(f'frame {frame}: reference store instruction timing differs: {observed}')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('--dump',type=Path)
    parser.add_argument('--asapscan',type=Path)
    parser.add_argument('--timed-writes',action='store_true',help='use the experimental Sauti write schedule')
    parser.add_argument('--check-write-timing',action='store_true',help='verify ASAP instruction-entry timing for each fixture (requires --asapscan)')
    clocks=parser.add_mutually_exclusive_group()
    clocks.add_argument('--base-clock',action='store_true',help='switch between the two slow clocks')
    clocks.add_argument('--linked-clock',action='store_true',help='switch clock while channels 1 and 2 are linked')
    clocks.add_argument('--link-switch',action='store_true',help='temporarily link channels 1 and 2 using the slow clock')
    args=parser.parse_args()
    if args.check_write_timing and args.asapscan is None:
        parser.error('--check-write-timing requires --asapscan and --dump')
    if (args.dump is None)!=(args.asapscan is None):
        parser.error('--dump and --asapscan must be supplied together')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-clock-phase-') as tmp:
        directory=Path(tmp)
        mask=0x01 if args.base_clock else (0x10 if args.link_switch else 0x40)
        base_mask=0x10 if args.linked_clock else 0
        for frequency in (6,12,31,60):
            for speed in (1,2,3,4):
                control=switch_fixture(frequency,speed,False,mask,base_mask)
                changed=switch_fixture(frequency,speed,True,mask,base_mask)
                if args.check_write_timing:
                    check_write_timing(control,directory,args.asapscan.resolve())
                    check_write_timing(changed,directory,args.asapscan.resolve())
                if args.dump:
                    check_registers(changed,directory,args.dump.resolve(),args.asapscan.resolve(),speed,mask,base_mask)
                baseline=render(control,args.renderer.resolve(),args.asapconv.resolve(),directory,'base',args.timed_writes)
                switched=render(changed,args.renderer.resolve(),args.asapconv.resolve(),directory,'switch',args.timed_writes)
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
