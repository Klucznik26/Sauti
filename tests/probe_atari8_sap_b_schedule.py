"""Cross SAP B INIT, FASTPLAY alignment and PLAYER policies in temporary builds.

Bits 1, 2, 4 and 8 select nine idle cycles before INIT, FASTPLAY alignment,
restart PLAYER and restart CPU register setup respectively.
Only 0 and 15 are production combinations. Compare audio registers at exact
video boundaries. The IRQ counter samples CPU dispatch, excluding INIT.
"""
import argparse
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import tempfile

from probe_atari8_asap_registers import asap_frames, header, sap_write_frames
from probe_atari8_sap_full_frame import compare, scanners

CORE = Path('src/decoders/retro/atari8')


def change(text, site, replacement):
    if text.count(site) != 1:
        raise ValueError(f'ambiguous instrumentation site {site!r}')
    return text.replace(site, replacement)


def build(tmp):
    source = (CORE / 'atari8_sapb.c').read_text()
    for bit, next_line in [(8, 's->machine.cpu.sp = 0xff;'), (2, '/* Begin scheduled playback')]:
        site = 'if (frame_restart) {\n        ' + next_line
        source = change(source, site, site.replace('frame_restart', f'schedule_mask & {bit}'))
    idle = '        if (atari8_machine_idle(&s->machine,9) != ATARI8_MACHINE_OK)'
    source = change(source, idle, '    }\n    if (schedule_mask & 1) {\n' + idle)
    sap = tmp / 'sapb.c'
    sap.write_text('extern unsigned schedule_mask;\n' + source)
    trace = Path('tests/trace_atari8_sapb.c').read_text()
    trace = change(trace, '    Atari8Sapb s={0};', '''    schedule_mask=atoi(getenv("SAP_SCHEDULE_MASK"));
    Atari8Sapb s={0};''')
    trace = change(trace, '    TraceOutput o={0};', '''    if (!video || s.info.type!='B' ||
        s.info.interval!=(s.info.ntsc ? 262u : 312u)*114u) return 2;
    if (schedule_mask & 4) s.next_deadline=s.machine.master_cycles;
    s.frame_restart=(schedule_mask & 4)!=0;
    s.machine.count_only=true;
    s.machine.observe_instruction=count_irq;
    TraceOutput o={0};''')
    trace = change(trace, 'static void instruction(', '''static unsigned long long entries;
static void count_irq(void *ctx,const Atari8Trace *t)
{
    const Atari8Cpu *cpu=&((TraceOutput *)ctx)->machine->cpu;
    if (cpu->irq_accepted && !t->nmi) ++entries;
}
static void instruction(''')
    trace = change(trace, '    return fflush(stdout)', r'''    if (s.missed_intervals) return 2;
    printf("# schedule origin=%" PRIu64 " irq=%llu abandoned=%" PRIu64 "\n",
           o.origin,entries,s.abandoned_calls);
    return fflush(stdout)''')
    main = tmp / 'trace.c'
    main.write_text('unsigned schedule_mask;\n' + trace)
    target = tmp / 'schedule'
    sources = [CORE / f'atari8_{unit}.c' for unit in
               ('core', 'cpu', 'machine', 'pokey', 'pcm', 'sapb_stream', 'sap_stream', 'sapr')]
    subprocess.run(['cc', '-O2', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', CORE,
                    '-Itests', main, sap, *sources, '-lm', '-o', target], check=True)
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--frames', type=int, default=500)
    parser.add_argument('--song', type=int)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--mask', type=int, action='append', choices=range(16))
    parser.add_argument('file')
    args = parser.parse_args()
    if not 1 <= args.frames <= 100000 or not 1 <= args.jobs <= 8:
        parser.error('expected 1..100000 frames and 1..8 jobs')
    if args.song is not None and not 0 <= args.song <= 255:
        parser.error('expected song in 0..255')
    song, period, _ = header(args.file)
    if args.song is not None:
        song = str(args.song)
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        ref = asap_frames(scanners(args.source, tmp)['full'], args.file, song, args.frames)
        if len(ref) != args.frames:
            raise ValueError('incomplete ASAP trace')
        tool = build(tmp)

        def run(mask):
            command = [tool, args.file, song, 'frame-restart', '0', str(args.frames),
                       '--video-frames', '--experimental-stimer']
            result = subprocess.run(command, env=dict(os.environ, SAP_SCHEDULE_MASK=str(mask)),
                                    stdout=subprocess.PIPE, text=True, check=True)
            lines = result.stdout.splitlines()
            rows = sap_write_frames(lines, period, args.frames)
            stats, = [line[11:] for line in lines if line.startswith('# schedule ')]
            return f'song={song} mask={mask} {stats} audible={compare(rows, ref, args.frames)}'

        with ThreadPoolExecutor(args.jobs) as pool:
            for row in pool.map(run, args.mask or range(16)):
                print(row, flush=True)


if __name__ == '__main__':
    main()
