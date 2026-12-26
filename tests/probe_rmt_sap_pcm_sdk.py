#!/usr/bin/env python3
"""Compare public RMT PCM directly with C012294 driven by original SAP writes."""
import argparse
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_rmt_dispatch import build_reference, dispatch, sha
from probe_rmt_init_frame import verify
from probe_rmt_original_drivers import durations, images
from probe_rmt_sap_dispatch import TIMING


def convert(trace, output, chips, rate, ms, count, *, frames=None, ntsc=False):
    if frames is None:
        frames = ms*48
    if not 0 < frames <= ms*48:
        raise ValueError('invalid comparison length')
    init = 114*(262 if ntsc else 312)
    cycles = (frames*3579545+95999)//96000 if ntsc else (frames*1773447+47999)//48000
    prefix = []
    with trace.open() as f:
        for line in f:
            prefix.append(line.split())
            if prefix[-1][0]=='B':
                break
    if not verify(prefix,chips,rate,ntsc=ntsc):
        raise ValueError('unsupported INIT')
    with trace.open() as f, output.open('wb') as out:
        for row in prefix[:-1]:
            out.write(struct.pack('<IHB',int(row[3]),int(row[4],16),int(row[5],16)))
        writes = 0
        for t,addr,value in dispatch(f,cycles,rate,ms*96*chips):
            out.write(struct.pack('<IHB',init+t,addr,value))
            writes += 1
        if not writes or writes!=count:
            raise ValueError('wrong PLAY write count')


def scores(text, chips, ms, count, *, frames=None):
    if frames is None:
        frames = ms*48
    header,*body = text.splitlines()
    if header!=f'{frames} {chips*11} {count}' or len(body)!=chips:
        raise ValueError('incomplete PCM comparison')
    result = []
    for line in body:
        peak,rms = line.split()
        peak,rms = int(peak),float(rms)
        if not 0<=rms<=peak<=7 or not math.isfinite(rms):
            raise ValueError('out of tolerance')
        result.append(dict(peak=peak,rms=rms))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','asma','report','probe','asap','reference','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--player',action='store_true',help='require a probe built with RMT_COMPARE_PLAYER')
    parser.add_argument('--map-dir',type=Path,help='check the distributed .rmtmap files including profiles')
    args = parser.parse_args()
    if args.map_dir and not args.player:
        parser.error('--map-dir requires --player')
    here = Path(__file__).resolve().parent
    inputs = [args.report,args.probe,args.asap/'asap.c',args.asap/'asap.h',Path(__file__)]
    inputs.extend(here/name for name in ('rmt_original_drivers.json','asap_pokey_write_bridge.inc',
        'probe_rmt_sap_pcm_sdk.c','rmt_reference_pcm.h','probe_rmt_dispatch.py','probe_rmt_init_frame.py',
        'probe_rmt_original_drivers.py','probe_rmt_sap_dispatch.py','probe_atari8_asap_writes.py',
        'atari8_pokey_reference_sources.json'))
    hashes = {str(p):sha(p) for p in inputs}
    for ref in json.loads((here/'atari8_pokey_reference_sources.json').read_bytes())['files']:
        path = args.reference/Path(ref['path']).name
        if sha(path)!=ref['sha256']:
            raise ValueError('different chip model')
        hashes[str(path)] = ref['sha256']
    records = json.loads(args.report.read_bytes())['rows']
    cases = json.loads((here/'rmt_original_drivers.json').read_bytes())
    tasks = []
    maps = {}
    for name,case in cases.items():
        path = args.asma/name
        packed = args.corpus/name.replace('/','__').replace('.sap','.rmt')
        hashes[str(path)] = case['sap_sha256']
        hashes[str(packed)] = case['rmt_sha256']
        if sha(path)!=case['sap_sha256'] or sha(packed)!=case['rmt_sha256']:
            raise ValueError('wrong image')
        entries = case['entries']
        parts = images(packed.read_bytes(),path.read_bytes(),entries)
        rate,times = durations(path.read_bytes(),len(entries))
        maps[name] = [f'{addr:04X}-{addr+len(parts[addr])-7:04X}:{line}:{ms}'
                      for (addr,line),ms in zip(entries,times)]
        if args.map_dir:
            profile = TIMING.get(name,'staggered')
            file = args.map_dir/(Path(name).stem+'.rmtmap')
            hashes[str(file)] = sha(file)
            if file.read_text('ascii').splitlines() != ['profile='+profile,*maps[name]]:
                raise ValueError(f'wrong player map or timing: {file}')
            maps[name] = ['@'+str(file)]
        for song,((base,line),ms) in enumerate(zip(entries,times)):
            r = records[len(tasks)]
            timing = TIMING.get(name,'staggered')
            expected = dict(sap=name,song=song,base=base,start_line=line,timing=timing,
                            cycles=(ms*1773447+999)//1000,different=0,first=None)
            if any(r[k]!=v for k,v in expected.items()):
                raise ValueError('wrong dispatch evidence')
            order = ','.join(str(row) for addr,row in entries if addr==base)
            index = sum(addr==base for addr,_ in entries[:song])
            bounds = f'{base:04X}-{base+len(parts[base])-7:04X}'
            chips = {ord('4'):1,ord('8'):2}[parts[base][9]]
            tasks.append((ms,r,path,packed,rate,chips,bounds,order,index))
    if not tasks or len(tasks)!=len(records):
        raise ValueError('wrong input count')
    rows = []
    with tempfile.TemporaryDirectory(dir=args.output.resolve().parent) as d:
        root = Path(d)
        build_reference(root,args.asap/'asap.c',here/'asap_pokey_write_bridge.inc')
        trace,events = root/'trace',root/'events'
        for ms,r,path,packed,rate,chips,bounds,order,index in sorted(tasks,key=lambda task:task[0]):
            subprocess.run([root/'hooked',path,str(r['song']),str(ms),root/'temp.pcm',trace],
                           check=True,timeout=300)
            if sha(trace)!=r['reference_sha256']:
                raise ValueError('different SAP dispatch trace')
            convert(trace,events,chips,rate,ms,r['writes'])
            extra = [str(r['song']),*maps[r['sap']]] if args.player else []
            log = subprocess.check_output([args.probe.resolve(),packed,events,str(ms),str(chips),
                                           bounds,order,str(index),r['timing'],*extra],text=True,timeout=1200)
            pcm = scores(log,chips,ms,r['writes'])
            rows.append(dict(sap=r['sap'],song=r['song'],timing=r['timing'],frames=ms*48,
                             writes=r['writes'],init=chips*11,events=sha(events),pcm=pcm))
            print(path.name,r['song'],ms*48,pcm,flush=True)
    if any(sha(Path(p))!=h for p,h in hashes.items()):
        raise ValueError('changed inputs')
    with args.output.open('x') as out:
        json.dump(dict(inputs=hashes,rows=rows,player=args.player),out,indent=2)
    print('PASS',len(rows),'entries,',sum(x['frames'] for x in rows),'frames')


if __name__=='__main__':
    main()
