#!/usr/bin/env python3
import unittest
from probe_atari8_rmt_clock_corpus import inspect_rows


def row(index, left, right=None):
    regs = [0] * 9
    regs[8] = left
    if right is not None:
        stereo = [0] * 9
        stereo[8] = right
        regs += stereo
    return str(index) + ' ' + ' '.join(f'{value:02x}' for value in regs)


class ClockCorpusTest(unittest.TestCase):
    def test_mono_changes_ignore_other_audctl_bits(self):
        self.assertEqual(inspect_rows('\n'.join((row(0, 0), row(1, 0x80), row(2, 0x81), row(3, 0x01))), 4), (True, 1))

    def test_stereo_counts_intervals_not_chips(self):
        self.assertEqual(inspect_rows('\n'.join((row(0, 0, 0), row(1, 1, 1), row(2, 1, 0))), 3), (True, 2))
        self.assertEqual(inspect_rows(row(0, 0, 0), 1), (False, 0))

    def test_rejects_bad_rows(self):
        for text, count in ((row(0, 0), 2), (row(1, 0), 1),
                            (row(0, 0) + '\n' + row(1, 0, 0), 2),
                            (row(0, 0).replace('00', '100', 1), 1),
                            ('0 bad', 1)):
            with self.assertRaises(ValueError):
                inspect_rows(text, count)


if __name__ == '__main__':
    unittest.main()
