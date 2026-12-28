"""Isolate PAL mono SAP B resampling and DAC differences from CPU/POKEY timing."""
import argparse
import io
from pathlib import Path
import subprocess
import tempfile
import wave

import numpy as np
from probe_atari8_sap_b_schedule import CORE, clock_pair


def score(a, b):
    # Positive lag means the second signal arrives later.
    if a.ndim != 1 or a.shape != b.shape or len(a) < 128:
        raise ValueError("expected two equal signals with at least 128 samples")
    a, b = a.astype(float), b.astype(float)
    a -= a.mean()
    b -= b.mean()
    if not a.std() or not b.std():
        raise ValueError('silent or constant signal')
    def corr(k):
        x, y = (a[:-k], b[k:]) if k > 0 else (a[-k:], b[:k or None])
        norm = np.sqrt((x @ x) * (y @ y))
        return (x @ y) / norm if norm else -np.inf
    best, lag = max((corr(k), k) for k in range(-32, 33))
    return f'zero={corr(0):.6f} best={best:.6f} lag={lag}'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('file', type=Path)
    parser.add_argument('song', type=int)
    parser.add_argument('ms', type=int)
    args = parser.parse_args()
    if not 1000 <= args.ms <= 300000 or not 0 <= args.song <= 255:
        parser.error('expected 1000..300000 ms and song 0..255')
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        ref = dict(clock_pair(args.source, tmp))['rational']
        units = 'core cpu machine pokey pcm sapb sapb_stream sap_stream sapr'.split()
        tool = tmp / 'paths'
        subprocess.run(['cc', '-O2', '-std=gnu99', '-fwrapv', '-I', CORE, '-I', tmp,
                        '-I', args.source, '-Wl,--wrap=atari8_pcm_pokey_dac,--wrap=atari8_machine_init',
                        'tests/probe_atari8_sap_pcm_paths.c',
                        *(CORE / f'atari8_{u}.c' for u in units), '-lm', '-o', tool], check=True)
        n = args.ms * 44100 // 1000
        data = subprocess.check_output([tool, args.file, str(args.song), str(n)])
        native, filtered, mixed, replay, running, frozen, free = np.frombuffer(data, np.int16).reshape(n, 7).T
        minutes, rest = divmod(args.ms, 60000)
        duration = f'{minutes}:{rest // 1000:02d}.{rest % 1000:03d}'
        raw = subprocess.check_output([ref, '-s', str(args.song), '-t', duration,
                                       '-w', '-o', '-.wav', args.file])
        with wave.open(io.BytesIO(raw)) as wav:
            if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth(), wav.getnframes()) != (44100, 1, 2, n):
                raise ValueError('unexpected reference format')
            full = np.frombuffer(wav.readframes(n), '<i2')
        for label, a, b in [('filter', native, filtered), ('dac', filtered, mixed),
                            ('both', native, mixed), ('generators', mixed, running),
                            ('init_mute', running, replay), ('guest', replay, full),
                            ('phase_muted', replay, frozen), ('phase_running', running, free),
                            ('frozen_guest', frozen, full), ('frozen_generators', mixed, free),
                            ('upstream', mixed, full), ('total', native, full)]:
            print(label, score(a, b), f"unequal={np.count_nonzero(a != b)}")


if __name__ == '__main__':
    main()
