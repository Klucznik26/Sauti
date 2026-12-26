#!/usr/bin/env python3
"""Exercise explicit PAL driver timing through SDK range and line selection."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from probe_rmt_original_drivers import durations, images, sha
from probe_rmt_sap_dispatch import TIMING


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','asma','probe'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    manifest = Path(__file__).with_name('rmt_original_drivers.json')
    count = frames = 0
    with tempfile.TemporaryDirectory() as d:
        for name, case in json.loads(manifest.read_text()).items():
            packed = args.corpus/name.replace('/','__').replace('.sap','.rmt')
            sap, module = (args.asma/name).read_bytes(), packed.read_bytes()
            if sha(sap) != case['sap_sha256'] or sha(module) != case['rmt_sha256']:
                raise ValueError('input hash differs: '+name)
            entries = case['entries']
            parts = images(module, sap, entries)
            rate, times = durations(sap, len(entries))
            for song, ((base,line),ms) in enumerate(zip(entries,times)):
                target = Path(d)/f'{base}.rmt'
                data = parts[base]
                if data[13] != 1 or rate*data[12] != 312:
                    raise ValueError('incompatible clock or version')
                target.write_bytes(data)
                order = [str(row) for address,row in entries if address == base]
                index = sum(address == base for address,_ in entries[:song])
                bounds = f'{base:04X}-{base+len(data)-7:04X}'
                timing = TIMING.get(name,'staggered')
                output = subprocess.check_output([args.probe.resolve(), packed, bounds, target, str(ms),
                                                  ','.join(order), str(index), str(line), timing],
                                                 text=True, timeout=600)
                if output.strip() != f'PASS {bounds} {ms*8} frames':
                    raise ValueError('unexpected probe output')
                count += 1
                frames += ms*8
                print(name, song, timing, output.strip(), flush=True)
    print(f'PASS {count} original SAP entries, {frames} frames per SDK path')


if __name__ == '__main__':
    main()
