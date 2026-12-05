#!/usr/bin/env python3
"""Test interpretation of synthetic ASAP CPU trace lines."""
import unittest

from probe_atari8_rmt_write_timing import CallTracker, direct_write


class TestWriteTrace(unittest.TestCase):
    def test_absolute_stores(self):
        prefix="  0  34 A=3C X=AF Y=07 S=FB P=N-*----- PC=0B33: "
        self.assertEqual(direct_write(prefix+"8D 00 D2  STA $D200"),(0,34,0xd200,0x3c))
        self.assertEqual(direct_write(prefix+"8E 01 D2  STX $D201"),(0,34,0xd201,0xaf))
        self.assertEqual(direct_write(prefix+"8C 08 D2  STY $D208"),(0,34,0xd208,7))
        self.assertIsNone(direct_write(prefix+"99 00 D2  STA $D200,Y"))
        self.assertIsNone(direct_write(prefix+"8D 00 D3  STA $D300"))

    def test_interrupted_and_completed_calls(self):
        calls=CallTracker()
        calls.observe(1," 0  9 A=00 X=00 Y=00 PC=D200: D2 CIM")
        calls.observe(1," 1  9 A=00 X=00 Y=00 PC=D200: 20 03 06 JSR $0603")
        calls.observe(1," 8  9 A=00 X=00 Y=00 PC=D203: D2 CIM")
        calls.observe(1," 9  9 A=00 X=00 Y=00 PC=D203: D2 CIM")
        calls.observe(1," 300  9 A=00 X=00 Y=00 PC=D200: 20 03 06 JSR $0603")
        calls.observe(2," 49  9 A=00 X=01 Y=00 PC=08F6: 38 SEC")
        calls.observe(2," 50  9 A=00 X=00 Y=00 PC=D200: 20 03 06 JSR $0603")
        calls.observe(2," 60  9 A=00 X=00 Y=00 PC=D203: D2 CIM")
        self.assertEqual(calls.completed,2)
        self.assertEqual(calls.interrupted,[((1,34209),(2,5709))])
        self.assertIn("PC=08F6: 38 SEC",calls.interrupted_at[0])


if __name__=="__main__":
    unittest.main()
