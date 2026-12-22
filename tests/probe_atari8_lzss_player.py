#!/usr/bin/env python3
"""Run pinned original current/legacy LZSS 6502 decompressors on Sauti CPU.

External code, compressor and assembler are not bundled. RTC polling is
released by the harness; this verifies register bytes and logical EOF only.
"""
import hashlib
import json
import os
from pathlib import Path
import random
import re
import shutil
import subprocess
import sys

import argparse
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('source',type=Path,help='pinned external dmsc/lzss-sap checkout')
parser.add_argument('encoder',type=Path,help='original compressor executable')
parser.add_argument('output',type=Path,help='new result directory')
parser.add_argument('--mads',default='mads',help='MADS assembler executable')
parser.add_argument('--version',choices=('current','legacy','both'),default='current',
                    help='legacy originals are read from pinned Git history, never modified')
parser.add_argument('--asap',type=Path,
                    help='also execute identical XEX on pinned original ASAP CPU; RTC release only, no timing/PCM claim')
args=parser.parse_args()
repo=Path(__file__).resolve().parents[1]
out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
external=args.source.resolve(strict=True)
encoder=args.encoder.resolve(strict=True)
assembler=shutil.which(args.mads)
if not assembler:raise ValueError('MADS assembler not found')
mads=Path(assembler).resolve(strict=True)
probe=out/'probe'
from probe_atari8_lzss_songs import canonical
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
EXPECTED={'asm/playlzs.asm':'8cfd263fff9add27bcc1cd763336143a21b075e229f8aabbcb27f04f3db715ef',
          'asm/playlzs12.asm':'39aa9df0bb64078aeb5d4f122154ed48b461d3ec0435e2ad5b33bbcf118afe47',
          'asm/playlzs16.asm':'63bb85869b8c0c8cac9607990252fca69bbd6efcbd393d9dfa0031038027a2ad',
          'src/lzss.c':'4a5cb226a4510f690f737691276d4686a969b37c5a394d2506ed6499aaf7c6c1'}
for n,h in EXPECTED.items():
    if sha(external/n)!=h:raise ValueError('unreviewed external source: '+n)
pins={str(p):sha(p) for p in (encoder,mads,repo/'tests/probe_atari8_lzss_player.c',Path(__file__),repo/'tests/probe_atari8_lzss_songs.py',*[external/n for n in EXPECTED])}
if args.asap:
    asap=args.asap.resolve(strict=True)
    for name,expected in {'asap.c':'08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72',
                          'asap.h':'5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f'}.items():
        if sha(asap/name)!=expected:raise ValueError('unreviewed ASAP source: '+name)
        pins[str(asap/name)]=expected
    pins[str(repo/'tests/probe_atari8_lzss_asap_cpu.c')]=sha(repo/'tests/probe_atari8_lzss_asap_cpu.c')
for p in (repo/'src/decoders/retro/atari8').rglob('*'):
    if p.is_file():pins[str(p)]=sha(p)
report={'finished':False,'pins':pins,'commands':[],'rows':[],
        'version':args.version,
        'scope':'Unmodified original dmsc '+args.version+'8/12/16 6502 player runs on native6502 CPU, RTC polling released externally; register bytes/logicalEOF only, not hardware scheduling/PCM or independentCPU.'}
