"""Synthetic SAP scheduler checks for the register comparison tool."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from probe_atari8_asap_registers import header, sap_states, sap_write_frames


def segment(address, code):
    return struct.pack('<HH', address, address + len(code) - 1) + code


def fixture(kind, loop, player):
    head = f'SAP\r\nTYPE {kind}\r\nINIT 2000\r\n'
    if player:
        head += 'PLAYER 2100\r\n'
    init = b'\x60' if kind == 'B' else b'\x4c\x00\x20'
    routine = b'\x4c\x00\x21' if loop else b'\x60'
    return head.encode() + b'\xff\xff' + segment(0x2000, init) + segment(0x2100, routine)


row = 'F\t100' + ' 00' * 18
assert sap_write_frames([row], 100, 1) == [(0,) * 18]
for bad in ([], [row], [row, row], [row, 'F\t200 00']):
    try:
        sap_write_frames(bad, 100, 2)
    except RuntimeError:
        pass
    else:
        raise AssertionError('invalid SAP video trace accepted')


with tempfile.TemporaryDirectory() as work:
    path = Path(work) / 'scheduler.sap'
    tool = sys.argv[1]
    path.write_bytes(b'SAP\r\nTYPE S\r\n')
    assert header(path) == ('0', 312 * 114, 4)
    path.write_bytes(b'SAP\r\nTYPE S\r\nNTSC\r\nFASTPLAY 131\r\n')
    assert header(path) == ('0', 262 * 114, 2)
    path.write_bytes(b'SAP\r\n' + b'\r\n' * 2100 + b'TYPE\tS\r\nDEFSONG  003\r\n')
    assert header(path) == ('3', 312 * 114, 4)
    # Two PLAYER calls per NTSC frame. Each increments a byte, writes
    # the counter to chip 1 and its complement to the mirrored chip 2.
    path.write_bytes(b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nSTEREO\r\nNTSC\r\nFASTPLAY 131\r\n\xff\xff'
                     + segment(0x2000, bytes.fromhex('a9 00 85 80 60'))
                     + segment(0x2100, bytes.fromhex('e6 80 a5 80 8d 00 d2 49 ff 8d 30 d2 60')))
    states = sap_states(tool, path, '0', 22, boundaries=(262 * 114, 10))
    assert [(s[0], s[9]) for s in states] == [(n, 255-n) for n in range(2, 21, 2)]
    # Auto needs a finite TIME and can detect overlong but returning calls.
    path.write_bytes(b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:00.500\r\n\xff\xff'
                     + segment(0x2000, b'\x60')
                     + segment(0x2100, bytes.fromhex('a2 44 a0 00 88 d0 fd ca d0 f8 60')))
    for scheduler, mode in [('format', 'standard'), ('auto', 'frame-restart')]:
        output = subprocess.check_output([tool, path, '0', scheduler, '0', '8'], text=True)
        assert f'mode={mode} ' in output
    for kind, loop, player, restart, stack in (
        ('B', False, True, False, False),
        ('B', True, True, True, False),
        ('D', False, False, False, False),
        ('D', False, True, True, True),
    ):
        path.write_bytes(fixture(kind, loop, player))
        args = [tool, path, '0', 'format', '0', '12']
        output = subprocess.check_output(args, text=True)
        mode = 'frame-restart' if restart else 'standard'
        assert f'mode={mode} ' in output and f'# stack_service={int(stack)}\n' in output
        times, states, step = sap_states(tool, path, '0', 12)
        assert len(times) == len(states) == 13 and step > 0
        exact = sap_states(tool, path, '0', 12, boundaries=(312 * 114, 10))
        assert len(exact) == 10 and all(len(state) == 9 for state in exact)
        if loop:
            args[3] = 'standard'
            assert subprocess.run(args, capture_output=True).returncode == 1
    print('PASS SAP trace format B/D')
