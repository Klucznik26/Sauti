#!/usr/bin/env python3
"""Self-contained controls for playback write capture and same-INIT replay."""
import argparse
import struct
import subprocess
import tempfile
import unittest
import wave
from pathlib import Path

from probe_atari8_rmt_pcm_transition import fixture


def sap_fixture(stereo=False):
    header = b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\n'
    if stereo:
        header += b'STEREO\r\n'
    init = bytearray()
    for register, value in ((15, 3), (0, 0), (1, 0x4f), (4, 1), (5, 0xaf), (8, 0x64)):
        init.extend((0xa9, value, 0x8d, register, 0xd2))
    init.append(0x60)
    player = bytes((0xe6, 0x80, 0xa5, 0x80, 0x8d, 0, 0xd2, 0x60))
    def segment(address, data):
        return struct.pack('<HH', address, address + len(data) - 1) + data
    return header + b'\xff\xff' + segment(0x2000, init) + segment(0x2100, player)


class WriteReplayTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def run_tool(self, *args):
        result = subprocess.run([str(x) for x in args], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout

    def test_native_schedules_capture_same_logical_writes(self):
        source = self.root / 'control.rmt'
        source.write_bytes(fixture(7, 19, 1, 1))
        traces = []
        for flags in ((), ('--timed-writes',)):
            rows = self.run_tool(ARGS.rmt_trace, source, 3, *flags).splitlines()
            events = [(int(t), int(a, 16), int(v, 16)) for t, a, v in map(str.split, rows)]
            self.assertGreater(len(events), 9)
            self.assertEqual(events, sorted(events, key=lambda event: event[0]))
            self.assertTrue(all(0xd200 <= a <= 0xd208 and 0 <= v <= 255 for _, a, v in events))
            traces.append(events)
        self.assertEqual([x[1:] for x in traces[0]], [x[1:] for x in traces[1]])
        self.assertEqual(len({t for t, _, _ in traces[0][:9]}), 1)
        self.assertGreater(len({t for t, _, _ in traces[1][:9]}), 1)

    def trace_sap(self, stereo=False):
        source = self.root / ('stereo.sap' if stereo else 'mono.sap')
        source.write_bytes(sap_fixture(stereo))
        output = self.run_tool(ARGS.sap_trace, source, -1, 'frame-restart', 0, 5, '--writes')
        self.assertIn('# trace_version=2;', output)
        self.assertIn('capped=0 completed=5', output)
        snapshots = [line.split('\t') for line in output.splitlines() if line.startswith('B\t')]
        self.assertEqual(len(snapshots), 6)
        for row in snapshots:
            self.assertEqual(len(row), 12 + 7 * (2 if stereo else 1))
            for offset in range(12, len(row), 7):
                polys = list(map(int, row[offset + 6].split(',')))
                self.assertEqual(len(polys), 3)
                self.assertTrue(all(0 <= value <= limit for value, limit in zip(polys, (15, 31, 0x1ffff))))
        return source, output

    def test_stereo_snapshot_uses_shared_polynomial(self):
        self.trace_sap(True)

    def test_guest_and_captured_writes_produce_identical_pcm(self):
        source, output = self.trace_sap()
        rows = [line.split('\t') for line in output.splitlines() if line.startswith('W\t')]
        self.assertEqual(len(rows), 5)
        times = [int(row[2]) for row in rows]
        self.assertEqual(times, sorted(times))
        events = self.root / 'events.txt'
        events.write_text(''.join(f'{row[2]} {row[3]} {row[4]}\n' for row in rows))
        pcm = []
        for name, flags in (('guest', ()), ('replay', (f'--replay-writes={events}',))):
            target = self.root / (name + '.wav')
            self.run_tool(ARGS.sap_render, source, target, 80, '--milliseconds', '--frame-restart', *flags)
            with wave.open(str(target), 'rb') as wav:
                self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()),
                                 (1, 2, 48000, 3840))
                pcm.append(wav.readframes(wav.getnframes()))
        self.assertTrue(any(pcm[0]))
        self.assertEqual(pcm[0], pcm[1])
        # A missing playback trace must be audible in this control: equality
        # above must not pass merely because INIT dominates an inert fixture.
        events.write_text('')
        target = self.root / 'no-writes.wav'
        self.run_tool(ARGS.sap_render, source, target, 80, '--milliseconds',
                      '--frame-restart', f'--replay-writes={events}')
        with wave.open(str(target), 'rb') as wav:
            self.assertNotEqual(pcm[0], wav.readframes(wav.getnframes()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    for option in ('rmt-trace', 'sap-trace', 'sap-render'):
        parser.add_argument('--' + option, required=True)
    ARGS, remaining = parser.parse_known_args()
    unittest.main(argv=[__file__, *remaining])
