#!/usr/bin/env python3
"""Replay full PAL durations with matching SKCTL startup in Sauti and external C012294."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','play_report','probe','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--pcm',action='store_true',help='check S16 from independent DAC and DSP path')
    parser.add_argument('--sdk',action='store_true',help='also verify the public decoder, seek and reset')
    parser.add_argument('--init-frame',action='store_true',help='run one silent PAL frame after SKCTL release')
    args = parser.parse_args()
    if args.sdk and not args.pcm:
        parser.error('--sdk requires --pcm')
    manifest = Path(__file__).with_name('rmt_v1_reported_cases.json')
    cases = json.loads(manifest.read_text())
    full = json.loads(args.play_report.read_text())
    if not full['full_duration'] or not full['skctl'] or 'stepper' not in full['tools']:
        raise ValueError('need full PLAY comparison with SKCTL')
    modules = {m['module']:m for m in full['modules']}
    inputs = (manifest,args.play_report,args.probe)
    hashes = {str(p):sha(p) for p in inputs}
    rows = []
    for case,data in cases.items():
        name = case.replace('.sap.rmt','.rmt')
        path = args.corpus/name
        module = modules[name]
        if (sha(path)!=data['sha256'] or module['sha256']!=data['sha256'] or
            module['status']!='compared' or module['reference_start_lines']!=data['lines'] or
            [s['start_line'] for s in module['songs']]!=data['lines']):
            raise ValueError('input or map mismatch: '+name)
        chips = {b'RMT4':1,b'RMT8':2}[path.read_bytes()[6:10]]
        for song,entry in enumerate(module['songs']):
            line = entry['start_line']
            cycles = (entry['duration_ms']*1773447+999)//1000
            if (entry['status']!='pass' or entry['song']!=song or cycles<=0 or
                (cycles-1)//(114*entry['scanlines_per_row'])+1!=entry['requested_rows']):
                raise ValueError('inconsistent reference duration')
            for timed in (True,False):
                command = [args.probe.resolve(),path,str(cycles),'--strict','--skctl-init',f'--start-line={line}']
                if args.init_frame:
                    command.append('--init-frame')
                if timed:
                    command.append('--timed-writes')
                if args.pcm:
                    command.append('--pcm')
                if args.sdk:
                    command.append(f"--sdk={song}:{entry['duration_ms']}")
                run = subprocess.run(command,capture_output=True,text=True,timeout=900)
                schedule = 'timed' if timed else 'default'
                lines = run.stdout.splitlines()
                expected = ['INIT clocks=35568'] if args.init_frame else []
                expected.append(f'RMT start_line={line}')
                expected += [f'chip={chip} {kind}={i} differing=0' for chip in range(chips)
                            for kind,n in (('voice',4),('filter',2),('level',1)) for i in range(n)]
                pcm = []
                if args.pcm:
                    for chip in range(chips):
                        index = 1+len(expected)
                        if index>=len(lines):
                            break
                        match = re.fullmatch(fr'PCM chip={chip} frames={cycles*48000//1773447} peak=([0-7]) rms=([0-9]+[.][0-9]+)',lines[index])
                        if not match:
                            break
                        pcm.append(dict(peak=int(match[1]),rms=float(match[2])))
                        expected.append(lines[index])
                if args.sdk:
                    expected.append(f"SDK song={song} frames={entry['duration_ms']*48} exact")
                ok = (len(pcm)==(chips if args.pcm else 0) and run.returncode==0 and len(lines)==len(expected)+1 and
                      re.fullmatch(fr'PAL cycles={cycles} chips={chips} writes=[1-9]\d* alignment=register Init64 schedule={schedule}',lines[0])
                      and lines[1:]==expected)
                rows.append(dict(module=name,song=song,line=line,cycles=cycles,schedule=schedule,
                                 passed=bool(ok),pcm=pcm,trace=run.stdout,errors=run.stderr))
                print(name,song,cycles,schedule,'PASS' if ok else 'FAIL',flush=True)
        if sha(path)!=data['sha256']:
            raise ValueError('changed input: '+name)
    if any(sha(p)!=hashes[str(p)] for p in inputs):
        raise ValueError('inputs changed')
    with args.output.open('x') as out:
        json.dump(dict(inputs=hashes,check_pcm=args.pcm,check_sdk=args.sdk,init_frame=args.init_frame,rows=rows),out,indent=2)
    if not rows or not all(row['passed'] for row in rows):
        raise SystemExit(1)


if __name__=='__main__':
    main()
