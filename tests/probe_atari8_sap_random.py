#!/usr/bin/env python3
"""Replay external ASAP RANDOM reads in a temporary SAP B diagnostic build."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from probe_atari8_asap_registers import alike, audible, header, sap_write_frames

CORE = Path('src/decoders/retro/atari8')
SHA = 'f9f4a15e8b4998205fa96d21cfcd5ae2e6d229b3928c663e28ad8e03d905b0cb'


def build(source, tmp):
    engine = (source / 'asap-asapscan.c').read_bytes()
    if hashlib.sha256(engine).hexdigest() != SHA:
        raise ValueError('unexpected asap-asapscan.c revision')
    read = 'return PokeyPair_Peek(&self->pokeys, addr, self->cpu.cycle);'
    hook = r'''{
            int value = PokeyPair_Peek(&self->pokeys, addr, self->cpu.cycle);
            if ((addr & 15) == 10) {
                fprintf(stderr, "R %04X %02X\n", addr, value);
                fflush(stderr);
            }
            return value;
        }'''
    if engine.count(read.encode()) != 1:
        raise ValueError('missing ASAP read site')
    (tmp / 'asap-asapscan.c').write_bytes(engine.replace(read.encode(), hook.encode()))
    (tmp / 'asapscan.c').write_bytes((source / 'asapscan.c').read_bytes())
    subprocess.run(['cc', '-O2', '-I', source, tmp / 'asapscan.c', source / 'asap-stdio.c',
                    '-lm', '-o', tmp / 'scan'], check=True)

    machine = (CORE / 'atari8_machine.c').read_text()
    site = 'if (atari8_core_read(&m->core, a, &value))\n        return value;'
    hook = r'''if (atari8_core_read(&m->core, a, &value)) {
        if (audit_playback && (a == 0xd20a || a == 0xd21a)) {
            unsigned address, replacement;
            int replay = scanf("%x %x", &address, &replacement);
            fprintf(stderr, "R %04X %02X %llu %d\n", a, value,
                    (unsigned long long)m->master_cycles, replay);
            if (replay == 2) {
                if (address != a || replacement > 255) exit(3);
                return (uint8_t)replacement;
            }
        }
        return value;
    }'''
    if machine.count(site) != 1:
        raise ValueError('missing Sauti read site')
    (tmp / 'machine.c').write_text('#include <stdio.h>\n#include <stdlib.h>\nint audit_playback;\n' + machine.replace(site, hook))
    # The SDK scheduler trial runs INIT and PLAYER on a throwaway machine.
    # Only the real machine may consume the external read sequence.
    trace = Path('tests/trace_atari8_sapb.c').read_text()
    start = 'Atari8Sapb s={0};'
    if trace.count(start) != 1:
        raise ValueError('missing SAP playback start')
    (tmp / 'trace.c').write_text(trace.replace(start, 'extern int audit_playback; audit_playback=1; ' + start))
    units = ['cpu', 'core', 'pokey', 'pcm', 'sapb', 'sapb_stream', 'sap_stream', 'sapr']
    subprocess.run(['cc', '-O2', '-std=c99', '-I', CORE, '-Itests', tmp / 'trace.c',
                    tmp / 'machine.c', *(CORE / f'atari8_{u}.c' for u in units),
                    '-lm', '-o', tmp / 'trace'], check=True)


def check(tmp, name, frames):
    song, period, calls = header(name)
    reference = []
    with tempfile.TemporaryFile(mode='w+') as log:
        with subprocess.Popen([tmp / 'scan', '-d', '-s', song, name], stdout=subprocess.PIPE,
                              stderr=log, text=True) as proc:
            for line in proc.stdout:
                match = re.match(r'\s*[\d.]+:(.*)', line)
                if match:
                    reference.append(alike(int(v, 16) for v in match[1].replace('|', ' ').split()))
                if len(reference) == frames:
                    break
            proc.kill()
        if len(reference) != frames:
            raise RuntimeError(f'{name}: short ASAP trace')
        log.seek(0)
        values = ''.join(line[2:] for line in log if line.startswith('R '))

    def run(data):
        result = subprocess.run([tmp / 'trace', name, song, 'format', '0',
                                 str(calls * frames + 1), '--video-frames'],
                                input=data or '', capture_output=True, text=True, check=True)
        if '# type=B ' not in result.stdout or 'mode=standard ' not in result.stdout:
            raise ValueError('expected SAP B with returning PLAYER')
        origin = int(re.search(r'origin=(\d+)', result.stdout).group(1))
        reads = [line.split() for line in result.stderr.splitlines() if line.startswith('R ')]
        reads = [r for r in reads if int(r[3]) <= origin + frames * period]
        if data is not None and any(r[4] != '2' for r in reads):
            raise RuntimeError(f'{name}: missing reference reads')
        states = sap_write_frames(result.stdout.splitlines(), period, frames)
        equal = sum(audible(a) == audible(b) for a, b in zip(states, reference))
        return equal, len(reads)

    native, count = run(None)
    replay, used = run(values)
    print(f'{name}: native={native}/{frames} reads={count} replay={replay}/{frames} supplied={used}', flush=True)
    return native, count, replay, used


def controls(tmp):
    # The first PLAYER invocation reads RANDOM. If the scheduler trial
    # consumes a byte, the register comparison is off by one from frame 1.
    def segment(start, code):
        return struct.pack('<HH', start, start + len(code) - 1) + code

    for random in (False, True):
        path = tmp / ('random.sap' if random else 'constant.sap')
        load = bytes.fromhex('ad 0a d2' if random else 'a9 2a')
        path.write_bytes(b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\n\xff\xff'
                         + segment(0x2000, bytes.fromhex('a9 03 8d 0f d2 a9 af 8d 01 d2 60'))
                         + segment(0x2100, load + bytes.fromhex('8d 00 d2 60')))
        native, count, replay, used = check(tmp, path, 50)
        if replay != 50 or count != used or used != (50 if random else 0):
            raise RuntimeError(f'{path}: wrong replay or read count')
        if not random and native != 50:
            raise RuntimeError('constant control mismatch')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('files', nargs='*', help='SAP B files; omit for synthetic controls only')
    parser.add_argument('--frames', type=int, default=500)
    args = parser.parse_args()
    if not 1 <= args.frames <= 5000:
        parser.error('expected 1..5000 frames')
    with tempfile.TemporaryDirectory() as work:
        build(args.source, Path(work))
        controls(Path(work))
        for filename in args.files:
            check(Path(work), filename, args.frames)
