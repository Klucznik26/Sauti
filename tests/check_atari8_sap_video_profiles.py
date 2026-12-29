#!/usr/bin/env python3
"""Separate ASAP VCOUNT reads from RMW WSYNC strobes in diagnostic builds."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from check_atari8_sap_short_time import segment


def run(probe, path, code):
    path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\nPLAYER 2100\r\n\xff\xff'
                     + segment(0x2000, bytes.fromhex(code + ' 8d 07 d2 4c 00 20'))
                     + segment(0x2100, b'\x60'))
    lines = subprocess.check_output([probe, path, '0', '4'], text=True).splitlines()
    assert lines[:3] == ['reference=ASAP', 'native=Sauti-modified-group-refresh', 'wsync=instant']
    stats = dict(item.split('=') for item in lines[-1].split())
    assert stats['overflow'] == '0'
    return lines, stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('baseline', 'single_wsync', 'vcount', 'both'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'video.sap'
        for probe, single, vcount in ((args.baseline, False, False),
                                      (args.single_wsync, True, False),
                                      (args.vcount, False, True), (args.both, True, True)):
            # LDA VCOUNT and DEC WSYNC, each followed by STA AUDC4 and JMP.
            lines, reads = run(probe, path, 'ad 0b d4')
            assert ('rmw_wsync=single' in lines) == single
            assert ('vcount=ASAP' in lines) == vcount
            assert reads['pairs'] == '11895' and reads['peak'] == '0'
            assert int(reads['value_diff']) == (0 if vcount else 115)
            lines, writes = run(probe, path, 'ce 0a d4')
            assert int(writes['pairs']) == (1248 if single else 624)
            assert int(writes['peak']) == (0 if single else 71136)
            assert ('audc4_sequence_match=1' in lines) == single
    print('PASS: independent SAP D VCOUNT and RMW WSYNC controls')


if __name__ == '__main__':
    main()
