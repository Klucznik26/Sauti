#!/usr/bin/env python3
"""Diagnose PAL/NTSC framed MD1/D8/D15 and MD2/D8 admissions against pinned ASAP.

External inputs are not bundled. Differences are reported, not fitted away or
accepted as equivalent. Each observer must leave its own engine's PCM intact.
This compares admission state, not independent PCM or hardware bus timing.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess


NAMES = '''mpt mpt_sequence mpt_envelope mpt_instrument mpt_engine mpt_control_clock
mpt_resident mpt_instrument_clock mpt_play_pcm mpt_init mpt_pcm mpt_md1 mpt_md1_player
mpt_md1_play_pcm mpt_md2_melody mpt_md2_drum mpt_md2_sampler mpt_md2_control
mpt_md2_player mpt_md2_play_pcm mpt_md1_exec mpt_md1_run mpt_md1_stack
mpt_md1_resident mpt_load mpt_md2_pcm mpt_md2_exec mpt_md2_run mpt_md2_memory
mpt_md2_stack mpt_md2_resident core pokey pcm'''.split()
KERNELS = 'mpt_order mpt_pattern mpt_modulate mpt_envelope mpt_relocate atari8_cpu_clocks'.split()
STATE = '''
static unsigned startup_seen;
static bool startup_stack_bad;
static unsigned startup_init_cycles, startup_frame_origin, startup_elapsed;
'''
NATIVE_OBSERVER = '''#include <stdio.h>
static unsigned admission_seen;
static void admission(unsigned pc,unsigned a,unsigned x,unsigned y,unsigned flags,unsigned sp,unsigned mode,unsigned long long deadline,unsigned long long cycle){
 fprintf(stderr,"ADMISSION %u %u %u %u %u %u %u %u %llu %llu\\n",admission_seen++,pc,a,x,y,flags,sp,mode,deadline,cycle);
}
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'ambiguous observation anchor: {old!r}')
    return text.replace(old, new)


def compare(native, reference, calls, frame_cycles=35568):
    """Keep raw cycle values and all fields; never shift or fit either trace."""
    n = [list(map(int, row.split()[1:])) for row in native.splitlines()
         if row.startswith('ADMISSION ')]
    r = [list(map(int, row.split())) for row in reference.splitlines()]
    if len(n) != calls or len(r) != calls:
        raise ValueError('incomplete admission trace')
    fields = ('index', 'pc', 'a', 'x', 'y', 'p', 'sp', 'mode', 'deadline', 'cycle')
    pairs = []
    for i, (a, raw) in enumerate(zip(n, r)):
        if len(a) != 10 or len(raw) != 16:
            raise ValueError('unexpected trace schema')
        b = [raw[j] for j in (0, 1, 2, 15, 7, 8, 3, 4, 13, 14)]
        if a[0] != i or b[0] != i or a[8] != i*frame_cycles or b[8] != i*frame_cycles:
            raise ValueError('PLAY deadlines no longer anchored to frame origin')
        pairs.append({'index': i, 'native': dict(zip(fields, a)),
                      'asap': dict(zip(fields, b)),
                      'different_fields': [key for key, x, y in zip(fields, a, b) if x != y]})
    if pairs[0]['different_fields']:
        raise ValueError('cold first admission differs')
    return {'admissions': calls, 'deadlines_equal': True,
            'equal_admission_states': sum(not p['different_fields'] for p in pairs),
            'first_difference': next((p for p in pairs if p['different_fields']), None),
            'pairs': pairs, 'equivalence_accepted': False}


def instruction_summary(native, reference, mode):
    """Ordered diagnostic observations, with raw clocks and no time fitting.

    Only the declared MPT 2.4 sampler code is selected; PLAY/INIT/wrapper
    instructions remain in the raw ASAP trace. Unequal tail counts are kept.
    """
    def rows(text, tag):
        return [list(map(int, line.split()[1:])) for line in text.splitlines()
                if line.startswith(tag+' ')]

    n = rows(native, 'S')
    # MPT 2.4 at $0500: MD1 J7 and its internal subroutine; MD2 K2..K8.
    first, low, high = (0xc80, 0xc63, 0xd07) if mode == 1 else (0xd2d, 0xd2d, 0xda5)
    r = [row for row in rows(reference, 'I') if low <= row[1] <= high]
    if not n or not r or n[0][1] != first:
        raise ValueError('missing canonical sampler entry')
    start = next((i for i, row in enumerate(r) if row[1] == first), None)
    if start is None:
        raise ValueError('missing independent sampler entry')
    r = r[start:]

    def difference(a, b, omit_time=False):
        offset = 1 if omit_time else 0
        return next(({'index': i, 'native': x, 'asap': y}
                     for i, (x, y) in enumerate(zip(a, b)) if x[offset:] != y[offset:]), None)

    nw, rw = rows(native, 'W'), rows(reference, 'W')
    if not nw or not rw:
        raise ValueError('missing POKEY writes')
    return {'native_sampler_boundaries': len(n), 'asap_sampler_boundaries': len(r),
            'first_sampler_state_difference': difference(n, r, True),
            'first_sampler_time_or_state_difference': difference(n, r),
            'native_pokey_writes': len(nw), 'asap_pokey_writes': len(rw),
            'first_pokey_address_or_value_difference': difference(nw, rw, True),
            'first_pokey_time_or_value_difference': difference(nw, rw),
            'raw_tail_counts_preserved': True, 'equivalence_accepted': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('asap', 'player', 'md1', 'd15', 'md2', 'd8', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--clock', choices=('pal', 'ntsc'), default='pal')
    parser.add_argument('--calls', type=int, default=64, choices=range(8, 65), metavar='8..64')
    parser.add_argument('--md1-bank', choices=('d8', 'd15'), default='d15',
                        help='explicit MD1 bank variant; fourth positional path supplies its bytes')
    parser.add_argument('--trace-frames', type=int, choices=range(1, 9), metavar='1..8',
                        help='add sampler/instruction/I/O/write traces through this many playback frames; includes INIT writes')
    args = parser.parse_args()
    frame_cycles = (262 if args.clock == 'ntsc' else 312)*114
    frame_origin = 3*frame_cycles
    root = Path(__file__).resolve().parents[1]
    out = args.output.resolve()
    external = {name: getattr(args, name).resolve() for name in ('asap', 'player', 'md1', 'd15', 'md2', 'd8')}
    observer = runpy.run_path(str(root/'tests/probe_atari8_mpt_asap_startup.py'), run_name='audit_import')
    original = (external['asap']/'asap.c').read_bytes()
    if hashlib.sha256(original).hexdigest() != observer['SOURCE_SHA256']:
        raise ValueError('unreviewed ASAP source')
    out.mkdir(parents=True, exist_ok=False)
    commands = []
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')

    def run(command, log, stdout=None, cwd=None):
        command = list(map(str, command))
        with (out/log).open('wb') as err:
            if stdout is None:
                result = subprocess.run(command, env=env, cwd=cwd, stdout=err, stderr=subprocess.STDOUT)
            else:
                with (out/stdout).open('wb') as dst:
                    result = subprocess.run(command, env=env, cwd=cwd, stdout=dst, stderr=err)
        commands.append({'command': command, 'cwd': str(cwd or root), 'exit': result.returncode})
        (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
        result.check_returncode()

    pins = {str(p): sha(p) for d in ('src', 'include') for p in (root/d).rglob('*') if p.is_file()}
    pins.update({str(p): sha(p) for p in (Path(__file__), root/'tests/probe_atari8_mpt_dispatch_admissions.c',
                root/'tests/probe_atari8_mpt_asap_startup.py', external['asap']/'asap.c', external['asap']/'asap.h',
                *(external[k] for k in ('player', 'md1', 'd15', 'md2', 'd8')))})
    (out/'inputs.json').write_text(json.dumps(pins, indent=2)+'\n')
    # Give ASAP's sidecar loader the exact bank supplied to the native stream.
    # Separate directories prevent accidental D8 preference for the MD1 case.
    for mode, suffix in ((1, args.md1_bank), (2, 'd8')):
        directory = out/f'input-md{mode}'; directory.mkdir()
        bank_key = 'd15' if mode == 1 else 'd8'
        for key, extension in ((f'md{mode}', f'md{mode}'), (bank_key, suffix)):
            path = directory/f'input.{extension}'
            shutil.copyfile(external[key], path)
            external[key] = path
    frozen = out/'root'
    for directory in ('src', 'include'):
        shutil.copytree(root/directory, frozen/directory)
    src = frozen/'src/decoders/retro/atari8'
    cc = os.environ.get('CC', 'cc')
    flags = ['-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
             '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-no-pie',
             '-I'+str(frozen/'include'), '-I'+str(src)]
    common = out/'common'; common.mkdir()
    run([cc, *flags, '-c', *(src/f'atari8_{n}.c' for n in NAMES)], 'common-build.log', cwd=common)
    for kernel in KERNELS:
        run([os.environ.get('NASM', 'nasm'), '-f', 'elf64', src/f'sauti_{kernel}.asm', '-o', common/f'{kernel}.o'],
            f'{kernel}-build.log')
    objects = sorted(common.glob('*.o'))
    trace_limit = frame_origin + args.trace_frames*frame_cycles if args.trace_frames else None
    for kind in ('hooked', 'plain'):
        streams = []
        for mode in (1, 2):
            text = (src/f'atari8_mpt_md{mode}_stream.c').read_text()
            if kind == 'hooked':
                text = replace_once(text, '        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);',
                    f'        admission(startup.pending.pc,startup.pending.a,startup.pending.x,startup.pending.y,startup.pending.flags,startup.stack.sp,0,0,startup.first_service-{frame_origin}u);\n'
                    '        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);')
                sequence = 'sequence' if mode == 1 else 'control.sequence'
                anchor = f'            r=atari8_mpt_md{mode}_run_next('
                text = replace_once(text, anchor,
                    f'            if(next.player.{sequence}.calls<s->config.call_limit&&!next.run.music_stopped&&next.run.sampler.cycle>=next.run.next_play)\n'
                    f'                admission(next.run.sampler.pc,next.run.sampler.a,next.run.sampler.x,next.run.sampler.y,next.run.sampler.flags,next.stack.sp,next.run.sampler.mode,next.run.next_play-{frame_origin}u,next.run.sampler.cycle-{frame_origin}u);\n'+anchor)
                if trace_limit:
                    text = replace_once(text, anchor,
                        f'            if(next.run.sampler.cycle<{trace_limit}u&&(next.run.music_stopped||next.run.sampler.cycle<next.run.next_play))\n'
                        '                fprintf(stderr,"S %llu %u %u %u %u %u %u\\n",(unsigned long long)next.run.sampler.cycle,next.run.sampler.pc,next.run.sampler.a,next.run.sampler.x,next.run.sampler.y,next.run.sampler.flags,next.stack.sp);\n'+anchor)
                    if mode == 1:
                        text = replace_once(text, '        return atari8_core_read(&core,address,out);',
                            '        bool accepted=atari8_core_read(&core,address,out);\n'
                            f'        if(accepted&&cycle<{trace_limit}u)fprintf(stderr,"D %llu %u %u\\n",(unsigned long long)cycle,address,*out);\n'
                            '        return accepted;')
                text = NATIVE_OBSERVER + text
            path = out/f'md{mode}-{kind}.c'; path.write_text(text); streams.append(path)
        linked_objects = objects
        if kind == 'hooked' and trace_limit:
            text = (src/'atari8_mpt_pcm.c').read_text()
            anchor = '        (void)atari8_core_write(&s->core,e->address,e->value);'
            text = replace_once(text, anchor,
                f'        if(e->cycle<{trace_limit}u)fprintf(stderr,"W %llu %u %u\\n",(unsigned long long)e->cycle,e->address,e->value);\n'+anchor)
            path = out/'pcm-hooked.c'; path.write_text('#include <stdio.h>\n'+text); streams.append(path)
            text = (src/'atari8_mpt_md2_run.c').read_text()
            text = replace_once(text, '        if(atari8_core_read(&core,address,value))return true;',
                '        if(atari8_core_read(&core,address,value)){\n'
                f'            if(cycle<{trace_limit}u)fprintf(stderr,"D %llu %u %u\\n",(unsigned long long)cycle,address,*value);\n'
                '            return true;\n        }')
            path = out/'md2-run-hooked.c'; path.write_text('#include <stdio.h>\n'+text); streams.append(path)
            linked_objects = [p for p in objects if p.name not in ('atari8_mpt_pcm.o', 'atari8_mpt_md2_run.o')]
        run([cc, *flags, root/'tests/probe_atari8_mpt_dispatch_admissions.c', *streams, *linked_objects, '-lm', '-o', out/f'native-{kind}'],
            f'native-{kind}-build.log')

    # Keep the existing default eight-admission tool unchanged. This bridge
    # generates a fixed two-second PCM window even in the unobserved control.
    runner = observer['RUNNER'].replace('if (argc != 2)', 'if (argc != 3)').replace('ASAP_PlaySong(s, 0, 1000)', 'ASAP_PlaySong(s, 0, 2000)')
    if args.clock == 'ntsc':
        runner = replace_once(runner, 'if (!ASAP_LoadFiles(s, argv[1], &loader) || !ASAP_PlaySong(s, 0, 2000)) {',
            'if (!ASAP_LoadFiles(s, argv[1], &loader)) { ASAP_Delete(s); return 4; }\n'
            '    ASAPInfo_SetNtsc(&s->moduleInfo, true);\n'
            '    if (!ASAP_PlaySong(s, 0, 2000)) {')
    begin = runner.index('    uint8_t pcm[16384];'); end = runner.index('    int result =', begin)
    runner = runner[:begin]+'''    FILE *raw=fopen(argv[2],"wb");
    if(!raw){ASAP_Delete(s);return 7;}
    uint8_t pcm[16384];int got;
    while((got=ASAP_Generate(s,pcm,sizeof pcm,ASAPSampleFormat_S16_L_E))>0)
        if(fwrite(pcm,1,(size_t)got,raw)!=(size_t)got){fclose(raw);ASAP_Delete(s);return 8;}
    if(fclose(raw)){ASAP_Delete(s);return 9;}
'''+runner[end:]
    hook = observer['OBSERVER'].replace('startup_seen < 8', f'startup_seen < {args.calls}')
    hook = replace_once(hook, '%u %u\\n", startup_seen', '%u %u %u\\n", startup_seen')
    hook = replace_once(hook, 'startup_frame_origin + self->cpu.cycle);', 'startup_frame_origin + self->cpu.cycle, self->cpu.x);')
    base = replace_once(original.decode(), '#include "asap.h"', '#include "asap.h"\n'+STATE)
    base = replace_once(base, 'static void ASAP_Do6502Cycles(ASAP *self, int cycles)\n{',
        'static void ASAP_Do6502Cycles(ASAP *self, int cycles)\n{\n'
        '\tif (self->nextPlayerCycle == 0x800000) startup_init_cycles += (unsigned)cycles;\n'
        '\telse { startup_frame_origin = startup_elapsed; startup_elapsed += (unsigned)cycles; }')
    if trace_limit:
        base = replace_once(base, 'static unsigned startup_seen;', 'static long long audit_frame_base;\nstatic unsigned startup_seen;')
        base = replace_once(base, '\tself->cpu.cycle -= cycles;', '\taudit_frame_base += cycles;\n\tself->cpu.cycle -= cycles;')
        base = replace_once(base, '\t\tint data = self->memory[self->pc++];',
            f'        if(audit_frame_base+self->cycle>={frame_origin} && audit_frame_base+self->cycle<{trace_limit})\n'
            '            fprintf(stderr,"I %lld %u %u %u %u %u %u\\n",audit_frame_base+self->cycle,self->pc,self->a,self->x,self->y,0x20 | self->vdi | self->c | ((self->nz | self->nz >> 1) & 0x80) | ((self->nz & 255) == 0 ? 2 : 0),self->s);\n'
            '\t\tint data = self->memory[self->pc++];')
        anchor = 'static int PokeyPair_Poke(PokeyPair *self, int addr, int data, int cycle)\n{'
        base = replace_once(base, anchor, anchor+
            f'\n if(audit_frame_base+cycle<{trace_limit})fprintf(stderr,"W %lld %u %u\\n",audit_frame_base+cycle,addr,data);\n')
        base = replace_once(base, '\t\tif (cycle - self->nextScanlineCycle < 50)\n\t\t\tself->cpu.cycle = cycle += 9;',
            '\t\tif (cycle - self->nextScanlineCycle < 50) {\n'
            f'            if(audit_frame_base+cycle<{trace_limit})fprintf(stderr,"R %lld %u\\n",audit_frame_base+cycle,self->cpu.pc);\n'
            '\t\t\tself->cpu.cycle = cycle += 9;\n        }')
        base = replace_once(base, 'static int ASAP_PeekHardware(const ASAP *self, int addr)\n{',
            'static int Audit_PeekHardware(const ASAP *self, int addr)\n{')
        anchor = 'static void ASAP_PokeHardware(ASAP *self, int addr, int data)\n{'
        base = replace_once(base, anchor,
            'static int ASAP_PeekHardware(const ASAP *self, int addr)\n{\n'
            '    int value=Audit_PeekHardware(self,addr);\n'
            f'    if(audit_frame_base+self->cpu.cycle>={frame_origin} && audit_frame_base+self->cpu.cycle<{trace_limit})\n'
            '        fprintf(stderr,"D %lld %u %u\\n",audit_frame_base+self->cpu.cycle,addr,value);\n'
            '    return value;\n}\n\n'+anchor)
    for kind in ('hooked', 'plain'):
        path = out/f'asap-{kind}.c'
        plain = replace_once(original.decode(), '#include "asap.h"', '#include "asap.h"\n'+STATE)
        path.write_text((replace_once(base, observer['ANCHOR'], hook) if kind == 'hooked' else plain)+runner)
        run([cc, '-std=gnu99', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
             '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(external['asap']), path, '-lm', '-o', out/f'asap-{kind}'],
            f'asap-{kind}-build.log')
        for mode in (1, 2):
            run([out/f'native-{kind}', mode, external['player'], external[f'md{mode}'], external['d15' if mode == 1 else 'd8'], args.calls,
                 *([args.md1_bank] if mode == 1 else []), *(['--ntsc'] if args.clock == 'ntsc' else [])],
                f'native-{kind}-md{mode}.txt', f'native-{kind}-md{mode}.pcm')
            run([out/f'asap-{kind}', external[f'md{mode}'], out/f'asap-{kind}-md{mode}.pcm'],
                f'asap-{kind}-md{mode}.err', f'asap-{kind}-md{mode}.txt')
    report = {'scope': f'two {args.clock.upper()} inputs, cold song zero, 8 kHz native; admission diagnostics only', 'clock': args.clock, 'frame_cycles': frame_cycles, 'frame_origin': frame_origin,
              'md1_bank_variant': args.md1_bank, 'formats': {}}
    for mode in (1, 2):
        sizes = {}
        for engine in ('native', 'asap'):
            pcm = (out/f'{engine}-hooked-md{mode}.pcm').read_bytes()
            if not pcm or pcm != (out/f'{engine}-plain-md{mode}.pcm').read_bytes():
                raise ValueError(f'{engine} MD{mode}: observer changed PCM')
            if len(pcm) % (4 if engine == 'native' else 2) or (engine == 'asap' and len(pcm) != 176400):
                raise ValueError(f'{engine} MD{mode}: incomplete PCM control')
            sizes[engine] = len(pcm)
        report['formats'][f'md{mode}'] = compare((out/f'native-hooked-md{mode}.txt').read_text(),
                                                  (out/f'asap-hooked-md{mode}.txt').read_text(), args.calls, frame_cycles)
        report['formats'][f'md{mode}']['observer_pcm_bytes'] = sizes
        if trace_limit:
            report['formats'][f'md{mode}']['instruction_trace'] = instruction_summary(
                (out/f'native-hooked-md{mode}.txt').read_text(),
                (out/f'asap-hooked-md{mode}.err').read_text(), mode)
    report['trace_playback_frames'] = args.trace_frames
    if any(sha(Path(p)) != value for p, value in pins.items()):
        raise ValueError('input changed during audit')
    report['observers_pcm_transparent'] = True
    report['artifacts_sha256'] = {p.name: sha(p) for p in out.iterdir() if p.is_file()}
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print('Captured diagnostics; each observer preserves its engine PCM. See report.json for differences; no equivalence claim.')


if __name__ == '__main__':
    main()
