#!/usr/bin/env python3
"""Compare a local mono RMT's mix and isolated POKEY voices against ASAP.

This diagnostic builds temporary renderers from the current source. It mutes
only the sampled DAC contribution, restoring AUDC before the POKEY advances,
so timers, filters and player state still run. ASAP's mute option supplies the
corresponding reference voices. Correlation is diagnostic, not a hardware or
perceptual-fidelity guarantee. External music and renderings remain local.
"""
import argparse
import math
import os
import shlex
import struct
import sys
import subprocess
import tempfile
import wave
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, correlation

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / 'src/decoders/retro/atari8'
SOURCES = ['atari8_rmt.c', 'atari8_rmt_voice.c', 'atari8_rmt_cycle.c',
           'atari8_rmt_stream.c', 'atari8_core.c', 'atari8_pokey.c', 'atari8_pcm.c']
ANCHOR = '        atari8_core_levels(&player->core,level);'
ISOLATE = '''        uint8_t saved_audc[4];
        for (unsigned voice=0;voice<4u;++voice) {
            saved_audc[voice]=player->core.pokey[0].audc[voice];
            if (voice!=DIAGNOSTIC_VOICE) player->core.pokey[0].audc[voice]&=0xf0u;
        }
        atari8_core_levels(&player->core,level);
        for (unsigned voice=0;voice<4u;++voice)
            player->core.pokey[0].audc[voice]=saved_audc[voice];'''


def envelope(samples):
    return [math.sqrt(sum(value*value for value in samples[i:i+4800])/4800)
            for i in range(0, len(samples), 4800)]


def read_raw(path, frames):
    data=path.read_bytes()
    if len(data)!=frames*2:
        raise ValueError(f'{path.name}: expected {frames*2} mono PCM bytes, got {len(data)}')
    return struct.unpack(f'<{frames}h',data)


def read_wav(path, frames):
    with wave.open(str(path),'rb') as wav:
        if (wav.getnchannels(),wav.getsampwidth(),wav.getframerate(),wav.getnframes())!=(1,2,RATE,frames):
            raise ValueError('reference must be mono 16-bit PCM at 48 kHz with the requested duration')
        return struct.unpack(f'<{frames}h',wav.readframes(frames))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module',type=Path)
    parser.add_argument('asapscan',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('registers',type=Path)
    parser.add_argument('--seconds',type=int,default=5)
    parser.add_argument('--timed-writes',action='store_true')
    parser.add_argument('--init-trace',action='store_true',help='use estimated initialization, diagnostic only')
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error('seconds must be 1..120')
    module=args.module.resolve()
    data=module.read_bytes()
    if len(data)<22 or data[:2]!=b'\xff\xff' or data[6:10]!=b'RMT4':
        parser.error('expected a mono RMT load segment')
    environment=os.environ.copy()
    environment.setdefault('ASAN_OPTIONS','detect_leaks=0')
    comparator=ROOT/'tests/compare_atari8_rmt_registers.py'
    register_frames=max(250,args.seconds*50)
    subprocess.run([sys.executable,str(comparator),str(module),str(args.asapscan.resolve()),
                    str(args.registers.resolve()),str(register_frames),'--start-line','0','--song','0',
                    '--logical','--strict'],check=True,env=environment,stdout=subprocess.DEVNULL)
    player=(SRC/'atari8_rmt_player.c').read_text()
    if player.count(ANCHOR)!=1:
        raise RuntimeError('player DAC sampling site changed; update this diagnostic')
    frames=args.seconds*RATE
    duration=f'{args.seconds//60:02}:{args.seconds%60:02}'
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-voices-') as name:
        tmp=Path(name)
        isolated=tmp/'isolated_player.c'
        isolated.write_text(player.replace(ANCHOR,ISOLATE,1))
        values=[]
        for voice in range(-1,4):
            renderer=tmp/f'render-{voice}'
            selected=SRC/'atari8_rmt_player.c' if voice<0 else isolated
            command=shlex.split(os.environ.get('CC','cc'))+[
                '-std=c99','-O2',f'-I{SRC}',str(ROOT/'tests/render_atari8_rmt_pcm.c'),str(selected)]
            if voice>=0:
                command.append(f'-DDIAGNOSTIC_VOICE={voice}')
            command.extend(str(SRC/source) for source in SOURCES)
            command.extend(['-lm','-o',str(renderer)])
            subprocess.run(command,check=True,env=environment)
            raw=tmp/f'sauti-{voice}.raw'; reference=tmp/f'asap-{voice}.wav'
            render=[str(renderer),str(module),str(raw),str(args.seconds)]
            if args.timed_writes: render.append('--timed-writes')
            if args.init_trace: render.append('--init-trace')
            subprocess.run(render,check=True,env=environment)
            convert=[str(args.asapconv.resolve()),'-o',str(reference),'-t',duration,'-R',str(RATE)]
            if voice>=0:
                convert.extend(['-m',','.join(str(ch+1) for ch in range(4) if ch!=voice)])
            convert.append(str(module))
            subprocess.run(convert,check=True,env=environment)
            actual=read_raw(raw,frames); expected=read_wav(reference,frames)
            values.append((actual,expected))
            print(f'{"mix" if voice<0 else f"voice {voice+1}"}: '
                  f'sample correlation={correlation(actual,expected)}; '
                  f'100ms envelope correlation={correlation(envelope(actual),envelope(expected))}',flush=True)
        for left in range(4):
            for right in range(left+1,4):
                sauti=correlation(values[left+1][0],values[right+1][0])
                asap=correlation(values[left+1][1],values[right+1][1])
                print(f'voices {left+1}/{right+1}: Sauti correlation={sauti}; ASAP correlation={asap}')
    print(f'PASS: {register_frames} register rows matched; PCM correlations are diagnostic')


if __name__=='__main__':
    main()
