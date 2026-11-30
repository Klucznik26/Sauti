#!/usr/bin/env python3
"""Compare RMT tone phase through mute and same-note retrigger events."""
import argparse
import subprocess
import tempfile
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_pcm_transition import fixture, render, wrap
from probe_atari8_rmt_driver_tuning import read_reference


def check_registers(module,directory,dump,asapscan,frequency,hold):
    path=directory/"registers.rmt"
    path.write_bytes(module)
    frames=38
    reference=read_reference(asapscan,path,frames)
    output=subprocess.run([str(dump),str(path),str(frames)],check=True,capture_output=True,text=True)
    actual=[[int(x,16) for x in line.split()[1:]] for line in output.stdout.splitlines()]
    if actual!=reference:
        raise ValueError("register trace differs from reference")
    if any(row[0]!=frequency for row in reference):
        raise ValueError("unexpected frequency in gate test")
    expected=[0xaf]*frames
    if hold:
        expected[25:25+hold]=[0xa0]*hold
    if [row[1] for row in reference]!=expected:
        raise ValueError("unexpected volume gate pattern")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("asapconv",type=Path)
    parser.add_argument("--dump",type=Path)
    parser.add_argument("--asapscan",type=Path)
    parser.add_argument("--timed-writes",action="store_true",help="use experimental Sauti write timing")
    args=parser.parse_args()
    if (args.dump is None)!=(args.asapscan is None):
        parser.error("--dump and --asapscan must be supplied together")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-pcm-gates-") as tmp:
        directory=Path(tmp)
        for frequency in (6,12,31,60,100):
            scenarios=[]
            for hold in (1,2,4,8):
                scenarios.append((f"mute {hold} frames",hold,fixture(frequency,frequency,hold,25),
                                  fixture(frequency,frequency,hold,25,mute=True)))
            # Same volume event versus a fresh note at track row 6 / frame 24.
            baseline=bytes((0xc0,3,0x3e,5,0xfd,3,0x3e,57))
            retrigger=bytes((0xc0,3,0x3e,5,0xc0,3,0x3e,57))
            scenarios.append(("note retrigger",0,fixture(frequency,frequency,1,1,track=baseline),
                              fixture(frequency,frequency,1,1,track=retrigger)))
            for label,hold,control,changed in scenarios:
                if args.dump:
                    check_registers(changed,directory,args.dump.resolve(),args.asapscan.resolve(),frequency,hold)
                base=render(control,args.renderer.resolve(),args.asapconv.resolve(),directory,"base",args.timed_writes)
                gated=render(changed,args.renderer.resolve(),args.asapconv.resolve(),directory,"gated",args.timed_writes)
                hz=1773447/(56*(frequency+1))
                values=[]
                for original,excursion in zip(base,gated):
                    before=relative_tone_phase(original,excursion,int(.2*RATE),hz)
                    after=relative_tone_phase(original,excursion,int(1.5*RATE),hz)
                    values.append(wrap(after-before))
                print(f"AUDF={frequency} {label}: Sauti={values[0]:+.2f}°, "
                      f"ASAP={values[1]:+.2f}°, difference={wrap(values[0]-values[1]):+.2f}°",flush=True)


if __name__=="__main__":
    main()
