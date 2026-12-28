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