env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')
def save():(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
def run(name,cmd,d,cwd=None):
    p=subprocess.run(list(map(str,cmd)),env=env,cwd=cwd,capture_output=True)
    (d/(name+'.stdout')).write_bytes(p.stdout);(d/(name+'.stderr')).write_bytes(p.stderr)
    report['commands'].append({'name':name,'directory':str(d),'command':list(map(str,cmd)),'exit':p.returncode,
        'stdout_sha256':sha(d/(name+'.stdout')),'stderr_sha256':sha(d/(name+'.stderr'))})
    save();assert p.returncode==0,(cmd,p.stdout,p.stderr)
    assert b'AddressSanitizer' not in p.stderr and b'runtime error:' not in p.stderr
    return p
common=['cpu','machine','core','pokey','pcm','lzss16']
command=[os.environ.get('CC','cc'),'-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O1','-g',
         '-fsanitize=address,undefined','-fno-sanitize-recover=undefined','-no-pie',
         repo/'tests/probe_atari8_lzss_player.c',
         *[repo/('src/decoders/retro/atari8/atari8_'+n+'.c') for n in common],'-lm','-o',probe]
run('build',command,out)
report['probe_sha256']=sha(probe)
if args.asap:
    def replace_once(text,anchor,replacement):
        if text.count(anchor)!=1:raise ValueError('changed ASAP instrumentation anchor')
        return text.replace(anchor,replacement)
    text=(asap/'asap.c').read_text()
    text=replace_once(text,'#include "asap.h"','#include "asap.h"\nstatic uint8_t lzss_audit_regs[9];\nstatic unsigned lzss_audit_writes;')
    anchor='static void ASAP_PokeHardware(ASAP *self, int addr, int data)\n{'
    text=replace_once(text,anchor,anchor+'\n    if(addr>=0xd200&&addr<=0xd208){lzss_audit_regs[addr-0xd200]=(uint8_t)data;++lzss_audit_writes;return;}')
    anchor='static void Cpu6502_DoFrame(Cpu6502 *self, int cycleLimit)\n{'
    text=replace_once(text,anchor,'static bool lzss_audit_boundary(Cpu6502 *self);\n'+anchor)
    anchor='\t\tint data = self->memory[self->pc++];'
    text=replace_once(text,anchor,'        if(lzss_audit_boundary(self))return;\n'+anchor)
    generated=out/'asap-lzss-cpu.c'
    generated.write_text(text+'\n'+(repo/'tests/probe_atari8_lzss_asap_cpu.c').read_text())
    run('asap-build',[os.environ.get('CC','cc'),'-std=gnu99','-O1','-g',
        '-fsanitize=address,undefined','-fno-sanitize-recover=undefined','-no-pie',
        '-I'+str(asap),generated,'-lm','-o',out/'asap-probe'],out)
    report['asap_probe_sha256']=sha(out/'asap-probe')
    report['asap_instrumented_source_sha256']=sha(generated)
    report['independent_CPU_scope']='Original ASAP CPU opcodes/memory execute the same XEX; hardware stores are latched, events disabled, RTC released at DELAY; expected/native rows are not supplied to this process. No physical timing, full CPU conformance or PCM acceptance.'
    report['scope']='Unmodified current/legacy dmsc 6502 players on native and independent original ASAP CPU; canonical register rows and logical EOF only, RTC released by harness, not hardware scheduling/PCM or full CPU conformance.'
LEGACY_COMMIT='d126f685ca1c804c8af08c73a48a5cd478fed5f1'
LEGACY={'playlzs.asm':'12c4660057af9b9c02b1ceb506eb659a696778820a18562dd08663e0cba547c6',
        'playlzs12.asm':'abc574a10b0ea3dfbef0dd95d38a99ab3e1f3faef49887f2f0a711ec1ea1f121',
        'playlzs16.asm':'485017a37f7f7d07f9122286c77eb24a8f1855d565aed67a71daaf6abca5eefa'}
if args.version!='current':
    originals=out/'legacy-originals';originals.mkdir()
    for name,expected in LEGACY.items():
        result=run('extract-'+name,['git','-C',external,'show',LEGACY_COMMIT+':asm/'+name],originals)
        (originals/name).write_bytes(result.stdout)
        if sha(originals/name)!=expected:raise ValueError('unreviewed legacy player: '+name)
        pins[str(originals/name)]=expected
    report['legacy_source_commit']=LEGACY_COMMIT
versions=('current','legacy') if args.version=='both' else (args.version,)
for version in versions:
    for bits,source_name,suffix,flag in [(8,'playlzs.asm','lz8','-8'),(12,'playlzs12.asm','lz12','-2'),(16,'playlzs16.asm','lz16','-6')]:
        original=(out/'legacy-originals'/source_name) if version=='legacy' else external/'asm'/source_name;pins[str(original)]=sha(original)
        for pattern,count in [('mixed',512),('overlap',1024),('repeat',1536),('skipped',512)]:
            d=out/((version+'-' if args.version=='both' else '')+f'{bits}-{pattern}');d.mkdir();rng=random.Random(20261222)
            raw=bytearray()
            for frame in range(count):
                for reg in range(9):
                    if pattern=='skipped' and reg!=0:value=0
                    elif pattern=='overlap':value=((frame%17)*3+reg*19)&255
                    elif pattern=='repeat':value=((frame//384)*11+reg*7)&255
                    else:value=((reg*17+frame//64)&255) if frame%128<96 else rng.randrange(256)
                    raw.append(value)
            (d/'source.sapr').write_bytes(b'SAP\r\nTYPE R\r\n\r\n'+raw)
            (d/'expected.raw').write_bytes(canonical(raw))
            packed=d/('test.'+suffix)
            run('encode',[encoder,'-q',*(['-x'] if version=='legacy' else []),flag,d/'source.sapr',packed],d)
            shutil.copy2(original,d/'player.asm');assert sha(d/'player.asm')==sha(original)
            run('assemble',[mads,'player.asm','-o:player.xex','-t:player.lab','-l:player.lst'],d,cwd=d)
            labels={}
            for line in (d/'player.lab').read_text().splitlines():
                p=line.split()
                if len(p)==3:labels[p[2]]=int(p[1],16)
            entry='WAIT_FRAME' if bits==16 and version=='current' else 'SAP_LOOP'
            delay='WAIT_FRAME.DELAY' if bits==16 and version=='current' else 'DELAY'
            addresses=[labels[k] for k in ('START',entry,delay,'END_LOOP')]
            result=run('compare',[probe,d/'player.xex',packed,d/'expected.raw',bits,*[f'{a:x}' for a in addresses],*(['--legacy'] if version=='legacy' else [])],d)
            independent=None
            if args.asap:
                independent=run('asap-compare',[out/'asap-probe',d/'player.xex',*[f'{a:x}' for a in addresses],version],d)
                if independent.stdout!=(d/'expected.raw').read_bytes():
                    raise ValueError(f'independent ASAP CPU register rows/EOF differ: {version}/{bits}/{pattern}')
                stats=r'(\d+) register frames, (\d+) POKEY writes, (\d+) RTC releases, (\d+) CPU instructions'
                native_stats=re.search(stats,result.stdout.decode())
                asap_stats=re.search(stats,independent.stderr.decode())
                if not native_stats or not asap_stats or native_stats.groups()!=asap_stats.groups():
                    raise ValueError('independent ASAP CPU frame/write/RTC/instruction counts differ')
            report['rows'].append({'version':version,'bits':bits,'pattern':pattern,'frames':count,'packed_bytes':packed.stat().st_size,
                'original_source_sha256':sha(original),'copied_source_sha256':sha(d/'player.asm'),
                'program_sha256':sha(d/'player.xex'),'packed_sha256':sha(packed),
                'canonical_sha256':sha(d/'expected.raw'),'labels':dict(zip(('start','entry','delay','end'),addresses)),
                'stdout':result.stdout.decode(),'passed':True})
            if independent is not None:
                report['rows'][-1]['independent_CPU']={'passed':True,'register_bytes':len(independent.stdout),
                    'registers_sha256':sha(d/'asap-compare.stdout'),'stderr':independent.stderr.decode()}
            save();print(bits,pattern,result.stdout.decode().strip(),flush=True)
assert all(sha(Path(n))==h for n,h in pins.items());assert sha(probe)==report['probe_sha256']
if args.asap:
    assert sha(out/'asap-probe')==report['asap_probe_sha256']
    assert sha(generated)==report['asap_instrumented_source_sha256']
report['finished']=True;save()
print('FINISHED',len(report['rows']),'original6502decompressor profiles',flush=True)
