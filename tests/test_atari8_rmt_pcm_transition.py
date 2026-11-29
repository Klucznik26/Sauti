#!/usr/bin/env python3
"""Check the synthetic phase-transition fixture independently of ASAP."""
import unittest

from probe_atari8_rmt_pcm_transition import fixture, wrap


class TestTransitionFixture(unittest.TestCase):
    def test_layout_and_envelope(self):
        for start in (1,25,47):
            for hold in (1,2,4):
                data=fixture(12,100,hold,start)
                self.assertEqual(data[:6],b"\xff\xff\x00\x40"+(0x4000+len(data)-7).to_bytes(2,"little"))
                module=data[6:]
                self.assertEqual(module[:4],b"RMT4")
                sequence=int.from_bytes(module[14:16],"little")-0x4000
                track=module[0x12]+256*module[0x13]-0x4000
                self.assertEqual(module[track:track+4],bytes((0xc0,3,0x3e,63)))
                self.assertEqual(module[sequence:sequence+8],bytes((0,255,255,255,0xfe,0,sequence,0x40)))
                end=module[0x14+2]
                self.assertEqual(module[0x14+3],end)
                envelope=module[0x14+13:0x14+end+3]
                values=[envelope[i+2] for i in range(0,len(envelope),3)]
                self.assertEqual(values,[12]*start+[100]*hold+[12])

    def test_wrapping(self):
        self.assertEqual(wrap(181),-179)
        self.assertEqual(wrap(-181),179)


if __name__=="__main__":
    unittest.main()
