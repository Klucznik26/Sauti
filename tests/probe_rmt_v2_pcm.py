#!/usr/bin/env python3
"""Compare v2 RMX1 windows against ASAP on equivalent v1 audio and C012294.

The reference never parses RMX1. Clock, line and expected duration are fixed
by the authored cases. Only the ambiguous fixture forces a reference entry.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile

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


def matrix(root, args):
    for mode in range(8):
        stereo, ntsc, shared = (bool(mode & mask) for mask in (1, 2, 4))
        chips = 2 if stereo else 1
        rate = 262 if ntsc else 312
        v2, v1 = root/f'{mode}.rmt', root/'reference.rmt'
        data = v2.read_bytes()
        marker, first, last = struct.unpack_from('<HHH', data)
        if marker != 65535 or data[13] != 2 or first != 0x4000:
            raise ValueError('bad fixture')
        # Strip RMX1 and RUNAD, preserving every music byte except version.
        v1.write_bytes(data[:13]+b'\1'+data[14:last-first+7])
        bounds = f'{first:04X}-{last:04X}'
        for order in ((0, 2, 4), (4, 0, 2)):
            for index, ms in enumerate((37, 101, 223)):
                line = order[index]
                cycles = (ms*3579545+1999)//2000 if ntsc else (ms*1773447+999)//1000
                entry = dict(song=0 if shared else line//2, start_line=line,
                             duration_ms=ms, scanlines_per_row=rate, status='pass',
                             requested_rows=1+(cycles-1)//(114*rate))
                row = check(root, v2, entry, args.tracer, v1, ntsc=ntsc, mapped=shared)
                if row['different'] or row['cycles'] != cycles:
                    raise ValueError(row)
                events = root/'events'
                convert(root/'dispatch.tsv', events, chips, rate, ms, row['writes'], ntsc=ntsc)
                timing = 'ntsc-staggered' if ntsc else 'staggered'
                command = [args.probe, v2, events, str(ms), str(chips), bounds,
                           ','.join(map(str, order)), str(index), timing, str(index),
                           *(f'{bounds}:{n}:0' for n in order)]
                pcm = subprocess.check_output(command, text=True, timeout=30)
                # Give both native paths the same wrong line. Their mutual
                # agreement cannot suffice to pass the external PCM check.
                wrong = list(order)
                wrong[index] = (line+2)%6
                bad = command.copy()
                bad[6] = ','.join(map(str, wrong))
                bad[10+index] = f'{bounds}:{wrong[index]}:0'
                rejected = subprocess.run(bad, capture_output=True, text=True, timeout=30)
                if rejected.returncode != 1 or not rejected.stderr.startswith('PCM mismatch frame=') or len(rejected.stderr.splitlines()) != 1:
                    raise ValueError(f'wrong line did not fail PCM check: {rejected.stderr}')
                yield dict(**row, negative_control=rejected.stderr.strip(), index=index, lines=order, chips=chips, ntsc=ntsc,
                           forced_line=shared, frames=ms*48, events_sha256=sha(events),
                           v2_sha256=sha(v2), v1_sha256=sha(v1),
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
        'trace_atari8_rmt_writes.c','atari8_pokey_reference_sources.json'))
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
        rows = list(matrix(root, args))
    if len(rows) != 48 or any(sha(p) != pins[str(p)] for p in files):
        raise ValueError('incomplete run or changed inputs')
    with args.output.open('x') as out:
        json.dump(dict(scope=__doc__, inputs=pins, rows=rows), out, indent=2)
    print('PASS', len(rows), 'windows,', sum(r['frames'] for r in rows), 'frames')


if __name__ == '__main__':
    main()
