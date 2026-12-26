#!/usr/bin/env python3
"""Check INIT only, on every PAL entry in the merged PLAY comparison."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
from probe_rmt_dispatch import build_reference, sha
from probe_rmt_original_drivers import images
from summarize_rmt_play import summarize


def verify(lines, chips, scanlines, *, ntsc=False):
    init = 114*(262 if ntsc else 312)
    regs = [8,15,*range(8,-1,-1)]
    expected = [(0xd200+16*chip+reg,3 if reg==15 else 0)
                for reg in regs for chip in range(chips)]
    writes = []
    last = 0
    for row in lines:
        if row[0]=='B':
            return (row==['B',str(init),'0',str(scanlines)] and
                    last<=init and writes==expected)
        if len(row)!=6 or row[:3]!=['W','0','0'] or int(row[3])<last:
            return False
        last = int(row[3])
        writes.append((int(row[4],16),int(row[5],16)))
    return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','asma','full','original','probe','asap','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--reference-dir',type=Path,help='require C012294 verification in the probe')
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    manifest = here/'rmt_original_drivers.json'
    cases = json.loads(manifest.read_bytes())
    full, original = [json.loads(p.read_bytes()) for p in (args.full,args.original)]
    total = summarize(full,original,manifest)
    tasks = []
    inputs = [args.full,args.original,args.probe,manifest,args.asap/'asap.c',args.asap/'asap.h',
              here/'asap_pokey_write_bridge.inc',here/'probe_rmt_dispatch.py',Path(__file__)]
    inputs.extend(here/name for name in ('probe_rmt_init_frame.c','atari8_startup_events.h',
                  'probe_atari8_asap_writes.py','summarize_rmt_play.py','probe_rmt_original_drivers.py'))
    expected = 'PASS native skctl64'
    if args.reference_dir:
        inputs.extend(args.reference_dir/name for name in ('c012294.c','c012294.h'))
        expected += ' C012294'
    hashes = {str(p):sha(p) for p in inputs}
    special = {s.replace('/','__').replace('.sap','.rmt') for s in cases}
    for m in full['modules']:
        path = args.corpus/m['module']
        hashes[str(path)] = m['sha256']
        if sha(path)!=m['sha256']:
            raise ValueError('wrong module')
        if path.name not in special:
            for song in m['songs']:
                tasks.append((path,song['song'],path.read_bytes()[9],song['scanlines_per_row']))
    for r in original['entries']:
        path = args.asma/r['name']
        case = cases[r['name']]
        hashes[str(path)] = case['sap_sha256']
        if sha(path)!=case['sap_sha256']:
            raise ValueError('wrong SAP')
        packed = args.corpus/r['name'].replace('/','__').replace('.sap','.rmt')
        part = images(packed.read_bytes(),path.read_bytes(),case['entries'])[r['base']]
        tasks.append((path,r['song'],part[9],r['scanlines']))
    if not tasks or len(tasks)!=total['entries']:
        raise ValueError('missing entries')
    rows = []
    with tempfile.TemporaryDirectory() as d:
        root = Path(d)
        build_reference(root,args.asap/'asap.c',here/'asap_pokey_write_bridge.inc')
        trace = root/'trace'
        for path,song,width,rate in tasks:
            chips = {ord('4'):1,ord('8'):2}[width]
            for mode in ('plain','hooked'):
                subprocess.run([root/mode,path,str(song),'1',root/(mode+'.pcm'),
                                trace if mode=='hooked' else '-'],check=True,timeout=10)
            pcm = (root/'plain.pcm').read_bytes()
            if len(pcm)!=96*chips or pcm!=(root/'hooked.pcm').read_bytes():
                raise ValueError('capture changed PCM')
            lines = [line.split() for line in trace.read_text().splitlines()]
            valid = verify(lines,chips,rate)
            test = subprocess.run([args.probe.resolve(),trace,str(chips)],capture_output=True,text=True,timeout=10)
            same = test.returncode==0 and test.stdout.strip()==expected
            if not (same and valid):
                print(path.name,song,valid,test.returncode,flush=True)
            rows.append(dict(module=path.name,song=song,chips=chips,shape=valid,same=same,trace=sha(trace)))
    if any(sha(Path(p))!=h for p,h in hashes.items()):
        raise ValueError('changed inputs')
    with args.output.open('x') as out:
        json.dump(dict(inputs=hashes,reference=bool(args.reference_dir),rows=rows),out,indent=2)
    if not all(r['shape'] and r['same'] for r in rows):
        raise SystemExit(1)
    print('PASS',len(rows),'PAL entries,',sum(11*r['chips'] for r in rows),'INIT writes, both resets')


if __name__=='__main__':
    main()
