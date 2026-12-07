#!/usr/bin/env python3
"""Compare inferred entries in a local RMT corpus with ASAP's song numbering."""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('corpus',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('registers',type=Path)
    p.add_argument('list_subsongs',type=Path)
    p.add_argument('--frames',type=int,default=1000)
    p.add_argument('--strict-discovery',action='store_true',help='fail on unknown or different entry counts')
    args=p.parse_args()
    if not args.corpus.is_dir() or not 1<=args.frames<=120000:
        p.error('corpus must exist and frames must be 1..120000')
    files=sorted(path for path in args.corpus.rglob('*') if path.is_file() and path.suffix.lower()=='.rmt')
    if not files: p.error('corpus contains no RMT files')
    comparator=Path(__file__).with_name('compare_atari8_rmt_registers.py')
    checked=entries=errors=mismatched=unknown=0
    converter=args.asapscan.resolve().with_name('asapconv')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-subsongs-') as tmp:
        sap=Path(tmp)/'reference.sap'
        for path in files:
            listed=subprocess.run([str(args.list_subsongs.resolve()),str(path)],capture_output=True,text=True)
            if listed.returncode:
                unknown+=1
                print(f'UNKNOWN {path.relative_to(args.corpus)}: Sauti enumeration failed',flush=True)
                continue
            try:
                values=[int(value) for value in listed.stdout.split()]
                if not values or values[0]!=len(values)-1 or not 1<=values[0]<=256 or any(not 0<=value<=255 for value in values[1:]):
                    raise ValueError
            except ValueError:
                raise RuntimeError(f'invalid enumeration output for {path}') from None
            converted=subprocess.run([str(converter),'-o',str(sap),str(path)],capture_output=True,text=True)
            if converted.returncode:
                unknown+=1
                print(f'UNKNOWN {path.relative_to(args.corpus)}: ASAP cannot convert',flush=True)
                continue
            header=sap.read_bytes().split(b'\xff\xff',1)[0]
            matches=re.findall(rb'(?m)^SONGS ([0-9]+)\r?$',header)
            if len(matches)>1: raise RuntimeError(f'duplicate SONGS in reference for {path}')
            count=int(matches[0]) if matches else 1
            if count!=values[0]:
                mismatched+=1
                print(f'COUNT {path.relative_to(args.corpus)}: Sauti={values[0]} ASAP={count}',flush=True)
                continue
            if count<2: continue
            checked+=1
            for song,line in enumerate(values[1:]):
                command=[sys.executable,str(comparator),str(path),str(args.asapscan),str(args.registers),str(args.frames),
                         '--logical','--strict','--examples','1','--song',str(song),'--start-line',str(line)]
                run=subprocess.run(command,capture_output=True,text=True)
                entries+=1
                if run.returncode:
                    errors+=1
                    print(f'FAIL {path.relative_to(args.corpus)} song={song} line={line}\n{run.stdout}{run.stderr}',flush=True)
    print(f'Checked {checked} multi-song modules, {entries} entries, {entries*args.frames} sampled rows; '
          f'{errors} playback failures, {mismatched} count differences, {unknown} unknown')
    if errors or (args.strict_discovery and (mismatched or unknown)): raise SystemExit(1)


if __name__=='__main__':
    main()
