#!/usr/bin/env python3
"""Summarize PCM comparisons for a local RMT corpus and local ASAP build."""
import argparse
import subprocess
import sys
from pathlib import Path


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus',type=Path)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('asapconv',type=Path)
    parser.add_argument('--seconds',type=int,default=5)
    parser.add_argument('--timed-writes',action='store_true')
    args=parser.parse_args()
    if not args.corpus.is_dir() or not 1<=args.seconds<=120:
        parser.error('corpus must be a directory and seconds must be 1..120')
    modules=sorted(p for p in args.corpus.rglob('*') if p.is_file() and p.suffix.lower()=='.rmt')
    if not modules:
        parser.error('corpus contains no RMT files')
    comparator=Path(__file__).with_name('compare_atari8_rmt_pcm.py')
    failures=0
    for module in modules:
        command=[sys.executable,str(comparator),str(module),str(args.renderer),str(args.asapconv),
                 '--seconds',str(args.seconds)]
        if args.timed_writes:
            command.append('--timed-writes')
        run=subprocess.run(command,capture_output=True,text=True)
        print(f'{module.relative_to(args.corpus)}:',flush=True)
        if run.returncode:
            failures+=1
            print(f'  FAILED: {run.stderr.strip()}',flush=True)
        else:
            for line in run.stdout.splitlines():
                if line.startswith('channel '):
                    print(f'  {line}',flush=True)
    if failures:
        raise SystemExit(f'FAIL: {failures}/{len(modules)} modules could not be compared')
    print(f'PASS: compared PCM shape and metrics for {len(modules)} modules')


if __name__=='__main__':
    main()
