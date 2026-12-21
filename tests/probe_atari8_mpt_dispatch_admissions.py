#!/usr/bin/env python3
"""Diagnose PAL framed MD1/D15 and MD2/D8 admissions against pinned ASAP.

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


def compare(native, reference, calls):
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
        if a[0] != i or b[0] != i or a[8] != i*35568 or b[8] != i*35568:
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('asap', 'player', 'md1', 'd15', 'md2', 'd8', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--calls', type=int, default=64, choices=range(8, 65), metavar='8..64')
    args = parser.parse_args()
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
    for mode, suffix in ((1, 'd15'), (2, 'd8')):
        directory = out/f'input-md{mode}'; directory.mkdir()
        for key in (f'md{mode}', suffix):
            path = directory/f'input.{key}'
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
    for kind in ('hooked', 'plain'):
        streams = []
        for mode in (1, 2):
            text = (src/f'atari8_mpt_md{mode}_stream.c').read_text()
            if kind == 'hooked':
                text = replace_once(text, '        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);',
                    '        admission(startup.pending.pc,startup.pending.a,startup.pending.x,startup.pending.y,startup.pending.flags,startup.stack.sp,0,0,startup.first_service-106704u);\n'
                    '        r=atari8_mpt_startup_first_queue(&startup,&bass,&first);')
                sequence = 'sequence' if mode == 1 else 'control.sequence'
                anchor = f'            r=atari8_mpt_md{mode}_run_next('
                text = replace_once(text, anchor,
                    f'            if(next.player.{sequence}.calls<s->config.call_limit&&!next.run.music_stopped&&next.run.sampler.cycle>=next.run.next_play)\n'
                    '                admission(next.run.sampler.pc,next.run.sampler.a,next.run.sampler.x,next.run.sampler.y,next.run.sampler.flags,next.stack.sp,next.run.sampler.mode,next.run.next_play-106704u,next.run.sampler.cycle-106704u);\n'+anchor)
                text = NATIVE_OBSERVER + text
            path = out/f'md{mode}-{kind}.c'; path.write_text(text); streams.append(path)
        run([cc, *flags, root/'tests/probe_atari8_mpt_dispatch_admissions.c', *streams, *objects, '-lm', '-o', out/f'native-{kind}'],
            f'native-{kind}-build.log')

    # Keep the existing default eight-admission tool unchanged. This bridge
    # generates a fixed two-second PCM window even in the unobserved control.
    runner = observer['RUNNER'].replace('if (argc != 2)', 'if (argc != 3)').replace('ASAP_PlaySong(s, 0, 1000)', 'ASAP_PlaySong(s, 0, 2000)')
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
    for kind in ('hooked', 'plain'):
        path = out/f'asap-{kind}.c'
        plain = replace_once(original.decode(), '#include "asap.h"', '#include "asap.h"\n'+STATE)
        path.write_text((replace_once(base, observer['ANCHOR'], hook) if kind == 'hooked' else plain)+runner)
        run([cc, '-std=gnu99', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
             '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(external['asap']), path, '-lm', '-o', out/f'asap-{kind}'],
            f'asap-{kind}-build.log')
        for mode in (1, 2):
            run([out/f'native-{kind}', mode, external['player'], external[f'md{mode}'], external['d15' if mode == 1 else 'd8'], args.calls],
                f'native-{kind}-md{mode}.txt', f'native-{kind}-md{mode}.pcm')
            run([out/f'asap-{kind}', external[f'md{mode}'], out/f'asap-{kind}-md{mode}.pcm'],
                f'asap-{kind}-md{mode}.err', f'asap-{kind}-md{mode}.txt')
    report = {'scope': 'two PAL inputs, cold song zero, 8 kHz native; admission diagnostics only', 'formats': {}}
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
                                                  (out/f'asap-hooked-md{mode}.txt').read_text(), args.calls)
        report['formats'][f'md{mode}']['observer_pcm_bytes'] = sizes
    if any(sha(Path(p)) != value for p, value in pins.items()):
        raise ValueError('input changed during audit')
    report['observers_pcm_transparent'] = True
    report['artifacts_sha256'] = {p.name: sha(p) for p in out.iterdir() if p.is_file()}
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print('Captured diagnostics; each observer preserves its engine PCM. See report.json for differences; no equivalence claim.')


if __name__ == '__main__':
    main()
