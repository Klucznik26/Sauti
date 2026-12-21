#!/usr/bin/env python3
"""Authored positive/negative controls for exact SAP bank extraction."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

from recover_atari8_mpt_bank import recover


def segment(start, payload):
    return struct.pack('<HH', start, start+len(payload)-1)+payload


def fixture(trailing=b''):
    module = b'\xff\xff'+segment(0xa000, b'MPT!')
    header = bytearray(32)
    header[0], header[16] = 0x10, 0x11
    bank = bytes(header)+bytes(range(256))+trailing
    sap = b'SAP\r\nTYPE D\r\n'+module+segment(0x0fe0, bank)
    return sap, module, bank


class TestExactBank(unittest.TestCase):
    def test_noncanonical_end_and_trailing_bytes_are_unchanged(self):
        sap, native, expected = fixture(b'\x99\x55\x77')
        bank, details = recover(sap, native)
        self.assertEqual(bank, expected)
        self.assertEqual(details, {'segment_start': 0x0fe0,
                                  'segment_end': 0x1102, 'sample_count': 1,
                                  'used_bytes': 288, 'trailing_bytes': 3})

    def test_lf_header(self):
        sap, native, expected = fixture()
        prefix, binary = sap.split(b'\xff\xff', 1)
        actual, _ = recover(prefix.replace(b'\r\n', b'\n')+b'\xff\xff'+binary, native)
        self.assertEqual(actual, expected)

    def test_every_truncation_rejected(self):
        sap, native, _ = fixture()
        for size in range(len(sap)):
            with self.subTest(size=size), self.assertRaises(ValueError):
                recover(sap[:size], native)

    def test_complete_short_segment_cannot_pad_declared_sample(self):
        sap, native, bank = fixture()
        short = b'SAP\r\nTYPE D\r\n'+native+segment(0x0fe0, bank[:-1])
        with self.assertRaisesRegex(ValueError, 'padding is forbidden'):
            recover(short, native)

    def test_wrong_native_module(self):
        sap, native, _ = fixture()
        with self.assertRaisesRegex(ValueError, 'unchanged first'):
            recover(sap, native[:-1]+b'?')

    def test_overlapping_later_segment(self):
        sap, native, _ = fixture()
        with self.assertRaisesRegex(ValueError, 'overlapping'):
            recover(sap+segment(0x1000, b'x'), native)

    def test_discontinuous_or_reversed_table(self):
        _, native, bank = fixture()
        for first, stop in ((0x12, 0x13), (0x10, 0x10), (0x10, 0x0f)):
            changed = bytearray(bank)
            changed[0], changed[16] = first, stop
            with self.subTest(first=first, stop=stop), self.assertRaises(ValueError):
                recover(b'SAP\r\nTYPE D\r\n'+native+segment(0x0fe0, changed), native)

    def test_table_hole(self):
        _, native, bank = fixture()
        changed = bytearray(bank)
        changed[2], changed[18] = 0x11, 0x12
        with self.assertRaisesRegex(ValueError, 'after table terminator'):
            recover(b'SAP\r\nTYPE D\r\n'+native+segment(0x0fe0, changed), native)

    def test_all_sixteen_samples(self):
        _, native, _ = fixture()
        bank = bytes(range(0x10, 0x20))+bytes(range(0x11, 0x21))+bytes(4096)
        actual, details = recover(b'SAP\r\nTYPE D\r\n'+native+segment(0x0fe0, bank), native)
        self.assertEqual(actual, bank)
        self.assertEqual(details['sample_count'], 16)
        self.assertEqual(details['trailing_bytes'], 0)

    def test_wrong_type_and_missing_bank(self):
        sap, native, _ = fixture()
        for bad in (sap.replace(b'TYPE D', b'TYPE B'), b'SAP\r\nTYPE D\r\n'+native):
            with self.assertRaises(ValueError):
                recover(bad, native)

    def test_cli_preserves_existing_directory_and_rejects_bad_variant(self):
        sap, native, bank = fixture(b'abc')
        tool = Path(__file__).with_name('recover_atari8_mpt_bank.py')
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            source, module = root/'source.sap', root/'source.md1'
            source.write_bytes(sap)
            module.write_bytes(native)
            output = root/'out'
            cmd = [sys.executable, str(tool), str(source), str(module), str(output), '--bank', 'd15']
            first = subprocess.run(cmd, capture_output=True)
            self.assertEqual(first.returncode, 0, first.stderr)
            self.assertEqual((output/'recovered.d15').read_bytes(), bank)
            self.assertEqual((output/'recovered.md1').read_bytes(), native)
            report = (output/'report.json').read_bytes()
            self.assertFalse(json.loads(report)['playback_accepted'])
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual((output/'report.json').read_bytes(), report)
            md2 = root/'source.md2'
            md2.write_bytes(native)
            cmd[3], cmd[4] = str(md2), str(root/'bad')
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertFalse((root/'bad').exists())
            self.assertEqual(source.read_bytes(), sap)
            self.assertEqual(module.read_bytes(), native)


if __name__ == '__main__':
    unittest.main()
