#!/usr/bin/env python3
"""Compare v2 RMX1 windows against ASAP on equivalent v1 audio and C012294.

The reference never parses RMX1. Clock, line and expected duration are fixed
by the authored cases. FASTPLAY uses a temporary three-entry SAP driver.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_atari8_rmt_instrument_matrix import module_segment, PINS
from probe_rmt_dispatch import build_reference, check, sha
from probe_rmt_sap_pcm_sdk import convert, scores

EXPORT = r'''
#include "rmt_v2_song_fixture.h"
int main(void) {
    for (unsigned mode=0;mode<8;mode++) {
        unsigned channels=mode&1?8:4;
        uint8_t bytes[512];
        size_t n=mode&4 ? rmt_v2_needs_map_fixture(bytes,channels,mode&2)
                        : rmt_v2_song_fixture(bytes,channels,1,mode&2);
        char name[]="0.rmt";
        name[0]+=(char)mode;
        FILE *f=fopen(name,"wb");
        if (!n || !f || fwrite(bytes,1,n,f)!=n || fclose(f)) return 1;
    }
    return 0;
}
'''


def with_fastplay(data, speed, rate):
    """Add a field before the RMX1 terminator, relocating display and RUNAD."""
    if not rate:
        return data
    module = bytearray(data)
    module[12] = speed
    # Alternate envelope volumes so even a one-line timing error is audible.
    module[6+0x28] = 0x68
    for i, note in enumerate((42, 49, 56)):
        module[6+0x2b+4*i] = 0xc0+note
    return add_fields(module, f'FASTPLAY {rate}'.encode('ascii')+b'\x9b')


def add_fields(data, field):
    module = bytearray(data)
    first, last = struct.unpack_from('<HH', module, 2)
    meta = last-first+7
    end, = struct.unpack_from('<H', module, meta+2)
    if module[-8:-6] != b'\0\x60' or module[-2:] != struct.pack('<H', end):
        raise ValueError('unexpected RMX1 layout')
    module[-8:-8] = field
    for offset in (meta+2, -2):
        struct.pack_into('<H', module, offset, end+len(field))
    return module


def sap_templates(root, asap, bridge):
    # Export an ordinary three-entry fixture once per layout. The pinned
    # driver and its three entry points are reused, without raw discovery.
    if any(sha(asap/name) != digest for name, digest in PINS.items()):
        raise ValueError('unexpected ASAP version')
    code = (asap/'asap.c').read_bytes()+b'\n'+bridge.read_bytes()
    subprocess.run(['cc','-O2','-std=c99','-D_POSIX_C_SOURCE=200809L','-I'+str(asap),
                    '-x','c','-','-lm','-o',root/'writer'], input=code, check=True)
    templates = {}
    for mode in (0, 1):
        data = (root/f'{mode}.rmt').read_bytes()
        first, last = struct.unpack_from('<HH', data, 2)
        source, sap = root/'seed.rmt', root/'seed.sap'
        source.write_bytes(data[:13]+b'\1'+data[14:last-first+7])
        subprocess.run([root/'writer','--export',source,sap], check=True)
        blob = sap.read_bytes()
        start, end = module_segment(blob)
        if blob[start:end] != source.read_bytes()[2:]:
            raise ValueError('unexpected SAP export')
        header = blob[:blob.index(b'\xff\xff')]
        if b'SONGS 3\r\n' not in header or b'FASTPLAY' in header or b'NTSC' in header:
            raise ValueError('unexpected SAP header')
        templates[mode] = (header,blob[len(header):start],blob[end:])
    return templates


def mismatch(command):
    rejected = subprocess.run(command, capture_output=True, text=True, timeout=30)
    if (rejected.returncode != 1 or not rejected.stderr.startswith('PCM mismatch frame=')
            or len(rejected.stderr.splitlines()) != 1):
        raise ValueError(f'negative control did not fail PCM check: {rejected.stderr}')
    return rejected.stderr.strip()


def matrix(root, args, templates, speed, fastplay):
    for mode in range(8):
        stereo, ntsc, shared = (bool(mode & mask) for mask in (1, 2, 4))
        chips = 2 if stereo else 1
        rate = fastplay or (262 if ntsc else 312)
        v2, v1 = root/'mapped.rmt', root/'reference.rmt'
        data = with_fastplay((root/f'{mode}.rmt').read_bytes(), speed, fastplay)
        v2.write_bytes(data)
        tagged = root/'type-b.rmt'
        tagged.write_bytes(add_fields(data, b'TYPE B\x9bINIT 0F80\x9bPLAYER 247F\x9b'))
        delayed = root/'delayed.rmt'
        if fastplay:
            delayed.write_bytes(with_fastplay((root/f'{mode}.rmt').read_bytes(), speed, rate+1))
        marker, first, last = struct.unpack_from('<HHH', data)
        if marker != 65535 or data[13] != 2 or first != 0x4000:
            raise ValueError('bad fixture')
        # Strip RMX1 and RUNAD, preserving every music byte except version.
        v1.write_bytes(data[:13]+b'\1'+data[14:last-first+7])
        reference = v1
        if fastplay:
            header, prefix, suffix = templates[int(stereo)]
            header += f'FASTPLAY {rate}\r\n'.encode('ascii')
            if ntsc:
                header += b'NTSC\r\n'
            reference = root/'reference.sap'
            reference.write_bytes(header+prefix+v1.read_bytes()[2:]+suffix)
        bounds = f'{first:04X}-{last:04X}'
        for order in ((0, 2, 4), (4, 0, 2)):
            for index, ms in enumerate((37, 101, 223)):
                line = order[index]
                cycles = (ms*3579545+1999)//2000 if ntsc else (ms*1773447+999)//1000
                forced = shared and not fastplay
                entry = dict(song=0 if forced else line//2, start_line=line,
                             duration_ms=ms, scanlines_per_row=rate, status='pass',
                             requested_rows=1+(cycles-1)//(114*rate))
                row = check(root, v2, entry, args.tracer, reference, ntsc=ntsc,
                            mapped=forced, reference_clock=bool(fastplay))
                if row['different'] or row['cycles'] != cycles:
                    raise ValueError(row)
                events = root/'events'
                convert(root/'dispatch.tsv', events, chips, rate, ms, row['writes'], ntsc=ntsc)
                timing = 'ntsc-staggered' if ntsc else 'staggered'
                command = [args.probe, v2, events, str(ms), str(chips), bounds,
                           ','.join(map(str, order)), str(index), timing, str(index),
                           *(f'{bounds}:{n}:0' for n in order)]
                pcm = subprocess.check_output(command, text=True, timeout=30)
                # The SAP-style text addresses are descriptive. Neither
                # points at a player loaded by this native RMT fixture.
                tagged_pcm = subprocess.check_output([command[0], tagged, *command[2:]],
                                                     text=True, timeout=30)
                if tagged_pcm != pcm:
                    raise ValueError('RMX1 type B tags changed PCM comparison')
                # Give both native paths the same wrong line. Their mutual
                # agreement cannot suffice to pass the external PCM check.
                wrong = list(order)
                wrong[index] = (line+2)%6
                bad = command.copy()
                bad[6] = ','.join(map(str, wrong))
                bad[10+index] = f'{bounds}:{wrong[index]}:0'
                wrong_line = mismatch(bad)
                timing_error = mismatch([command[0], delayed, *command[2:]]) if fastplay else None
                yield dict(**row, negative_control=wrong_line, delayed_control=timing_error,
                           index=index, lines=order, chips=chips, ntsc=ntsc,
                           forced_line=forced, shared=shared, driver_input_sha256=sha(reference),
                           speed=speed, fastplay=fastplay, frames=ms*48, events_sha256=sha(events),
                           v2_sha256=sha(v2), type_b_sha256=sha(tagged), v1_sha256=sha(v1),
                           pcm=scores(pcm, chips, ms, row['writes']))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('asap','chip','tracer','probe','output'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    files = [Path(__file__), args.tracer, args.probe, args.asap/'asap.c', args.asap/'asap.h']
    files.extend(here/name for name in ('asap_pokey_write_bridge.inc','probe_rmt_dispatch.py',
        'probe_rmt_init_frame.py','probe_atari8_asap_writes.py','probe_rmt_sap_pcm_sdk.py',
        'probe_rmt_sap_pcm_sdk.c','rmt_reference_pcm.h','rmt_v2_song_fixture.h',
        'trace_atari8_rmt_writes.c','asap_rmt_matrix_bridge.inc','probe_atari8_rmt_instrument_matrix.py',
        'atari8_pokey_reference_sources.json'))
    for item in json.loads(files[-1].read_bytes())['files']:
        path = args.chip/Path(item['path']).name
        if sha(path) != item['sha256']:
            raise ValueError('unreviewed chip reference')
        files.append(path)
    pins = {str(f):sha(f) for f in files}
    with tempfile.TemporaryDirectory(dir=args.output.resolve().parent) as tmp:
        root = Path(tmp)
        build_reference(root, args.asap/'asap.c', here/'asap_pokey_write_bridge.inc')
        subprocess.run(['cc','-std=c11','-I'+str(here),'-x','c','-','-o',root/'export'],
                       input=EXPORT, text=True, check=True)
        subprocess.run([root/'export'], cwd=root, check=True)
        templates = sap_templates(root, args.asap, here/'asap_rmt_matrix_bridge.inc')
        profiles = [(1, 112), (2, 131), (3, 104), (4, 78), (1, 0)]
        rows = [r for speed, rate in profiles for r in matrix(root, args, templates, speed, rate)]
    if len(rows) != 48*len(profiles) or any(sha(p) != pins[str(p)] for p in files):
        raise ValueError('incomplete run or changed inputs')
    with args.output.open('x') as out:
        json.dump(dict(scope=__doc__, inputs=pins, rows=rows), out, indent=2)
    print('PASS', len(rows), 'windows,', sum(r['frames'] for r in rows), 'frames')


if __name__ == '__main__':
    main()
