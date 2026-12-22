#!/usr/bin/env python3
"""Check the v2 SDK fixture's three entries with the original ASAP player.

ASAP receives the equivalent v1 first segment and checks its discovered
entry lines independently. Native receives the v2 file and explicit lines.
NTSC is an explicit forced configuration of the v1 reference, not a claim
that ASAP implements RMX1. Logical registers only: no PCM/timing/EOF score.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
from probe_atari8_rmt_instrument_matrix import PINS, register_rows

EXPORT = r'''
#include "rmt_v2_song_fixture.h"
#include <stdlib.h>
int main(int argc,char **argv){
 if(argc!=4)return 2;uint8_t data[512];
 size_t n=rmt_v2_song_fixture(data,atoi(argv[1])?8u:4u,atoi(argv[2]),atoi(argv[3]));
 return n&&fwrite(data,1,n,stdout)==n&&!fflush(stdout)?0:3;
}
'''
REFERENCE = r'''
static void map_registers(const Pokey *p){
 for(int i=0;i<4;++i)printf("%02X %02X ",p->channels[i].audf,p->channels[i].audc);
 printf("%02X",p->audctl);
}
int main(int argc,char **argv){
 if(argc!=4)return 2;int song=atoi(argv[2]),ntsc=atoi(argv[3]);
 if(song<0||song>2||(ntsc!=0&&ntsc!=1))return 2;
 FILE *f=fopen(argv[1],"rb");if(!f)return 2;
 uint8_t bytes[512];int length=(int)fread(bytes,1,sizeof bytes,f);int bad=ferror(f);
 if(fclose(f)||bad||length<=0||length==512)return 2;
 ASAP *s=ASAP_New();if(!s)return 3;
 if(!ASAP_Load(s,argv[1],bytes,length)){ASAP_Delete(s);return 4;}
 if(s->moduleInfo.songs!=3||s->moduleInfo.songPos[0]!=0||s->moduleInfo.songPos[1]!=2||s->moduleInfo.songPos[2]!=4){ASAP_Delete(s);return 5;}
 if(ntsc)ASAPInfo_SetNtsc(&s->moduleInfo,true);
 if(!ASAP_PlaySong(s,song,-1)){ASAP_Delete(s);return 6;}
 for(int i=0;i<256;++i){
  ASAP_Do6502Frame(s);map_registers(&s->pokeys.basePokey);
  if(s->moduleInfo.channels==2){putchar(' ');map_registers(&s->pokeys.extraPokey);}
  putchar('\n');
 }
 ASAP_Delete(s);return fflush(stdout)?7:0;
}
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asap', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    external = args.asap.resolve()
    for name, digest in PINS.items():
        if sha(external/name) != digest:
            raise ValueError('unreviewed reference: '+name)
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    source = root/'src/decoders/retro/atari8'
    pins = {str(p): sha(p) for d in ('src', 'include') for p in (root/d).rglob('*') if p.is_file()}
    for p in (Path(__file__), root/'tests/rmt_v2_song_fixture.h',
              root/'tests/dump_atari8_rmt_registers.c', root/'tests/probe_atari8_rmt_instrument_matrix.py',
              root/'tests/rmt_v1_instrument_fixture.py', external/'asap.c', external/'asap.h'):
        pins[str(p)] = sha(p)
    report = {'scope': __doc__, 'finished': False, 'source_pins': pins,
              'commands': [], 'rows': []}

    def save():
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')

    def run(command, name):
        command = list(map(str, command))
        with (out/(name+'.stdout')).open('wb') as stdout, (out/(name+'.stderr')).open('wb') as stderr:
            result = subprocess.run(command, cwd=root, stdout=stdout, stderr=stderr,
                                    env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
        report['commands'].append({'command': command, 'exit': result.returncode})
        save()
        result.check_returncode()
        return (out/(name+'.stdout')).read_bytes()

    cc = os.environ.get('CC', 'cc')
    flags = ['-std=c99', '-O1', '-g', '-fsanitize=address,undefined',
             '-fno-sanitize-recover=undefined', '-no-pie']
    (out/'export.c').write_text(EXPORT)
    run([cc, *flags, '-I'+str(root/'tests'), out/'export.c', '-o', out/'export'], 'export-build')
    (out/'reference.c').write_bytes((external/'asap.c').read_bytes()+b'\n'+REFERENCE.encode())
    run([cc, *flags, '-D_POSIX_C_SOURCE=200809L', '-fno-sanitize=shift-base',
         '-I'+str(external), out/'reference.c', '-lm', '-o', out/'reference'], 'reference-build')
    run([cc, *flags, root/'tests/dump_atari8_rmt_registers.c',
         *(source/('atari8_'+name+'.c') for name in
           ('rmt', 'rmt_voice', 'rmt_cycle', 'rmt_player', 'rmt_stream', 'core', 'pokey', 'pcm')),
         '-o', out/'native'], 'native-build')
    for stereo in range(2):
        for ntsc in range(2):
            prefix = f'{stereo}-{ntsc}'
            modules = []
            for version in (1, 2):
                path = out/(prefix+f'-v{version}.rmt')
                path.write_bytes(run([out/'export', stereo, version-1, ntsc], prefix+f'-export{version}'))
                modules.append(path)
            first = bytearray(modules[1].read_bytes()[:modules[0].stat().st_size])
            first[13] = 1
            if first != modules[0].read_bytes():
                raise ValueError('v2 first segment differs beyond its version')
            entry_rows = []
            for song, line in enumerate((0, 2, 4)):
                name = prefix+f'-song{song}'
                native = run([out/'native', modules[1], '256', '--logical', '--start-line', line], name+'-native')
                reference = run([out/'reference', modules[0], song, ntsc], name+'-reference')
                channels = 8 if stereo else 4
                n = register_rows(native, 256, channels, True)
                ref = register_rows(reference, 256, channels, False)
                if n != ref:
                    raise ValueError('original player registers differ: '+name)
                entry_rows.append(n)
                report['rows'].append({'stereo': stereo, 'ntsc': ntsc, 'song': song,
                    'line': line, 'register_rows': 256, 'equal': True,
                    'v1_sha256': sha(modules[0]), 'v2_sha256': sha(modules[1]),
                    'native_sha256': sha(out/(name+'-native.stdout')),
                    'reference_sha256': sha(out/(name+'-reference.stdout'))})
                save()
            if any(entry_rows[left] == entry_rows[right] for left in range(3) for right in range(left+1, 3)):
                raise ValueError('fixture entries are not distinct')
    for path, digest in pins.items():
        if sha(Path(path)) != digest:
            raise ValueError('source changed during measurement: '+path)
    report.update(finished=True, logical_register_rows=3072,
                  independent_PCM_accepted=False, natural_EOF_accepted=False,
                  artifacts={p.name: sha(p) for p in out.iterdir() if p.is_file() and p.name != 'report.json'})
    save()
    print('PASS: v2 fixture: 12 original-player comparisons, 3072 exact logical register rows; three independently discovered v1 entry lines; no PCM/timing/EOF acceptance')


if __name__ == '__main__':
    main()
