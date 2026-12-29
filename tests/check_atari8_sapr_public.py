"""Public SAP-R playback through payload EOF, independent of TIME."""
import subprocess
import sys
import tempfile
from pathlib import Path


def check(probe):
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / 'registers.sapr'
        for ntsc, clock in [(False, 1773447), (True, 1789773)]:
            for channels in (1, 2):
                for rows, duration in [(1, '00:05'), (2111, '00:00.001')]:
                    tags = ('NTSC\r\n' if ntsc else '') + ('STEREO\r\n' if channels == 2 else '')
                    header = f'SAP\r\nTYPE R\r\n{tags}FASTPLAY 78\r\nTIME {duration}\r\n\r\n'
                    data = bytearray(header, 'ascii')
                    for i in range(rows * channels):
                        data.extend([i % 251, 0xa0 | (i % 15 + 1), 0, 0, 0, 0, 0, 0, 0])
                    path.write_bytes(data)
                    rate = 44100
                    frames = rows * 78 * 114 * rate // clock
                    output = subprocess.check_output(
                        [probe, path, '0', str(rate), '--payload'], text=True)
                    expected = (f'PASS: SAP-R rate={rate} channels={channels} frames={frames} '
                                'seek/reset/EOF\nPASS: public SAP selection=default\n')
                    if output != expected:
                        raise SystemExit(f'{header!r}: expected {expected!r}, got {output!r}')
    print('PASS: SAP-R public PAL/NTSC mono/stereo, 8 payload lengths vs TIME checks')


if __name__ == '__main__':
    check(sys.argv[1])
