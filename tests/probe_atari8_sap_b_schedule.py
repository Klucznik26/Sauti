"""Cross SAP B INIT, FASTPLAY alignment and PLAYER policies in temporary builds.

Bits 1, 2, 4 and 8 select nine idle cycles before INIT, FASTPLAY alignment,
restart PLAYER and restart CPU register setup respectively.
Only 0 and 15 are production combinations. Compare audio registers at exact
video boundaries. The IRQ counter samples CPU dispatch, excluding INIT.
With --pcm-ms, measure audio separately at 44100 Hz instead of registers.
Use the local asapconv from --source. No audio files are written.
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


def build(tmp, pcm_ms=0):
    source = (CORE / 'atari8_sapb.c').read_text()
    for bit, next_line in [(8, 's->machine.cpu.sp = 0xff;'), (2, '/* Begin scheduled playback')]:
        site = 'if (frame_restart) {\n        ' + next_line
        source = change(source, site, site.replace('frame_restart', f'schedule_mask & {bit}'))
    idle = '        if (atari8_machine_idle(&s->machine,9) != ATARI8_MACHINE_OK)'
    source = change(source, idle, '    }\n    if (schedule_mask & 1) {\n' + idle)
    sap = tmp / 'sapb.c'
    sap.write_text('extern unsigned schedule_mask;\n' + source)
    trace = Path('tests/trace_atari8_sapb.c').read_text()
    if pcm_ms:
        trace = change(trace, '(int)song,48000,NULL,NULL,', '(int)song,44100,NULL,NULL,')
        trace = change(trace, 'static void instruction(', '''static unsigned channels;
static uint64_t remaining;
static void capture(void *ctx,const int16_t frame[2])
{
    (void)ctx;
    if (!remaining) return;
    if (fwrite(frame,sizeof(*frame),channels,stdout)!=channels) exit(1);
    --remaining;
}
static void instruction(''')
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
    if pcm_ms:
        trace = change(trace, '    s.machine.count_only=true;', f'''    remaining={pcm_ms * 44100 // 1000};
    channels=s.info.stereo ? 2 : 1;
    s.machine.sink=capture;
    while (remaining) {{
        if (atari8_sapb_interval(&s)!=ATARI8_SAPB_OK || s.missed_intervals) return 1;
    }}
    return fflush(stdout)==EOF ? 1 : 0;''')
    main = tmp / 'trace.c'
    main.write_text('unsigned schedule_mask;\n' + trace)
    target = tmp / 'schedule'
    sources = [CORE / f'atari8_{unit}.c' for unit in
               ('core', 'cpu', 'machine', 'pokey', 'pcm', 'sapb_stream', 'sap_stream', 'sapr')]
    subprocess.run(['cc', '-O2', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', CORE,
                    '-Itests', main, sap, *sources, '-lm', '-o', target], check=True)
    return target


def measure_pcm(args, tmp, song):
    import io
    import wave
    import numpy as np
    from probe_atari8_vgm_spectrum import level, spectrum

    frames = args.pcm_ms * 44100 // 1000
    minutes, rest = divmod(args.pcm_ms, 60000)
    duration = f'{minutes}:{rest // 1000:02d}.{rest % 1000:03d}'
    raw = subprocess.check_output([args.source / 'asapconv', '-s', song, '-t', duration,
                                   '-w', '-o', '-.wav', args.file])
    with wave.open(io.BytesIO(raw)) as wav:
        channels = wav.getnchannels()
        if (wav.getframerate(), wav.getsampwidth(), wav.getnframes()) != (44100, 2, frames):
            raise ValueError('unexpected ASAP rate, width or duration')
        ref = np.frombuffer(wav.readframes(frames), '<i2').reshape(frames, channels)
    tool = build(tmp, args.pcm_ms)

    def correlation(a, b):
        if not a.std() or not b.std():
            return 'undefined'
        return f'{np.corrcoef(a, b)[0, 1]:.6f}'

    def run(mask):
        command = [tool, args.file, song, 'frame-restart', '0', '1',
                   '--video-frames', '--experimental-stimer']
        data = subprocess.check_output(command, env=dict(os.environ, SAP_SCHEDULE_MASK=str(mask)))
        own = np.frombuffer(data, np.int16).reshape(frames, channels)
        rows = []
        for ch in range(channels):
            a, b = ref[:, ch].astype(float), own[:, ch].astype(float)
            exact = np.count_nonzero(a == b)
            a -= a.mean()
            b -= b.mean()
            if min(a.std(), b.std()) < 1:
                raise ValueError(f'quiet channel {ch}, RMS ASAP={a.std()} Sauti={b.std()}')
            gain = b.std() / a.std()
            rows.append(f'song={song} mask={mask} ch={ch} exact={exact}/{frames} '
                        f'gain={gain:.6f} waveform={correlation(a, b)} '
                        f'level={correlation(level(a), level(b))} '
                        f'spectrum={correlation(spectrum(a * gain), spectrum(b))}')
        return '\n'.join(rows)

    with ThreadPoolExecutor(args.jobs) as pool:
        for row in pool.map(run, args.mask or range(16)):
            print(row, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--frames', type=int, default=500)
    mode.add_argument('--pcm-ms', type=int)
    parser.add_argument('--song', type=int)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--mask', type=int, action='append', choices=range(16))
    parser.add_argument('file')
    args = parser.parse_args()
    if not 1 <= args.frames <= 100000 or not 1 <= args.jobs <= 8:
        parser.error('expected 1..100000 frames and 1..8 jobs')
    if args.song is not None and not 0 <= args.song <= 255:
        parser.error('expected song in 0..255')
    if args.pcm_ms is not None and not 1000 <= args.pcm_ms <= 300000:
        parser.error('expected 1000..300000 ms')
    song, period, _ = header(args.file)
    if args.song is not None:
        song = str(args.song)
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        if args.pcm_ms:
            return measure_pcm(args, tmp, song)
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
