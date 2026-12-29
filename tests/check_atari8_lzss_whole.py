"""Verify all full-length probe logs from ATARI8_LZSS_ACCEPTANCE.md."""
import argparse
from pathlib import Path

# Expected video rows and S16 frames per source, in probe order.
DUMPS = [(20718, 2765960), (256, 34177), (135, 21660), (145, 23264),
         (248, 39790), (192, 30805), (7100, 1139172), (96, 15402), (159, 25511)]
SONGS = [(8062, 1293522), (9172, 1471618), (14916, 2393225)]


def check(directory):
    streams = runs = frames = 0
    for prefix, cases, sources in [('', range(16), DUMPS), ('long', (0, 5, 10, 15), SONGS)]:
        for case in cases:
            path = directory / f'{prefix}{case}.log'
            lines = path.read_text().splitlines()
            n = len(sources)
            count = 3 if case < 12 else 1
            total = sum(samples for _, samples in sources) * count
            expected = (f'PASS: {n} sources, {n} register streams, '
                        f'{n*count} adapter runs, {total} PCM frames')
            if len(lines) != n+1 or lines[-1] != expected:
                raise SystemExit(f'{path}: expected {expected}')
            for i, (rows, samples) in enumerate(sources):
                clock = 'ntsc' if not prefix and i < 2 else 'pal'
                if lines[i].split()[2:5] != [clock, str(rows), str(samples)]:
                    raise SystemExit(f'{path}: wrong clock or length at source {i+1}')
            streams += n
            runs += n*count
            frames += total
    print(f'PASS: {streams} streams, {runs} runs, {frames} PCM frames')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    check(parser.parse_args().directory)
