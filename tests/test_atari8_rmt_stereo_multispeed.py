#!/usr/bin/env python3
"""Validate the generated independent-track stereo fixture layout."""
import unittest

from probe_atari8_rmt_stereo_multispeed import make_retrigger_module


class TestStereoFixture(unittest.TestCase):
    def test_layout(self):
        data=make_retrigger_module(7,10,4,0x80)
        self.assertEqual(data[:2],b"\xff\xff")
        self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(data)-7)
        module=data[6:]
        self.assertEqual(module[:4],b"RMT8")
        left=module[0x12]+256*module[0x14]-0x4000
        right=module[0x13]+256*module[0x15]-0x4000
        seq=int.from_bytes(module[14:16],"little")-0x4000
        self.assertEqual(module[0x1c],0x80)
        self.assertEqual(module[left:right],bytes((0xd8,1,0x3e,2,0x3d,1,0x7e,0xde,1,0x3e,58)))
        self.assertEqual(module[right:seq],bytes((0x98,2,0x3e,3,0xfd,2,0xbe,0x92,2,0x3e,56)))
        self.assertEqual(module[seq:seq+8],bytes((0,255,255,255,1,255,255,255)))
        self.assertEqual(module[seq+8:],bytes((0xfe,0,seq,0x40)))


if __name__=="__main__":
    unittest.main()
