#!/usr/bin/env python3
"""Validate independent stereo filter/bass fixture layouts."""
import unittest

from probe_atari8_rmt_stereo_filters import fixture


class TestStereoFilterFixture(unittest.TestCase):
    def test_layout(self):
        for speed in range(1,5):
            for alternate in (False,True):
                data=fixture(speed,0,1,1,3,alternate)
                self.assertEqual(data[:6],b"\xff\xff\x00\x40\x51\x40")
                module=data[6:]
                self.assertEqual(module[:8],b"RMT8"+bytes((64,4,speed,1)))
                self.assertEqual(module[0x26],0x8a)
                self.assertEqual(module[0x29],0x0a if alternate else 0x8a)
                self.assertEqual(module[0x39],0x06)
                self.assertEqual(module[0x3c],0x06)
                self.assertEqual(module[0x46:0x4e],bytes((0,1,255,255,255,0,255,1)))
                self.assertEqual(module[0x4e:],bytes((0xfe,0,0x46,0x40)))


if __name__=="__main__":
    unittest.main()
