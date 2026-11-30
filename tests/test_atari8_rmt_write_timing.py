#!/usr/bin/env python3
"""Test interpretation of synthetic ASAP CPU trace lines."""
import unittest

from probe_atari8_rmt_write_timing import direct_write


class TestWriteTrace(unittest.TestCase):
    def test_absolute_stores(self):
        prefix="  0  34 A=3C X=AF Y=07 S=FB P=N-*----- PC=0B33: "
        self.assertEqual(direct_write(prefix+"8D 00 D2  STA $D200"),(0,34,0xd200,0x3c))
        self.assertEqual(direct_write(prefix+"8E 01 D2  STX $D201"),(0,34,0xd201,0xaf))
        self.assertEqual(direct_write(prefix+"8C 08 D2  STY $D208"),(0,34,0xd208,7))
        self.assertIsNone(direct_write(prefix+"99 00 D2  STA $D200,Y"))
        self.assertIsNone(direct_write(prefix+"8D 00 D3  STA $D300"))


if __name__=="__main__":
    unittest.main()
