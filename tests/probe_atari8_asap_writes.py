#!/usr/bin/env python3
"""Capture actual ASAP hardware-write dispatch, including indexed/RMW stores.

External pinned ASAP stays outside the repository. Timestamps are ASAP CPU
model cycles, not a proof of physical bus edges. Register dispatch includes
direct host calls as well as CPU stores; internal chip reset is not serialized.
A plain build must produce
identical PCM. INIT and playback have separate phases; absolute cycles retain
the INIT time. Generation may execute a complete video frame past the requested
PCM window. No alignment, correction or Sauti conformance score is applied.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import wave

ASAP_SHA256 = '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72'
STATE = '\nstatic FILE *audit_trace;\nstatic long long audit_base;\nstatic unsigned audit_call, audit_phase;\n'
PATCHES = (
    ('static int PokeyPair_Poke(PokeyPair *self, int addr, int data, int cycle)\n{',
     '''static int PokeyPair_Poke(PokeyPair *self, int addr, int data, int cycle)
{
 if (audit_trace)
  fprintf(audit_trace,"W\\t%u\\t%u\\t%lld\\t%04X\\t%02X\\n",
          audit_phase,audit_call,audit_base+cycle,addr,data);
'''),
    ('static void ASAP_Call6502Player(ASAP *self)\n{',
     '''static void ASAP_Call6502Player(ASAP *self)
{
 ++audit_call;
 if (audit_trace) fprintf(audit_trace,"P\\t%u\\t%u\\t%lld\\n",
                         audit_phase,audit_call,audit_base+self->cpu.cycle);
'''),
    ('\tself->cpu.cycle -= cycles;',
     '\taudit_base += cycles;\n\tself->cpu.cycle -= cycles;'),
)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def instrument(original, bridge, hooked):
    if hashlib.sha256(original).hexdigest() != ASAP_SHA256:
        raise ValueError('unreviewed ASAP generated source')
    source = original.decode()
    marker = '#include "asap.h"'
    if source.count(marker) != 1:
        raise ValueError('ambiguous ASAP header marker')
    source = source.replace(marker, marker + '\n' + STATE)
    if hooked:
        for marker, replacement in PATCHES:
            if source.count(marker) != 1:
                raise ValueError('ambiguous ASAP observation marker')
            source = source.replace(marker, replacement)
    return source + '\n' + bridge


def capture(source_dir, module, output, song=0, milliseconds=1000, cc='cc', converter=None):
    if not 0 <= song <= 255 or not 1 <= milliseconds <= 2000:
        raise ValueError('song must be 0..255 and milliseconds 1..2000')
    source_dir, module, output = (p.resolve() for p in (source_dir, module, output))
    original = (source_dir / 'asap.c').read_bytes()
    bridge_path = Path(__file__).with_name('asap_pokey_write_bridge.inc')
    bridge = bridge_path.read_text()
    inputs = [{'path': str(p), 'sha256': sha(p)} for p in
              (source_dir / 'asap.c', source_dir / 'asap.h', module,
               bridge_path.resolve(), Path(__file__).resolve())]
    generated = {name: instrument(original, bridge, name == 'hooked') for name in ('hooked', 'plain')}
    output.mkdir(parents=True, exist_ok=False)
    (output / 'tmp').mkdir()
    env = dict(os.environ, TMPDIR=str(output / 'tmp'))
    commands = []

    def run(command):
        proc = subprocess.run([str(x) for x in command], capture_output=True, env=env, timeout=120)
        commands.append({'command': [str(x) for x in command], 'exit': proc.returncode,
                         'stderr': proc.stderr.decode(errors='replace')})
        (output / 'commands.json').write_text(json.dumps(commands, indent=2) + '\n')
        if proc.returncode:
            raise RuntimeError(f'command failed: {command[0]} (see commands.json)')

    for name, source in generated.items():
        cfile, binary = output / (name + '.c'), output / name
        cfile.write_text(source)
        run([cc, '-O2', '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-I' + str(source_dir),
             cfile, '-lm', '-o', binary])
        run([binary, module, song, milliseconds, output / (name + '.raw'),
             output / 'trace.tsv' if name == 'hooked' else '-'])
    pcm = (output / 'hooked.raw').read_bytes()
    if pcm != (output / 'plain.raw').read_bytes():
        raise ValueError('observational hook changes PCM')
    channels, remainder = divmod(len(pcm), milliseconds * 48 * 2)
    if channels not in (1, 2) or remainder:
        raise ValueError('unexpected PCM shape')
    if converter is not None:
        duration = f'{milliseconds // 60000:02}:{milliseconds // 1000 % 60:02}.{milliseconds % 1000:03}'
        run([converter.resolve(), '-o', output / 'converter.wav', '-t', duration,
             '-R', '48000', '-s', song, module])
        with wave.open(str(output / 'converter.wav'), 'rb') as wav:
            shape = (wav.getframerate(), wav.getsampwidth(), wav.getnchannels(), wav.getnframes())
            if shape != (48000, 2, channels, milliseconds * 48) or wav.readframes(wav.getnframes()) != pcm:
                raise ValueError('hooked PCM differs from external asapconv')
    lines = [line.split('\t') for line in (output / 'trace.tsv').read_text().splitlines()]
    writes = [line for line in lines if line[0] == 'W']
    calls = [line for line in lines if line[0] == 'P']
    boundaries = [line for line in lines if line[0] == 'B']
    if len(boundaries) != 1 or len([line for line in lines if line[0] == 'E']) != 1:
        raise ValueError('incomplete trace')
    stamps = [int(line[3]) for line in lines if line[0] in ('W', 'P')]
    if stamps != sorted(stamps):
        raise ValueError('nonmonotonic trace')
    report = dict(schema_version=1, scope=__doc__, song=song, milliseconds=milliseconds,
                  sample_rate=48000, channels=channels, pcm_frames=milliseconds * 48,
                  hooked_plain_pcm_identical=True, converter_pcm_identical=True if converter is not None else None,
                  init_writes=sum(line[1] == '0' for line in writes),
                  playback_writes=sum(line[1] == '1' for line in writes), player_calls=len(calls),
                  playback_open_cycle=int(boundaries[0][1]),
                  player_scanlines=int(boundaries[0][3]),
                  trace_format={'W': 'phase call absolute_cycle address_hex value_hex',
                                'P': 'phase call absolute_cycle (scheduler dispatch; ID is last dispatched call, not causality for async SAP)',
                                'B': 'playback_open_cycle call player_scanlines',
                                'E': 'end_cycle call pcm_bytes', 'phase': '0 INIT, 1 playback'},
                  sources=inputs,
                  artifacts=[{'path': str(p), 'sha256': sha(p)} for p in sorted(output.iterdir()) if p.is_file()])
    for row in inputs:
        if sha(Path(row['path'])) != row['sha256']:
            raise ValueError('input changed during capture: ' + row['path'])
    (output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module', type=Path)
    parser.add_argument('--asap-source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='fresh artifact directory')
    parser.add_argument('--asapconv', type=Path)
    parser.add_argument('--song', type=int, default=0)
    parser.add_argument('--milliseconds', type=int, default=1000)
    parser.add_argument('--cc', default='cc')
    args = parser.parse_args()
    report = capture(args.asap_source, args.module, args.output, args.song,
                     args.milliseconds, args.cc, args.asapconv)
    print(f"Captured {report['init_writes']} INIT / {report['playback_writes']} playback writes, "
          f"{report['player_calls']} player calls; hooked/plain PCM identical")


if __name__ == '__main__':
    main()
