#!/usr/bin/env python3
"""Check timing diagnostics against stock and WSYNC-adjusted ASAP builds."""
from pathlib import Path
import subprocess
import sys
import tempfile

from check_atari8_sap_short_time import segment


def measure(probe, path, sync, variant, grouped=False, instant=False):
    player = bytes.fromhex('a9 11') + (bytes.fromhex('8d 0a d4') if sync else b'')
    player += bytes.fromhex('8d 07 d2 60')
    path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\nPLAYER 2100\r\n\xff\xff'
                     + segment(0x2000, bytes.fromhex('4c 00 20')) + segment(0x2100, player))
    lines = subprocess.check_output([probe, path, '0', '32'], text=True).splitlines()
    assert lines[0] == 'reference=' + variant
    assert lines[1] == ('native=Sauti-modified-group-refresh' if grouped else 'native=Sauti')
    assert lines[2] == ('wsync=instant' if instant else 'wsync=RDY')
    assert 'audc4_sequence_match=1' in lines
    stats = dict(item.split('=') for item in lines[-1].split())
    assert stats['pairs'] == '32' and stats['overflow'] == stats['value_diff'] == '0'
    return stats


with tempfile.TemporaryDirectory() as work:
    guest = Path(work) / 'pulse.sap'
    for sync in (False, True):
        stock = measure(sys.argv[1], guest, sync, 'ASAP')
        adjusted = measure(sys.argv[2], guest, sync, 'ASAP-modified-wsync104')
        for probe, variant in zip(sys.argv[3:], ('ASAP', 'ASAP-modified-wsync104')):
            aligned = measure(probe, guest, sync, variant, grouped=True, instant=True)
            assert aligned['peak'] == aligned['max_residual'] == aligned['crossed'] == '0'
        if sync:
            assert stock['earlier'] == '32' and stock['peak'] == '2'
            assert adjusted['earlier'] == '0' and adjusted['peak'] == '1'
        else:
            assert stock == adjusted
print('PASS: SAP D AUDC4 write timing with and without WSYNC')


def check_fastplay(probe, path):
    # Three writes depend on TRIG0, the fourth always clears AUDF1.
    # A probe sampling only the end of the video frame misses every mismatch.
    player = bytes.fromhex('e6 80 a5 80 29 03 f0 03 ad 10 d0 8d 00 d2 60')
    header = b'SAP\r\nTYPE D\r\nINIT 2000\r\nPLAYER 2100\r\nFASTPLAY 78\r\n'
    path.write_bytes(header + b'\xff\xff' + segment(0x2000, bytes.fromhex('4c 00 20'))
                     + segment(0x2100, player))
    for options, differences in (([], 96), (['--pressed'], 0)):
        lines = subprocess.check_output([probe, path, '0', '32', *options], text=True).splitlines()
        assert f'services_per_frame=4 service_diff={differences}' in lines, lines
        assert any(line.startswith('return_diff=0 audio_diff=0 ') for line in lines)
        assert any('trig0=96 trig1=0 trig2=0 trig3=0' in line for line in lines)
        assert sum('calls=128 returns=128 missing=0' in line for line in lines) == 2


with tempfile.TemporaryDirectory() as work:
    check_fastplay(sys.argv[1], Path(work) / 'fast.sap')
print('PASS: SAP D FASTPLAY 78 intermediate AUDF1 and trigger input control')
