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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module",type=Path)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("asapconv",type=Path)
    parser.add_argument("--seconds",type=int,default=10)
    parser.add_argument("--tone-diagnostics",action="store_true",help="show raw zero crossings for isolated tones")
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error("seconds must be 1..120")
    frames=args.seconds*RATE
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-pcm-") as tmp:
        raw=Path(tmp)/"sauti.raw"; wav=Path(tmp)/"reference.wav"
        subprocess.run([str(args.renderer.resolve()),str(args.module.resolve()),str(raw),str(args.seconds)],check=True)
        subprocess.run([str(args.asapconv.resolve()),"-o",str(wav),"-t",
                        f"{args.seconds//60:02}:{args.seconds%60:02}","-R",str(RATE),
                        str(args.module.resolve())],check=True)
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
            rms_a=math.sqrt(sum(x*x for x in a)/frames)
            rms_b=math.sqrt(sum(x*x for x in b)/frames)
            envelope_a=[math.sqrt(sum(x*x for x in a[i:i+4800])/4800) for i in range(0,frames,4800)]
            envelope_b=[math.sqrt(sum(x*x for x in b[i:i+4800])/4800) for i in range(0,frames,4800)]
            per_second=[correlation(a[i:i+RATE],b[i:i+RATE]) for i in range(0,frames,RATE)]
            print(f"channel {ch}: RMS Sauti={rms_a:.2f} ASAP={rms_b:.2f}; "
                  f"sample correlation={correlation(a,b)}; 100ms envelope correlation={correlation(envelope_a,envelope_b)}")
            print(f"  one-second sample correlations: {per_second}")
            if args.tone_diagnostics:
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
