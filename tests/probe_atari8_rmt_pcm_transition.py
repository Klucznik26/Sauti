#!/usr/bin/env python3
"""Compare RMT tone-excursion phase against an unchanged synthetic control."""
import argparse
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_driver_tuning import read_reference


def fixture(first, middle, hold, start, track=None, mute=False):
    # Hold the initial direct frequency for the requested frames, briefly change
    # it, then loop the initial frequency indefinitely. Each three-byte
    # envelope step is generated, not taken from a music file.
    steps=[first]*start+[middle]*hold+[first]
    instrument=bytearray(13)
    instrument[0]=instrument[1]=12
    instrument[2]=instrument[3]=13+3*(len(steps)-1)
    for index,value in enumerate(steps):
        volume=0 if mute and start<=index<start+hold else 0xff
        instrument.extend((volume,0x1a,first if mute else value))
    if track is None:
        track=bytes((0xc0,3,0x3e,63))
    track_offset=0x14+len(instrument)
    sequence_offset=track_offset+len(track)
    length=sequence_offset+8
    module=bytearray(length)
    module[:8]=b"RMT4"+bytes((64,4,1,1))
    for offset,address in ((8,0x4010),(10,0x4012),(12,0x4013),(14,0x4000+sequence_offset)):
        module[offset:offset+2]=struct.pack("<H",address)
    module[0x10:0x12]=struct.pack("<H",0x4014)
    module[0x12]=(0x4000+track_offset)&255
    module[0x13]=(0x4000+track_offset)>>8
    module[0x14:track_offset]=instrument
    module[track_offset:sequence_offset]=track
    module[sequence_offset:]=bytes((0,255,255,255,0xfe,0,sequence_offset&255,0x40))
    return b"\xff\xff"+struct.pack("<HH",0x4000,0x4000+length-1)+module


def renderer_command(renderer, source, raw, timed_writes=False, preroll=None, init_trace=False):
    command=[str(renderer),str(source),str(raw),"2"]
    if timed_writes:
        command.append("--timed-writes")
    if preroll is not None:
        command.append(f"--preroll={preroll}")
    if init_trace:
        command.append("--init-trace")
    return command


def render(module, renderer, asapconv, directory, label, timed_writes=False, preroll=None, init_trace=False):
    source=directory/(label+".rmt")
    raw=directory/(label+".raw")
    wav=directory/(label+".wav")
    source.write_bytes(module)
    subprocess.run(renderer_command(renderer,source,raw,timed_writes,preroll,init_trace),check=True,capture_output=True)
    subprocess.run([str(asapconv),"-o",str(wav),"-t","00:02","-R",str(RATE),str(source)],
                   check=True,capture_output=True)
    actual=raw.read_bytes()
    with wave.open(str(wav),"rb") as ref:
        if (ref.getnchannels(),ref.getsampwidth(),ref.getframerate(),ref.getnframes())!=(1,2,RATE,2*RATE):
            raise ValueError("unexpected reference WAV shape")
        reference=ref.readframes(2*RATE)
    if len(actual)!=4*RATE or len(reference)!=4*RATE:
        raise ValueError("unexpected PCM length")
    return (struct.unpack(f"<{2*RATE}h",actual),struct.unpack(f"<{2*RATE}h",reference))


def wrap(angle):
    return (angle+180)%360-180


def check_registers(module,directory,dump,asapscan,start,hold,first,middle,channel=0):
    path=directory/"trace.rmt"
    path.write_bytes(module)
    frames=start+hold+2
    reference=read_reference(asapscan,path,frames)
    output=subprocess.run([str(dump),str(path),str(frames)],check=True,capture_output=True,text=True)
    actual=[[int(x,16) for x in line.split()[1:]] for line in output.stdout.splitlines()]
    if actual!=reference:
        raise ValueError("register trace differs from reference")
    expected=[first]*start+[middle]*hold+[first]*2
    if not 0 <= channel < 4:
        raise ValueError("channel must be 0..3")
    if [row[channel*2] for row in reference]!=expected:
        raise ValueError("fixture did not produce intended frequency transition")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("renderer",type=Path)
    p.add_argument("asapconv",type=Path)
    p.add_argument("--start",type=int,default=25,help="initial video frames, 1..47")
    p.add_argument("--dump",type=Path,help="Sauti register dump executable")
    p.add_argument("--asapscan",type=Path,help="ASAP register dump executable")
    p.add_argument("--timed-writes",action="store_true",help="use experimental Sauti write timing")
    p.add_argument("--max-phase-error", type=float, help="fail if any absolute phase difference exceeds this many degrees")
    a=p.parse_args()
    if not 1<=a.start<=47:
        p.error("start must be 1..47")
    if (a.dump is None)!=(a.asapscan is None):
        p.error("--dump and --asapscan must be supplied together")
    if a.max_phase_error is not None and not 0 <= a.max_phase_error <= 180:
        p.error("--max-phase-error must be between 0 and 180 degrees")
    if a.max_phase_error is not None and a.dump is None:
        p.error("--max-phase-error requires --dump and --asapscan")
    failures = 0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-pcm-transition-") as tmp:
        directory=Path(tmp)
        for first in (6,12,31,60):
            for middle in (25,100):
                for hold in (1,2,4):
                    module=fixture(first,middle,hold,a.start)
                    if a.dump:
                        check_registers(module,directory,a.dump.resolve(),a.asapscan.resolve(),a.start,hold,first,middle)
                    baseline=render(fixture(first,first,hold,a.start),a.renderer.resolve(),a.asapconv.resolve(),directory,"base",a.timed_writes)
                    changed=render(module,a.renderer.resolve(),a.asapconv.resolve(),directory,"changed",a.timed_writes)
                    frequency=1773447/(56*(first+1))
                    deltas=[]
                    for original,excursion in zip(baseline,changed):
                        before=relative_tone_phase(original,excursion,int(0.002*RATE),frequency,count=480)
                        after=relative_tone_phase(original,excursion,int(1.50*RATE),frequency)
                        deltas.append(wrap(after-before))
                    error=wrap(deltas[0]-deltas[1])
                    print(f"start={a.start}, AUDF {first}->{middle}->{first}, hold={hold}: Sauti={deltas[0]:+.2f}°, "
                          f"ASAP={deltas[1]:+.2f}°, difference={error:+.2f}°",flush=True)
                    if a.max_phase_error is not None and abs(error)>a.max_phase_error:
                        failures+=1
    if failures:
        raise SystemExit(f"FAIL: {failures} phase differences exceeded {a.max_phase_error:g} degrees")
    if a.max_phase_error is not None:
        print(f"PASS: all phase differences within {a.max_phase_error:g} degrees")


if __name__=="__main__":
    main()
