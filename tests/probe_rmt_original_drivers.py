#!/usr/bin/env python3
"""Check seven exceptional RMT images against their original SAP players.

The pinned entry pairs are (absolute module address, sequence line) in SAP
song order. Never infer module boundaries by searching for magic bytes.
The music and the external player implementation stay outside the tree.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

from probe_atari8_rmt_driver_tuning import segments


def sha(data):
    return hashlib.sha256(data).hexdigest()


def images(module, sap, entries):
    marker, start, end = struct.unpack_from('<HHH', module)
    if marker != 65535 or end-start+7 != len(module):
        raise ValueError('invalid single XEX segment')
    matches = 0
    for address, offset, finish in segments(sap):
        data = sap[offset+4:finish]
        if address <= end and address+len(data) > start:
            if address != start or data != module[6:]:
                raise ValueError('different or overlapping module image')
            matches += 1
    if matches != 1:
        raise ValueError('expected one byte-identical loaded image')
    bases = sorted({base for base, _ in entries})
    if not bases or bases[0] != start or bases[-1] > end:
        raise ValueError('invalid member boundaries')
    result = {}
    for base, stop in zip(bases, bases[1:]+[end+1]):
        data = module[6+base-start:6+stop-start]
        if len(data) < 16 or data[:4] not in (b'RMT4', b'RMT8'):
            raise ValueError('invalid member header')
        result[base] = struct.pack('<HHH', marker, base, stop-1)+data
    return result


def durations(sap, count):
    header = sap.split(b'\xff\xff', 1)[0].splitlines()
    if b'TYPE B' not in header or b'NTSC' in header:
        raise ValueError('expected PAL type B')
    def field(key, default):
        values = [int(x[len(key):]) for x in header if x.startswith(key)]
        if len(values) > 1:
            raise ValueError('duplicate SAP field')
        return values[0] if values else default
    lines = field(b'FASTPLAY ', 312)
    times = []
    for line in header:
        if line.startswith(b'TIME '):
            m = re.fullmatch(rb'TIME (\d+):([0-5]\d)(?:\.(\d{1,3}))?(?: LOOP)?', line)
            if not m:
                raise ValueError('invalid TIME')
            times.append(int(m[1])*60000 + int(m[2])*1000 + int((m[3] or b'').ljust(3,b'0')))
    if len(times) != count or field(b'SONGS ', 1) != count or min(times) <= 0 or not 1 <= lines <= 32767:
        raise ValueError('incomplete SAP timing or song count')
    return lines, times


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('corpus','asma','registers','list_subsongs','stepper','output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--range-probe', type=Path, help='compare SDK range and song selection against isolated images')
    args = parser.parse_args()
    manifest = Path(__file__).with_name('rmt_original_drivers.json')
    comparator = manifest.with_name('compare_atari8_rmt_registers.py')
    records = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, case in json.loads(manifest.read_text()).items():
            path = args.asma/name
            sap = path.read_bytes()
            packed = args.corpus/name.replace('/','__').replace('.sap','.rmt')
            module = packed.read_bytes()
            if sha(sap) != case['sap_sha256'] or sha(module) != case['rmt_sha256']:
                raise ValueError('input hash differs: '+name)
            entries = case['entries']
            parts = images(module, sap, entries)
            lines, times = durations(sap, len(entries))
            for base, data in parts.items():
                target = Path(tmp)/f'{base}.rmt'
                target.write_bytes(data)
                out = subprocess.check_output([args.list_subsongs.resolve(), target, '--recover'], text=True)
                expected = sorted(line for address,line in entries if address == base)
                if list(map(int,out.split())) != [len(expected),*expected]:
                    raise ValueError('recovered entry set differs: '+name)
            for song, ((base,line),ms) in enumerate(zip(entries,times)):
                target = Path(tmp)/f'{base}.rmt'
                if args.range_probe:
                    order = [row for address,row in entries if address == base]
                    index = sum(address == base for address,_ in entries[:song])
                    bounds = f'{base:04X}-{base+len(parts[base])-7:04X}'
                    subprocess.run([args.range_probe.resolve(), packed, bounds, target, str(ms),
                                    ','.join(map(str,order)), str(index), str(line)],
                                   check=True, timeout=300)
                ticks = (ms*1773447 + 114000*lines-1)//(114000*lines)
                command = [sys.executable, comparator, target, args.stepper, args.registers,
                           str(ticks), '--stepper', args.stepper, '--skctl', '--strict',
                           '--reference-module', path, '--song', str(song), '--start-line',
                           str(line), '--examples', '1']
                run = subprocess.run(command, capture_output=True, text=True, timeout=120)
                records.append(dict(name=name, song=song, base=base, line=line, duration_ms=ms,
                                    scanlines=lines, ticks=ticks, member_sha256=sha(parts[base]),
                                    exit=run.returncode, result=run.stdout+run.stderr))
                print(name, song, line, ticks, run.returncode, flush=True)
    sources = (Path(__file__), manifest, comparator, manifest.with_name('probe_atari8_rmt_driver_tuning.py'))
    tools = {str(p):sha(p.read_bytes()) for p in (*sources,args.stepper,args.registers,args.list_subsongs)}
    if args.range_probe:
        tools[str(args.range_probe)] = sha(args.range_probe.read_bytes())
    report = dict(tools=tools, entries=records, ticks=sum(r['ticks'] for r in records))
    with args.output.open('x') as out:
        json.dump(report, out, indent=2)
    if not records or any(r['exit'] for r in records):
        raise SystemExit(1)
    print('PASS:',len(records),'original SAP entries,',report['ticks'],'PLAY snapshots including SKCTL')


if __name__ == '__main__':
    main()
