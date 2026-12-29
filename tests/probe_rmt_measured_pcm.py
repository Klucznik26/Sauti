#!/usr/bin/env python3
"""Verify stereo driver maps at the SDK bus and PCM boundaries."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import filecmp
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_rmt_dispatch import build_reference, dispatch, sha
from probe_rmt_original_drivers import durations
from probe_rmt_sap_pcm_sdk import convert, scores

# Fixed from initial dispatch observations, never selected by PCM error.
SK = 'Composers/Eisenhammer_Zdenek/Why_Do_You_Dance_With_Me-132.sap'
LEGACY = 'Composers/Swierszcz_Piotr/White_Lamp.sap'


def check(root, probe, module, sap, ms, rate, timing, options):
    with tempfile.TemporaryDirectory(dir=root) as work:
        d=Path(work)
        trace=d/'writes'
        for mode in ('plain','hooked'):
            subprocess.run([root/mode,sap,'0',str(ms),d/mode,trace if mode=='hooked' else '-'],
                           check=True,timeout=300)
        if (d/'plain').stat().st_size!=ms*192 or not filecmp.cmp(d/'plain',d/'hooked',shallow=False):
            raise ValueError('capture changed reference PCM')
        cycles=(ms*1773447+999)//1000
        with trace.open() as stream:
            count=sum(1 for _ in dispatch(stream,cycles,rate,ms*192))
        events=d/'bus'
        convert(trace,events,2,rate,ms,count)
        first,last=struct.unpack_from('<HH',module.read_bytes(),2)
        bounds=f'{first:04X}-{last:04X}'
        candidate=d/'player.rmtmap'
        candidate.write_bytes(('\n'.join(['profile='+timing,*options,bounds+':0:'+str(ms)])+'\n').encode('ascii'))
        cmd=[probe,module,events,str(ms),'2',bounds,'0','0',timing,'0','@'+str(candidate),*options]
        # Advance only the first SKCTL store (or first AUDF on ordinary
        # drivers) by one clock. Require the bus check itself to reject it.
        index=18 if timing=='staggered-sk' else 0
        with events.open('r+b') as f:
            pos=7*(22+index)
            f.seek(pos)
            original=f.read(4)
            f.seek(pos)
            f.write(struct.pack('<I',int.from_bytes(original,'little')+1))
        bad=subprocess.run(cmd,capture_output=True,text=True,timeout=90)
        if bad.returncode!=1 or f'PLAY store {index}:' not in bad.stderr:
            raise ValueError('missed clock mutation: '+bad.stderr[:200])
        with events.open('r+b') as f:
            f.seek(pos)
            f.write(original)
        output=subprocess.check_output(cmd,text=True,timeout=2400)
        digital,output=output.split("\n",1)
        if digital!=f"digital {cycles} 2":
            raise ValueError("incomplete digital comparison")
        pcm=scores(output,2,ms,count)
        return dict(digital_chip_clocks=2*cycles,timing=timing,ms=ms,writes=count,frames=ms*48,pcm=pcm,
                    trace_sha256=sha(trace),events_sha256=sha(events),mutation=index)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','asma','maps','probe','asap','reference','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,10))
    parser.add_argument('--export-dir',type=Path,help='new directory for verified playback maps')
    args=parser.parse_args()
    here=Path(__file__).resolve().parent
    manifest=here/'rmt_measured_drivers.json'
    chip=here/'atari8_pokey_reference_sources.json'
    bridge=here/'asap_pokey_write_bridge.inc'
    inputs=[manifest,chip,bridge,args.probe,args.asap/'asap.c',args.asap/'asap.h',Path(__file__)]
    inputs.extend(here/name for name in ('probe_rmt_sap_pcm_sdk.c','rmt_reference_pcm.h',
        'probe_rmt_dispatch.py','probe_rmt_original_drivers.py','probe_rmt_init_frame.py',
        'probe_rmt_sap_pcm_sdk.py','probe_atari8_asap_writes.py'))
    pins={str(p):sha(p) for p in inputs}
    for ref in json.loads(chip.read_bytes())['files']:
        pins[str(args.reference/Path(ref['path']).name)]=ref['sha256']
    maps={sha(p):p for p in args.maps.glob('*.rmtmap')}
    cases=json.loads(manifest.read_bytes())
    if len({r['sap'] for r in cases})!=9 or len(cases)!=9:
        raise ValueError('incomplete driver manifest')
    tasks=[]
    for r in cases:
        name=r['sap']
        sap=args.asma/name
        module=args.corpus/name.replace('/','__').replace('.sap','.rmt')
        path=maps[r['map_sha256']]
        for p,key in ((sap,'sap'),(module,'rmt'),(path,'map')):
            pins[str(p)]=r[key+'_sha256']
        lines=path.read_text('ascii').splitlines()
        first,last=struct.unpack_from('<HH',module.read_bytes(),2)
        if lines.pop()!=f'{first:04X}-{last:04X}:0:0' or 'rmt.fastplay='+str(r['fastplay']) not in lines:
            raise ValueError('wrong map')
        if name==SK:
            # No SAP TIME. Use a fixed five-minute observation window.
            ms=300000
        else:
            rate,(ms,)=durations(sap.read_bytes(),1)
            if rate!=r['fastplay']:
                raise ValueError('different driver interval')
        timing='staggered-sk' if name==SK else 'staggered-40' if name==LEGACY else 'staggered'
        tasks.append((module,sap,ms,r['fastplay'],timing,lines))
    if any(sha(Path(p))!=h for p,h in pins.items()):
        raise ValueError('different inputs')
    with tempfile.TemporaryDirectory(dir=args.output.parent) as work:
        root=Path(work)
        build_reference(root,args.asap/'asap.c',bridge)
        def run(task):
            row=check(root,args.probe,*task)
            row['module']=task[0].name
            print(row['module'],row['writes'],row['pcm'],flush=True)
            return row
        with ThreadPoolExecutor(args.jobs) as pool:
            rows=list(pool.map(run,tasks))
    if any(sha(Path(p))!=h for p,h in pins.items()):
        raise ValueError('inputs changed during comparison')
    if args.export_dir:
        args.export_dir.mkdir()
        for module,sap,ms,rate,timing,lines in tasks:
            first,last=struct.unpack_from('<HH',module.read_bytes(),2)
            # The five-minute comparison window is not a declared length.
            duration=0 if timing=='staggered-sk' else ms
            text='\n'.join(['profile='+timing,*lines,f'{first:04X}-{last:04X}:0:{duration}'])+'\n'
            (args.export_dir/(module.stem+'.rmtmap')).write_bytes(text.encode('ascii'))
    with args.output.open('x') as out:
        json.dump(dict(inputs=pins,rows=rows),out,indent=2)
    print('PASS',len(rows),'entries',sum(r['writes'] for r in rows),'stores',
          sum(r['frames'] for r in rows),'frames')


if __name__=='__main__':
    main()
