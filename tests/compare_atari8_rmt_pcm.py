#!/usr/bin/env python3
"""Compare Sauti RMT PCM with locally supplied ASAP, without storing music."""
import argparse
import math
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

RATE = 48000


def asap_fixed_point_clock(rate, ntsc=False):
    """Return ASAP's fixed-point factor and its effective sample timebase.

    This describes the local ASAP implementation, not a POKEY clock or a
    guarantee about every version of another renderer.
    """
    if rate<=0:
        raise ValueError("sample rate must be positive")
    nominal=1789772 if ntsc else 1773447
    factor=((rate<<13)+(nominal>>6))//(nominal>>5)
    if not factor:
        raise ValueError("sample rate is too low for the reference timebase")
    return factor, rate*(1<<18)/factor


def correlation(left, right):
    mean_l = sum(left)/len(left)
    mean_r = sum(right)/len(right)
    cross = sum((a-mean_l)*(b-mean_r) for a,b in zip(left,right))
    power_l = sum((a-mean_l)**2 for a in left)
    power_r = sum((b-mean_r)**2 for b in right)
    return cross/math.sqrt(power_l*power_r) if power_l and power_r else None


def crossing_rate(samples):
    """Positive-going zero crossings per second; useful for isolated tones only."""
    count=sum(a<0<=b for a,b in zip(samples,samples[1:]))
    return count*RATE/(len(samples)-1) if len(samples)>1 else None


def best_lag(left,right,start,count=4800,limit=128):
    """Compare a short fixed window, using reference index = Sauti index + lag.

    A periodic signal has multiple equally valid lags; this is not an
    absolute playback-latency measurement. Subsampling keeps this bounded.
    """
    if start<limit or start+count+limit>min(len(left),len(right)):
        raise ValueError("lag window outside PCM")
    fixed=left[start:start+count:4]
    best=None
    for lag in range(-limit,limit+1):
        value=correlation(fixed,right[start+lag:start+lag+count:4])
        if value is not None and (best is None or value>best[1]):
            best=(lag,value)
    return best


