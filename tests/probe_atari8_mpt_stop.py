#!/usr/bin/env python3
"""Verify finite authored MD1/D8/D15 and MD2/D8 STOP against pinned ASAP.

Usage: ASAP_DIRECTORY MPT_OBX FIXTURE_DIRECTORY NEW_OUTPUT_DIRECTORY.
Generate active.md1/md2/d8/d15 with export_atari8_mpt_dispatch_fixture.c.
Raw cycles remain different; no hardware timing or cross-renderer PCM claim.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def expected_frames(end_cycle, clock='pal'):
    """Complete 8-kHz frames after three hardware INIT frames; no fitting."""
    if clock not in ('pal', 'ntsc'):
        raise ValueError('unknown clock')
    origin=3*(262 if clock=='ntsc' else 312)*114
    if end_cycle<origin:
        raise ValueError('STOP precedes output origin')
    return (end_cycle-origin)*8000*(2 if clock=='ntsc' else 1)//(3579545 if clock=='ntsc' else 1773447)


def boundary(native, reference, mode):
    def row(text):
        rows = [list(map(int, line.split()[1:])) for line in text.splitlines()
                if line.startswith('END ')]
        if len(rows) != 1:
            raise ValueError('expected one observed natural STOP boundary')
        return rows[0]
    n, r = row(native), row(reference)
    if len(n) != 13 or len(r) != 10:
        raise ValueError('unexpected STOP schema')
    expected_pc = 0xd07 if mode == 1 else 0xd74
    # PC/A/X/Y/P/SP/mode/calls and the return target must agree. Keep the
    # different raw times; never align or reinterpret them as equivalent.
    if n[1:9] != r[1:9] or n[1] != expected_pc or n[6:8] != [255, 0]:
        raise ValueError('independent STOP register/stack boundary differs')
    if n[9:13] != [1, 1, 0, 1] or r[9] != 1 or not 1 < n[8] < 64:
        raise ValueError('not STOP before the unframed outer RTS')
    return {'native': n, 'asap': r, 'boundary_registers_match': True,
            'native_stops_before_outer_RTS': True,
            'hypothetical_RTS_target': 1, 'timing_accepted': False}


def boundary_observation(native, reference, mode):
    """Keep a complete mismatching observation without accepting it."""
    try:
        return boundary(native,reference,mode)
    except ValueError as error:
        rows=[]
        for text,width in ((native,13),(reference,10)):
            found=[list(map(int,line.split()[1:])) for line in text.splitlines() if line.startswith('END ')]
            if len(found)!=1 or len(found[0])!=width:
                raise ValueError('incomplete STOP observation') from error
            rows.append(found[0])
        n,r=rows
        fields=('pc','a','x','y','p','sp','mode','calls')
        return {'native':n,'asap':r,'boundary_registers_match':False,
                'different_fields':[key for key,a,b in zip(fields,n[1:9],r[1:9]) if a!=b],
                'native_stops_before_outer_RTS':n[1]==(0xd07 if mode==1 else 0xd74) and n[6:8]==[255,0] and n[9:13]==[1,1,0,1],
                'hypothetical_RTS_target':n[12],'timing_accepted':False,
                'acceptance_error':str(error)}


NATIVE_RECORDING = '#include <stdio.h>\n#include <stdbool.h>\nextern bool audit_recording;\n'
BRIDGE = r'''
static int load(const ASAPFileLoader *self,const char *path,uint8_t *buffer,int length)
{(void)self;FILE *f=fopen(path,"rb");if(!f)return -1;int n=(int)fread(buffer,1,(size_t)length,f);int bad=ferror(f);if(fclose(f)||bad)return -1;return n;}
int main(int argc,char **argv)
{
 if(argc!=3)return 2;const ASAPFileLoaderVtbl vtbl={load};const ASAPFileLoader loader={&vtbl};
 ASAP *s=ASAP_New();if(!s)return 3;audit_trace=stderr;
 if(!ASAP_LoadFiles(s,argv[1],&loader)||!ASAP_PlaySong(s,0,2000)){ASAP_Delete(s);return 4;}
 audit_phase=1;FILE *f=fopen(argv[2],"wb");if(!f){ASAP_Delete(s);return 5;}
 uint8_t pcm[16384];int n;
 while((n=ASAP_Generate(s,pcm,sizeof pcm,ASAPSampleFormat_S16_L_E))>0)
  if(fwrite(pcm,1,(size_t)n,f)!=(size_t)n){fclose(f);ASAP_Delete(s);return 6;}
 if(fclose(f)){ASAP_Delete(s);return 7;}ASAP_Delete(s);return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('asap', 'player', 'fixtures', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--clock', choices=('pal','ntsc'), default='pal',
                        help='NTSC uses an explicit forced ASAP configuration, not raw-format conversion acceptance')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    args.asap, args.player, args.fixtures, out = (p.resolve() for p in
        (args.asap, args.player, args.fixtures, args.output))
    build = runpy.run_path(str(root/'tests/probe_atari8_mpt_dispatch_admissions.py'), run_name='audit_import')
    writes = runpy.run_path(str(root/'tests/probe_atari8_asap_writes.py'), run_name='audit_import')
    replace = build['replace_once']
    original = (args.asap/'asap.c').read_bytes()
    # Validate the external source before creating output or compiling.
    writes['instrument'](original, '', False)
    out.mkdir(parents=True, exist_ok=False)
    pins = {str(p): sha(p) for d in ('src', 'include') for p in (root/d).rglob('*') if p.is_file()}
    pins.update({str(p): sha(p) for p in (Path(__file__), root/'tests/probe_atari8_mpt_stop.c',
        root/'tests/probe_atari8_mpt_dispatch_admissions.py', root/'tests/probe_atari8_asap_writes.py',
        args.asap/'asap.c', args.asap/'asap.h', args.player,
        *(args.fixtures/f'active.{suffix}' for suffix in ('md1', 'md2', 'd8', 'd15')))})
    (out/'inputs.json').write_text(json.dumps(pins, indent=2)+'\n')
    frozen = out/'root'
    for directory in ('src', 'include'):
        shutil.copytree(root/directory, frozen/directory)
    src = frozen/'src/decoders/retro/atari8'
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
    commands = []

    def run(command, name, pcm=None, cwd=None):
        command = list(map(str, command))
        with (out/(name+'.log')).open('wb') as err:
            if pcm:
                with (out/pcm).open('wb') as dst:
                    result = subprocess.run(command, env=env, stdout=dst, stderr=err, cwd=cwd)
            else:
                result = subprocess.run(command, env=env, stdout=err, stderr=subprocess.STDOUT, cwd=cwd)
        commands.append({'command': command, 'cwd': str(cwd or root), 'exit': result.returncode})
        (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
        result.check_returncode()

    cc = os.environ.get('CC', 'cc')
    flags = ['-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
             '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-no-pie',
             '-I'+str(frozen/'include'), '-I'+str(src)]
    common = out/'common'; common.mkdir()
    run([cc, *flags, '-c', *(src/f'atari8_{n}.c' for n in build['NAMES'] if n != 'mpt_pcm')],
        'common-build', cwd=common)
    for kernel in build['KERNELS']:
        run([os.environ.get('NASM', 'nasm'), '-f', 'elf64', src/f'sauti_{kernel}.asm', '-o', common/f'{kernel}.o'],
            kernel+'-build')
    streams = []
    for mode in (1, 2):
        text = NATIVE_RECORDING+(src/f'atari8_mpt_md{mode}_stream.c').read_text()
        anchor = '        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);'
        text = replace(text, anchor,
            '        if(audit_recording)fprintf(stderr,"P 1 %llu %u\\n",(unsigned long long)startup.first_service,startup.pending.pc);\n'+anchor)
        sequence = 'sequence' if mode == 1 else 'control.sequence'
        anchor = f'            r=atari8_mpt_md{mode}_run_next('
        text = replace(text, anchor,
            f'            if(audit_recording&&!next.run.music_stopped&&next.run.sampler.cycle>=next.run.next_play)fprintf(stderr,"P %llu %llu %u\\n",(unsigned long long)next.player.{sequence}.calls+1u,(unsigned long long)next.run.sampler.cycle,next.run.sampler.pc);\n'+anchor)
        text = replace(text, '            if(r==ATARI8_MPT_EOF){next.eof=true;*p=next;break;}',
            '            if(r==ATARI8_MPT_EOF){\n'
            f'                if(audit_recording)fprintf(stderr,"END %llu %u %u %u %u %u %u %u %llu %u %u %u %u\\n",(unsigned long long)next.run.sampler.cycle,next.run.sampler.pc,next.run.sampler.a,next.run.sampler.x,next.run.sampler.y,next.run.sampler.flags,next.stack.sp,next.run.sampler.mode,(unsigned long long)next.player.{sequence}.calls,next.player.{sequence}.end_reason,next.run.music_stopped,next.run.sampler.returned,(unsigned)((next.stack.bytes[(next.stack.sp+1u)&255u]|(unsigned)next.stack.bytes[(next.stack.sp+2u)&255u]<<8)+1u));\n'
            '                next.eof=true;*p=next;break;}')
        path = out/f'md{mode}-observed.c'; path.write_text(text); streams.append(path)
    text = NATIVE_RECORDING+(src/'atari8_mpt_pcm.c').read_text()
    anchor = '        (void)atari8_core_write(&s->core,e->address,e->value);'
    text = replace(text, anchor, '        if(audit_recording)fprintf(stderr,"W %llu %u %u\\n",(unsigned long long)e->cycle,e->address,e->value);\n'+anchor)
    path = out/'pcm-observed.c'; path.write_text(text)
    run([cc, *flags, root/'tests/probe_atari8_mpt_stop.c', *streams, path,
         *sorted(common.glob('*.o')), '-lm', '-o', out/'native'], 'native-build')
    run([cc, *flags, root/'tests/probe_atari8_mpt_stop.c',
         src/'atari8_mpt_md1_stream.c', src/'atari8_mpt_md2_stream.c', src/'atari8_mpt_pcm.c',
         *sorted(common.glob('*.o')), '-lm', '-o', out/'native-plain'], 'native-plain-build')
    for kind in ('hooked', 'plain'):
        bridge=BRIDGE
        if args.clock=='ntsc':
            bridge=replace(bridge,
                'if(!ASAP_LoadFiles(s,argv[1],&loader)||!ASAP_PlaySong(s,0,2000)){ASAP_Delete(s);return 4;}',
                'if(!ASAP_LoadFiles(s,argv[1],&loader)){ASAP_Delete(s);return 4;}\n'
                ' /* CanSetNtsc is false for raw MD1/MD2: forced diagnostic only. */\n'
                ' ASAPInfo_SetNtsc(&s->moduleInfo,true);\n'
                ' if(!ASAP_PlaySong(s,0,2000)){ASAP_Delete(s);return 4;}')
        text = writes['instrument'](original, bridge, kind == 'hooked')
        if kind == 'hooked':
            anchor = '\t\tint data = self->memory[self->pc++];'
            text = replace(text, anchor, r'''        if(audit_trace&&audit_phase==1){
            int player=self->asap->moduleInfo.player;
            int outer=player+(self->asap->moduleInfo.type==ASAPModuleType_MD1?0x807:0x874);
            if(self->pc==outer&&self->memory[player+0x91b]==0){
                fprintf(audit_trace,"END %lld %u %u %u %u %u %u %u %u %u\n",audit_base+self->cycle,self->pc,self->a,self->x,self->y,0x20|self->vdi|self->c|((self->nz|self->nz>>1)&0x80)|((self->nz&255)==0?2:0),self->s,self->memory[player+0x91b],audit_call,(unsigned)((self->memory[0x100+((self->s+1)&255)]|(unsigned)self->memory[0x100+((self->s+2)&255)]<<8)+1));
                audit_trace=NULL;
            }
        }
'''+anchor)
        path = out/f'asap-{kind}.c'; path.write_text(text)
        run([cc, '-std=gnu99', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
             '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(args.asap), path, '-lm', '-o', out/f'asap-{kind}'],
            f'asap-{kind}-build')
    report = {'profiles': {}, 'clock':args.clock,
              'frame_origin':3*(262 if args.clock=='ntsc' else 312)*114,
              'reference_clock_configuration':'forced diagnostic, CanSetNtsc=false for raw MD1/MD2' if args.clock=='ntsc' else 'default PAL',
              'scope': 'authored '+args.clock.upper()+' STOP, not hardware timing or cross-renderer PCM'}
    for profile, mode in (('d15', 1), ('d8', 1), ('d8', 2)):
        tag = f'md{mode}-{profile}'
        inputs = out/tag; inputs.mkdir()
        for suffix in (f'md{mode}', profile):
            shutil.copyfile(args.fixtures/f'active.{suffix}', inputs/f'input.{suffix}')
        music, bank = inputs/f'input.md{mode}', inputs/f'input.{profile}'
        run([out/'native', mode, args.player, music, bank, 64, *([profile] if mode == 1 else []), *(['--ntsc'] if args.clock=='ntsc' else [])],
            'native-'+tag, 'native-'+tag+'.pcm')
        run([out/'native-plain', mode, args.player, music, bank, 64, *([profile] if mode == 1 else []), *(['--ntsc'] if args.clock=='ntsc' else [])],
            'native-plain-'+tag, 'native-plain-'+tag+'.pcm')
        if (out/f'native-{tag}.pcm').read_bytes() != (out/f'native-plain-{tag}.pcm').read_bytes():
            raise ValueError('native observer changed PCM')
        for kind in ('hooked', 'plain'):
            run([out/f'asap-{kind}', music, out/f'asap-{kind}-{tag}.pcm'], f'asap-{kind}-{tag}')
        pcm = (out/f'asap-hooked-{tag}.pcm').read_bytes()
        if len(pcm) != 176400 or pcm != (out/f'asap-plain-{tag}.pcm').read_bytes():
            raise ValueError('ASAP observer changed or truncated PCM')
        result = boundary_observation((out/f'native-{tag}.log').read_text(), (out/f'asap-hooked-{tag}.log').read_text(), mode)
        frames = (out/f'native-{tag}.pcm').stat().st_size//4
        if frames != expected_frames(result['native'][0], args.clock):
            raise ValueError('native EOF PCM does not cover its complete cycle interval')
        result.update(native_PCM_frames=frames, ASAP_observer_PCM_transparent=True,
                      native_observer_PCM_transparent=True,
                      EOF_seek_reset_contracts_pass=True)
        report['profiles'][tag] = result
        (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    if any(sha(Path(p)) != value for p, value in pins.items()):
        raise ValueError('input changed during audit')
    report['artifacts_sha256'] = {p.name: sha(p) for p in out.iterdir() if p.is_file() and p.name!='report.json'}
    report['all_boundary_registers_match']=all(p['boundary_registers_match'] for p in report['profiles'].values())
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if not report['all_boundary_registers_match']:
        print('DIFFERENCES: STOP observations preserved; independent CPU register/stack acceptance failed.')
        raise SystemExit(1)
    print('PASS: three natural STOP boundaries match independent CPU registers/stack; raw times remain different.')


if __name__ == '__main__':
    main()
