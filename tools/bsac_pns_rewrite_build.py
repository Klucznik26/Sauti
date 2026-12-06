#!/usr/bin/env python3
"""Build a short-window PNS-only oracle from external mp4AudVm_Rewrite.
Uses the reference's PNS implementation, with explicit 32-bit RNG wrapping;
no native decoder is linked. Original sources remain unchanged.
"""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
from bsac_ref_build import pns_32bit_copy

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args();root=args.reference.resolve();output=args.output.resolve()
    sources=[root/'src_tf'/name for name in ('sam_decoder.c','sam_decode_bsac.c','decdata.c')]
    sources.append(Path(__file__).resolve().with_name('bsac_pns_cases.c'))
    for path in sources:
        if not path.is_file():p.error(f'missing source: {path}')
    cc=shlex.split(os.environ.get('CC','cc'))
    flags=['-std=c99','-O1','-fcommon','-ffunction-sections','-fdata-sections','-DVERSION2','-DBSAC_PNS_REF','-DBSAC_PNS_SHORT']
    for directory in sorted({str(path.parent) for path in root.rglob('*.h')}):flags+=['-I',directory]
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='pns-rewrite-',dir=output) as temp:
        objects=[]
        for i,path in enumerate(sources):
            if path.name=='sam_decoder.c':
                text=pns_32bit_copy(path.read_text(encoding='latin1'))
                path=Path(temp)/'sam_decoder.c';path.write_text(text,encoding='latin1')
            obj=Path(temp)/f'{i}.o'
            subprocess.run(cc+flags+['-c',str(path),'-o',str(obj)],check=True);objects.append(str(obj))
        binary=Path(temp)/'bsac_pns_short_ref'
        subprocess.run(cc+['-Wl,--gc-sections','-o',str(binary)]+objects+['-lm'],check=True)
        os.replace(binary,output/'bsac_pns_short_ref')
    print(f'built {output/"bsac_pns_short_ref"}')
if __name__=='__main__':main()