def relative_tone_phase(left,right,start,frequency,count=4800):
    """Reference minus Sauti phase in degrees at an assumed tone frequency."""
    def phase(samples):
        window=samples[start:start+count]
        mean=sum(window)/len(window)
        real=imag=0.0
        for i,value in enumerate(window):
            angle=2*math.pi*frequency*i/RATE
            real+=(value-mean)*math.cos(angle)
            imag-=(value-mean)*math.sin(angle)
        return math.atan2(imag,real)
    return (math.degrees(phase(right)-phase(left))+180)%360-180


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module",type=Path)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("asapconv",type=Path)
    parser.add_argument("--seconds",type=int,default=10)
    parser.add_argument("--tone-diagnostics",action="store_true",help="show raw zero crossings for isolated tones")
    parser.add_argument("--tone-divisor",type=int,help="AUDF for pure PAL tone phase diagnostic")
    parser.add_argument("--diagnostic-clock",type=int,help="experimental renderer timebase in Hz")
    parser.add_argument("--diagnostic-delay",type=int,default=0,help="delay Sauti PCM by this many samples (diagnostic)")
    parser.add_argument("--diagnostic-invert",action="store_true",help="invert Sauti PCM polarity (diagnostic)")
    parser.add_argument("--reference-clock-diagnostic",action="store_true",help="show the local ASAP fixed-point PAL timebase")
    parser.add_argument("--timed-writes",action="store_true",help="use experimental Sauti register-write schedule")
    parser.add_argument("--command7-audctl",action="store_true",help="use the alternate command-7 interpretation")
    parser.add_argument("--reference",type=Path,help="separate local reference SAP")
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error("seconds must be 1..120")
    if args.tone_divisor is not None and not 0<=args.tone_divisor<=255:
        parser.error("tone divisor must be 0..255")
    if not 0<=args.diagnostic_delay<=4800:
        parser.error("diagnostic delay must be 0..4800 samples")
    frames=args.seconds*RATE
    if args.reference_clock_diagnostic:
        factor,clock=asap_fixed_point_clock(RATE)
        print(f"ASAP fixed-point PAL sample factor={factor}; effective clock={clock:.6f} Hz "
              f"(nominal 1773447 Hz, difference {clock-1773447:+.6f} Hz)")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-pcm-") as tmp:
        raw=Path(tmp)/"sauti.raw"; wav=Path(tmp)/"reference.wav"
        cmd=[str(args.renderer.resolve()),str(args.module.resolve()),str(raw),str(args.seconds)]
        if args.diagnostic_clock is not None:
            cmd.append(str(args.diagnostic_clock))
        if args.timed_writes:
            cmd.append("--timed-writes")
        if args.command7_audctl:
            cmd.append("--command7-audctl")
        subprocess.run(cmd,check=True)
        subprocess.run([str(args.asapconv.resolve()),"-o",str(wav),"-t",
                        f"{args.seconds//60:02}:{args.seconds%60:02}","-R",str(RATE),
                        str((args.reference or args.module).resolve())],check=True)
        with wave.open(str(wav),"rb") as ref:
            channels=ref.getnchannels()
            if channels not in (1,2) or ref.getsampwidth()!=2 or ref.getframerate()!=RATE or ref.getnframes()!=frames:
                raise ValueError("unexpected reference WAV shape")
            reference=ref.readframes(frames)
        actual=raw.read_bytes()
        if len(reference)!=frames*channels*2 or len(actual)!=len(reference):
            raise ValueError("unexpected PCM byte count")
        left=struct.unpack(f"<{frames*channels}h",actual)
        right=struct.unpack(f"<{frames*channels}h",reference)
        for ch in range(channels):
            a=left[ch::channels]; b=right[ch::channels]
            if args.diagnostic_delay:
                a=(0,)*args.diagnostic_delay+a[:-args.diagnostic_delay]
            if args.diagnostic_invert:
                a=tuple(-x for x in a)
            rms_a=math.sqrt(sum(x*x for x in a)/frames)
            rms_b=math.sqrt(sum(x*x for x in b)/frames)
            envelope_a=[math.sqrt(sum(x*x for x in a[i:i+4800])/4800) for i in range(0,frames,4800)]
            envelope_b=[math.sqrt(sum(x*x for x in b[i:i+4800])/4800) for i in range(0,frames,4800)]
            per_second=[correlation(a[i:i+RATE],b[i:i+RATE]) for i in range(0,frames,RATE)]
            print(f"channel {ch}: RMS Sauti={rms_a:.2f} ASAP={rms_b:.2f}; "
                  f"sample correlation={correlation(a,b)}; 100ms envelope correlation={correlation(envelope_a,envelope_b)}")
            print(f"  one-second sample correlations: {per_second}")
            if args.tone_diagnostics:
                offsets=[int((second+0.25)*RATE) for second in range(args.seconds)]
                print("  best sample lag and correlation per 100ms window "
                      "(periodic ambiguity): " + str([best_lag(a,b,start) for start in offsets]))
                if args.tone_divisor is not None:
                    frequency=1773447/(56*(args.tone_divisor+1))
                    phases=[relative_tone_phase(a,b,start,frequency) for start in offsets]
                    print("  reference minus Sauti phase per window, degrees: " + str([
                        round(value,2) for value in phases]))
                    if len(phases)>1:
                        steps=[(y-x+180)%360-180 for x,y in zip(phases,phases[1:])]
                        difference=sum(steps)/len(steps)/360
                        clock_difference=difference*56*(args.tone_divisor+1)
                        print(f"  inferred frequency difference={difference:+.6f} Hz; "
                              f"equivalent clock difference={clock_difference:+.2f} Hz "
                              "(assumes stationary pure tone)")
                print(f"  positive crossings/sec (raw, not a general pitch estimate): "
                      f"Sauti={crossing_rate(a):.3f} ASAP={crossing_rate(b):.3f}")
                print("  one-second positive crossings/sec: " + str([
                    (round(crossing_rate(a[i:i+RATE]),3),round(crossing_rate(b[i:i+RATE]),3))
                    for i in range(0,frames,RATE)]))
                print("  first 100ms, positive crossings per 10ms: " + str([
                    (round(crossing_rate(a[i:i+480])/100),round(crossing_rate(b[i:i+480])/100))
                    for i in range(0,4800,480)]))
                print("  first 10ms, positive crossings per 1ms: " + str([
                    (round(crossing_rate(a[i:i+48])/1000),round(crossing_rate(b[i:i+48])/1000))
                    for i in range(0,480,48)]))


if __name__=="__main__":
    main()
