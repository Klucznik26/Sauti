#!/usr/bin/env python3
"""Observe the first eight PLAY admissions in an external, pinned ASAP CPU.

No original source/player/music is bundled. The generated copy adds a
passive observer before the existing preserving call; it does not change
CPU state or scheduling. Pass MD1 and MD2 files with their D8/D15 sidecars.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess

SOURCE_SHA256 = '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72'
ANCHOR = '''\tcase ASAPModuleType_MD1:
\tcase ASAPModuleType_MD2:
\t\tASAP_Call6502PreservingRegisters(self, player + 3);'''
OBSERVER = '''\tcase ASAPModuleType_MD1:
\tcase ASAPModuleType_MD2:
        if (startup_seen < 8) {
            if (startup_seen == 0) for (int i = 0; i < 256; ++i) {
                int expected = i == 252 ? ((player + 0x742) & 255)
                    : i == 253 ? ((player + 0x742) >> 8)
                    : i == 254 ? 255 : i == 255 ? 209 : 0;
                if (self->cpu.memory[256 + i] != expected) {
                    fprintf(stderr, "INIT stack %d: %d != %d\\n", i,
                        self->cpu.memory[256 + i], expected);
                    startup_stack_bad = true;
                }
            }
            printf("%d %d %d %d %d %d %d %d %d %u %d %d %d %u %u\\n", startup_seen,
                self->cpu.pc, self->cpu.a, self->cpu.s,
                self->cpu.memory[player + 0x91b], player, self->cpu.cycle,
                self->cpu.y, 0x20 | self->cpu.vdi | self->cpu.c |
                    ((self->cpu.nz | self->cpu.nz >> 1) & 0x80) |
                    ((self->cpu.nz & 255) == 0 ? 2 : 0),
                startup_init_cycles, self->moduleInfo.music, self->pokeys.sampleOffset,
                self->cpu.memory[player + 0x236],
                startup_frame_origin + self->nextPlayerCycle,
                startup_frame_origin + self->cpu.cycle);
            ++startup_seen;
        }
\t\tASAP_Call6502PreservingRegisters(self, player + 3);'''
RUNNER = r'''
static int startup_load(const ASAPFileLoader *self, const char *path,
    uint8_t *buffer, int length)
{
    (void)self;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    int n = (int)fread(buffer, 1, (size_t)length, f);
    int failed = ferror(f);
    if (fclose(f) || failed) return -1;
    return n;
}
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    const ASAPFileLoaderVtbl vtbl = { startup_load };
    const ASAPFileLoader loader = { &vtbl };
    ASAP *s = ASAP_New();
    if (!s) return 3;
    if (!ASAP_LoadFiles(s, argv[1], &loader) || !ASAP_PlaySong(s, 0, 1000)) {
        ASAP_Delete(s); return 4;
    }
    uint8_t pcm[16384];
    while (startup_seen < 8) {
        if (!ASAP_Generate(s, pcm, sizeof pcm, ASAPSampleFormat_S16_L_E)) {
            ASAP_Delete(s); return 5;
        }
    }
    int result = startup_stack_bad ? 6 : 0;
    ASAP_Delete(s);
    return result;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asap', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('md1', type=Path)
    parser.add_argument('md2', type=Path)
    args = parser.parse_args()
    original = (args.asap / 'asap.c').read_bytes()
    if hashlib.sha256(original).hexdigest() != SOURCE_SHA256:
        raise SystemExit('ASAP source hash mismatch; re-audit observer before use')
    source = original.decode()
    if source.count(ANCHOR) != 1:
        raise SystemExit('ambiguous observer anchor')
    args.output.mkdir(parents=True, exist_ok=True)
    generated = args.output / 'asap-startup.c'
    generated.write_text(source.replace(ANCHOR, OBSERVER).replace(
        'static void ASAP_Do6502Cycles(ASAP *self, int cycles)\n{',
        'static void ASAP_Do6502Cycles(ASAP *self, int cycles)\n{\n'
        '\tif (self->nextPlayerCycle == 0x800000) startup_init_cycles += (unsigned)cycles;\n'
        '\telse { startup_frame_origin = startup_elapsed; startup_elapsed += (unsigned)cycles; }').replace(
        '#include "asap.h"', '#include "asap.h"\nstatic unsigned startup_seen;\nstatic bool startup_stack_bad;\nstatic unsigned startup_init_cycles;\nstatic unsigned startup_frame_origin, startup_elapsed;') + RUNNER)
    binary = args.output / 'asap-startup'
    # Original ASAP's sinc setup shifts negative j (j << 10); retain source
    # bytes and disable only shift-base checking for this external TU.
    # Native Sauti tests keep the full undefined-behavior sanitizer enabled.
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu99', '-O1', '-g',
                    '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
                    '-fno-sanitize-recover=undefined',
                    '-no-pie', '-I', str(args.asap.resolve()), str(generated),
                    '-lm', '-o', str(binary)], check=True)
    for path, mode in ((args.md1, 1), (args.md2, 2)):
        result = subprocess.run([str(binary.resolve()), str(path.resolve())],
                                check=True, capture_output=True, text=True)
        (args.output / f'md{mode}-startup.txt').write_text(result.stdout)
        rows = [list(map(int, line.split())) for line in result.stdout.splitlines()]
        if len(rows) != 8:
            raise SystemExit(f'expected eight admissions: {result.stdout}')
        # Index, interrupted PC, pending INIT command, SP, TYPSMP, INIT, cycle.
        first, second = rows[:2]
        if (first[0], first[1], first[2], first[3], first[4], first[6]) != (
                0, first[5], mode+4, 255, 0, 9) or second[4] != mode:
            raise SystemExit(f'unexpected ASAP startup: {result.stdout}')
        expected_flags = 0x20 | (0x40 if (((first[10] & 255)+64) & 255) >= 128 else 0)
        if (first[7], first[8], first[9], first[11], second[12]) != (2, expected_flags, 3*312*114, 0, 2):
            raise SystemExit(f'unexpected ASAP prefix/registers/PCM origin: {result.stdout}')
        for index, row in enumerate(rows):
            if len(row) != 15 or row[13] != index*312*114 or not row[13] <= row[14] < row[13]+114:
                raise SystemExit(f'unexpected anchored PLAY deadline: {result.stdout}')
        print(f'PASS: original ASAP MD{mode}: eight PLAY deadlines anchored to frame origin, '
              f'first PLAY before INIT {mode+4}, '
              f'TYPSMP=0, PC=INIT, SP=255, cycle=9; second PLAY mode={mode}; '
              'all 256 cold INIT stack bytes exact; three init frames, fresh PCM origin, Y=2/saved Y=2')


if __name__ == '__main__':
    main()
