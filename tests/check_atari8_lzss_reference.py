"""Reproducible boundary cases for the LZSS POKEY reference comparison."""
import argparse
from pathlib import Path
import tempfile

from probe_atari8_lzss_reference import check
from probe_atari8_lzss_songs import canonical, run


def controls():
    # Visit every AUDCTL value. Exercise distortion, pure tone, volume
    # only, silence, and both extremes of the frequency divider.
    data = bytearray()
    for ctl in range(256):
        for ch in range(4):
            freq = (0, 255, ctl, ctl ^ 255)[ch]
            volume = (ctl + ch * 5) & 15
            control = ((ctl + ch * 64) & 240) | volume
            data.extend((freq, control))
        data.append(ctl)
    return bytes(data)


def generate(encoder, folder):
    data = controls()
    source = folder / 'input.sapr'
    source.write_bytes(b'SAP\r\nTYPE R\r\n\r\n' + data)
    (folder / 'expected.raw').write_bytes(canonical(data))
    for profile, flags in [('lzss8', ['-8']), ('lzss12', ['-2']), ('lzss16', ['-6']),
                           ('custom', ['-o', '10', '-l', '6', '-m', '3'])]:
        for version in ('current', 'legacy'):
            for tail in ('normal', 'exact'):
                dest = folder / f'{profile}-{version}-{tail}'
                dest.mkdir()
                options = (['-x'] if version == 'legacy' else []) + (['-e'] if tail == 'exact' else [])
                run([encoder, '-q', *flags, *options, source, dest / 'input.lzss'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bin', type=Path)
    parser.add_argument('native', type=Path)
    parser.add_argument('encoder', type=Path)
    args = parser.parse_args()
    args.host = args.bin / 'default'
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        generate(args.encoder, folder)
        for clock in ('pal', 'ntsc'):
            check(args, folder, clock)
