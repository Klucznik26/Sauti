#!/usr/bin/env python3
"""Optional external-source controls for complete ASAP hardware-write capture."""
import argparse
from collections import defaultdict
from pathlib import Path
import struct
import tempfile
import unittest

from probe_atari8_asap_writes import capture, instrument


def fixture(stereo=False, ntsc=False):
    header = b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\n'
    if stereo:
        header += b'STEREO\r\n'
    if ntsc:
        header += b'NTSC\r\n'
    init = bytes.fromhex('a9 03 8d 0f d2 a9 00 8d 08 d2 60')
    # Indexed STA; STX; indirect indexed STA; RMW dummy/final writes;
    # STY; STX; mirrored POKEY address. Earlier text-trace tools miss forms.
    player = bytes.fromhex('a9 12 a2 01 9d ff d1 a2 00 8e 02 d2 '
                           'a9 00 85 80 a9 d2 85 81 a0 01 a9 a5 91 80 '
                           'ee 0e d2 8c 03 d2 8e 04 d2 a9 55 8d 20 d2 60')

    def segment(address, data):
        return struct.pack('<HH', address, address + len(data) - 1) + data

    return header + b'\xff\xff' + segment(0x2000, init) + segment(0x2100, player)


class AsapWriteTests(unittest.TestCase):
    def test_refuses_unreviewed_external_source(self):
        with self.assertRaisesRegex(ValueError, 'unreviewed'):
            instrument(b'changed source', '', True)

    def test_write_forms_and_nonperturbing_capture(self):
        for stereo, ntsc in ((False, False), (True, True)):
            with self.subTest(stereo=stereo, ntsc=ntsc), tempfile.TemporaryDirectory() as name:
                root = Path(name)
                module = root / 'forms.sap'
                module.write_bytes(fixture(stereo, ntsc))
                report = capture(ARGS.asap_source, module, root / 'capture',
                                 milliseconds=40, converter=ARGS.asapconv)
                self.assertEqual(report['channels'], 2 if stereo else 1)
                self.assertTrue(report['hooked_plain_pcm_identical'])
                self.assertEqual(report['init_writes'], 2)
                self.assertGreater(report['player_calls'], 0)
                calls = defaultdict(list)
                dispatches = {}
                first_write = {}
                for line in (root / 'capture' / 'trace.tsv').read_text().splitlines():
                    row = line.split('\t')
                    if row[0] == 'P':
                        dispatches[int(row[2])] = int(row[3])
                    if row[0] == 'W' and row[1] == '1':
                        calls[int(row[2])].append((int(row[4], 16), int(row[5], 16)))
                        first_write.setdefault(int(row[2]), int(row[3]))
                # First dispatch occurs at h9: JSR6 + LDA#2 + LDX#2 +
                # STA abs,X5, before the first h25 DRAM refresh slot.
                # ASAP timestamps the completed write cycle, as Sauti does.
                self.assertEqual(first_write[1] - dispatches[1], 15)
                self.assertEqual(len(calls), report['player_calls'])
                for events in calls.values():
                    self.assertEqual(events, [(0xd200, 0x12), (0xd202, 0), (0xd201, 0xa5),
                                              (0xd20e, 0xff), (0xd20e, 0), (0xd203, 1),
                                              (0xd204, 0), (0xd220, 0x55)])
                # Trace truncation or dropping indexed/RMW/mirrored writes
                # cannot pass merely because audible output remains similar.
                self.assertEqual(report['playback_writes'], 8 * report['player_calls'])
                with self.assertRaises(FileExistsError):
                    capture(ARGS.asap_source, module, root / 'capture', milliseconds=40)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--asap-source', type=Path, required=True)
    parser.add_argument('--asapconv', type=Path)
    ARGS, remaining = parser.parse_known_args()
    unittest.main(argv=[__file__, *remaining])
