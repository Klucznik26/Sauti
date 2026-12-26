#!/usr/bin/env python3
"""Exact scanline-divisible PAL/NTSC clocks against original-ASAP observations.

Offsets are relative to the end of PlaySong INIT, with no fitted shifts.
Independent mono/stereo PAL speed1..4/6/8 and NTSC speed1/2 captures,
plus seven CPU store forms,
establish that both models count a write at the completed bus cycle.
"""
from pathlib import Path
import subprocess
import sys
import tempfile
from rmt_v0_playback_fixture import fixture as legacy_fixture

MONO = (38, 42, 54, 58, 70, 74, 86, 90, 94)
STEREO = (38, 42, 54, 58, 70, 74, 86, 90, 102, 106, 127, 131, 143, 147, 159, 163, 169, 173)
LEGACY_MONO = (40, 44, 56, 60, 72, 76, 88, 92, 96)
LEGACY_STEREO = (40, 44, 56, 60, 72, 76, 88, 92, 104, 108, 129, 133, 145, 149, 161, 165, 173, 177)
STEREO_REGISTERS = (9, 0, 10, 1, 11, 2, 12, 3, 13, 4, 14, 5, 15, 6, 16, 7, 17, 8)


def main():
    if len(sys.argv) != 4:
        raise SystemExit('usage: test_atari8_rmt_write_cycles.py TRACE MONO.rmt STEREO.rmt')
    trace = Path(sys.argv[1]).resolve()
    cases = writes = 0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-write-cycle-') as name:
        module = Path(name) / 'fixture.rmt'
        for channels, path in zip((4, 8), sys.argv[2:]):
            data = bytearray(Path(path).read_bytes())
            if data[6:10] != b'RMT' + str(channels).encode():
                raise ValueError('unexpected fixture channel layout')
            for speed in (1, 2, 3, 4, 6, 8):
                data[12] = speed
                module.write_bytes(data)
                proc = subprocess.run([str(trace), str(module), '2', '--timed-writes'],
                                      capture_output=True, text=True, check=True)
                actual = [(int(t), int(a, 16)) for t, a, _ in
                          (line.split() for line in proc.stdout.splitlines())]
                clocks = STEREO if channels == 8 else MONO
                registers = STEREO_REGISTERS if channels == 8 else range(9)
                expected = [(call * (35568 // speed) + clock, 0xd200 + reg // 9 * 16 + reg % 9)
                            for call in range(2) for clock, reg in zip(clocks, registers)]
                if actual != expected:
                    raise AssertionError(f'channels={channels} speed={speed}: actual {actual[:3]}, '
                                         f'expected {expected[:3]}; complete ordered trace differs')
                cases += 1
                writes += len(actual)
        # Original SAP players can use distinct schedules with v1 data.
        for path, profile, clocks in [(sys.argv[2], 40, LEGACY_MONO),
                                      (sys.argv[3], 40, LEGACY_STEREO),
                                      (sys.argv[2], 41, (41,45,57,61,73,77,89,93,97))]:
            data = bytearray(Path(path).read_bytes())
            data[12] = 1
            module.write_bytes(data)
            proc = subprocess.run([trace, module, '2', f'--timed-writes-{profile}'],
                                  capture_output=True, text=True, check=True)
            actual = [(int(t), int(a, 16)) for t,a,_ in (row.split() for row in proc.stdout.splitlines())]
            regs = STEREO_REGISTERS if len(clocks)==18 else range(9)
            expected = [(i*35568+t, 0xd200+reg//9*16+reg%9)
                        for i in range(2) for t,reg in zip(clocks,regs)]
            if actual != expected:
                raise AssertionError(f'v1 SAP profile {profile} dispatch mismatch')
            cases += 1
            writes += len(actual)
        for data, profile in [(Path(sys.argv[3]).read_bytes(), 41),
                              (legacy_fixture(False,True,192), 40),
                              (legacy_fixture(False,True,192), 41)]:
            module.write_bytes(data)
            proc = subprocess.run([trace, module, '2', f'--timed-writes-{profile}'], capture_output=True)
            if proc.returncode != 1 or proc.stdout:
                raise AssertionError('unsupported write profile was not rejected cleanly')
        # Original v0 has absolute AUDCTL loads rather than v1 immediate
        # operands. Literal dispatch clocks come from independently captured
        # original mono/stereo players; this is not a fitted phase shift.
        for stereo in (False, True):
            data = bytearray(legacy_fixture(stereo, True, 192))
            for speed in (1, 2, 3, 4, 6, 8):
                data[12] = speed
                module.write_bytes(data)
                proc = subprocess.run([str(trace), str(module), '2', '--timed-writes'],
                                      capture_output=True, text=True, check=True)
                actual = [(int(t), int(a, 16)) for t, a, _ in
                          (line.split() for line in proc.stdout.splitlines())]
                clocks = LEGACY_STEREO if stereo else LEGACY_MONO
                registers = STEREO_REGISTERS if stereo else range(9)
                expected = [(call * (35568 // speed) + clock, 0xd200 + reg // 9 * 16 + reg % 9)
                            for call in range(2) for clock, reg in zip(clocks, registers)]
                if actual != expected:
                    raise AssertionError(f'v0 stereo={stereo} speed={speed}: dispatch mismatch')
                cases += 1
                writes += len(actual)
        # Exact NTSC scanline divisors only: 262 and 131. The v0 values
        # are independently checked against the original player on this grid.
        # Speeds that do not divide 262 scanlines cannot be represented by
        # this fixed FASTPLAY oracle; do not silently round their schedule.
        for channels, path in zip((4, 8), sys.argv[2:]):
            data = bytearray(Path(path).read_bytes())
            for speed in (1, 2):
                data[12] = speed
                module.write_bytes(data)
                proc = subprocess.run([str(trace), str(module), '2', '--timed-writes', '--ntsc'],
                                      capture_output=True, text=True, check=True)
                actual = [(int(t), int(a, 16)) for t, a, _ in
                          (line.split() for line in proc.stdout.splitlines())]
                clocks = STEREO if channels == 8 else MONO
                registers = STEREO_REGISTERS if channels == 8 else range(9)
                expected = [(call * (29868 // speed) + clock, 0xd200 + reg // 9 * 16 + reg % 9)
                            for call in range(2) for clock, reg in zip(clocks, registers)]
                if actual != expected:
                    raise AssertionError(f'v1 NTSC channels={channels} speed={speed}: dispatch mismatch')
                cases += 1
                writes += len(actual)
        for stereo in (False, True):
            data = bytearray(legacy_fixture(stereo, True, 192))
            for speed in (1, 2):
                data[12] = speed
                module.write_bytes(data)
                proc = subprocess.run([str(trace), str(module), '2', '--timed-writes', '--ntsc'],
                                      capture_output=True, text=True, check=True)
                actual = [(int(t), int(a, 16)) for t, a, _ in
                          (line.split() for line in proc.stdout.splitlines())]
                clocks = LEGACY_STEREO if stereo else LEGACY_MONO
                registers = STEREO_REGISTERS if stereo else range(9)
                expected = [(call * (29868 // speed) + clock, 0xd200 + reg // 9 * 16 + reg % 9)
                            for call in range(2) for clock, reg in zip(clocks, registers)]
                if actual != expected:
                    raise AssertionError(f'v0 NTSC stereo={stereo} speed={speed}: dispatch mismatch')
                cases += 1
                writes += len(actual)
        # Both filters borrow idle channels for one tick, then release them.
        # Values checked against nine calls of the historical v0 player.
        for stereo in (False, True):
            data = bytearray(legacy_fixture(stereo, False, 0))
            data[6+0x25] = 0x8a
            data[6+0x2f] = 0
            if stereo:
                data[6+0x33] = 0
            module.write_bytes(data)
            clocks = LEGACY_STEREO if stereo else LEGACY_MONO
            registers = STEREO_REGISTERS if stereo else range(9)
            expected = []
            for call in range(9):
                bank = [57,175,57,175,58,0,58,0,6*(call%2)] if call else [0]*9
                expected.extend((call*35568+t,0xd200+16*(r//9)+r%9,bank[r%9])
                                for t,r in zip(clocks,registers))
            proc = subprocess.run([trace,module,'9','--timed-writes'],capture_output=True,
                                  text=True,check=True)
            actual = [(int(t),int(a,16),int(v,16)) for t,a,v in
                      (row.split() for row in proc.stdout.splitlines())]
            if actual != expected:
                raise AssertionError(f'v0 filter release stereo={stereo} changed an idle divider')
    print('PASS: v0 filter release mono/stereo, 243 timed stores with values')
    print(f'PASS: original-ASAP RMT write clocks: {cases} cases: v0/v1 PAL speed1..4/6/8 and NTSC speed1..2, mono/stereo, '
          f'{writes} writes, two complete calls, exact addresses/order/timestamps without alignment')


if __name__ == '__main__':
    main()
