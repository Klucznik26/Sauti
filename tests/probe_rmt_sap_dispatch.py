#!/usr/bin/env python3
"""Compare staggered v1 stores with the seven pinned original SAP drivers."""
import argparse
import json
from pathlib import Path
import tempfile

from probe_rmt_dispatch import build_reference, check, sha
from probe_rmt_original_drivers import durations, images

# Fixed before the full run from first-call observations. Never search
# for a fitting offset or infer the original driver from a module name.
TIMING = {
    'Composers/Wisniewski_Mateusz/Crownland.sap': 'staggered-41',
    'Composers/Sterba_Radek/Enigma_part_2.sap': 'staggered-40',
    'Composers/Sterba_Radek/Time_to_Turn.sap': 'staggered-40',
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','asma','play_report','probe','asap_source','output'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    manifest = here/'rmt_original_drivers.json'
    bridge = here/'asap_pokey_write_bridge.inc'
    source = args.asap_source/'asap.c'
    files = [manifest, bridge, source, args.asap_source/'asap.h', args.probe,
             args.play_report, here/'probe_atari8_asap_writes.py', Path(__file__),
             here/'probe_rmt_original_drivers.py', here/'probe_atari8_rmt_driver_tuning.py',
             here/'probe_rmt_dispatch.py']
    hashes = {str(f):sha(f) for f in files}
    records = json.loads(args.play_report.read_text())['entries']
    cases = json.loads(manifest.read_text())
    if not TIMING.keys() <= cases.keys():
        raise ValueError('unknown driver')
    rows = []
    with tempfile.TemporaryDirectory(dir=args.output.resolve().parent) as d:
        root = Path(d)
        build_reference(root, source, bridge)
        for name, case in cases.items():
            path = args.asma/name
            packed = args.corpus/name.replace('/','__').replace('.sap','.rmt')
            hashes[str(path)] = case['sap_sha256']
            hashes[str(packed)] = case['rmt_sha256']
            if sha(path) != case['sap_sha256'] or sha(packed) != case['rmt_sha256']:
                raise ValueError('wrong image: '+name)
            entries = case['entries']
            parts = images(packed.read_bytes(), path.read_bytes(), entries)
            rate, times = durations(path.read_bytes(), len(entries))
            for song, ((base,line),ms) in enumerate(zip(entries,times)):
                target = root/f'{base}.rmt'
                target.write_bytes(parts[base])
                r = records[len(rows)]
                if any(r[k] != v for k,v in dict(name=name, song=song, base=base, line=line,
                       duration_ms=ms, scanlines=rate, member_sha256=sha(target), exit=0).items()):
                    raise ValueError('missing or conflicting PLAY evidence')
                entry = dict(song=song, duration_ms=ms, start_line=line, scanlines_per_row=rate,
                             requested_rows=r['ticks'], status='pass')
                timing = TIMING.get(name,'staggered')
                result = check(root, target, entry, args.probe.resolve(), path, timing)
                rows.append(dict(sap=name, base=base, **result))
                print(name, song, timing, result['writes'], result['different'], result['first'], flush=True)
    if len(rows) != len(records) or any(sha(Path(p)) != h for p,h in hashes.items()):
        raise ValueError('changed inputs or extra records')
    with args.output.open('x') as out:
        json.dump(dict(inputs=hashes, rows=rows),out,indent=2)
    if not rows or any(r['different'] for r in rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
