#!/usr/bin/env python3
"""Check synthetic polyphonic retrigger module construction."""
import random
import unittest

from probe_atari8_rmt_polyphonic_effects import make_case, retrigger_fixture


class TestPolyphonicFixture(unittest.TestCase):
    def test_retrigger_layout(self):
        data=retrigger_fixture(4)
        module=data[6:]
        self.assertEqual(data[:2],b"\xff\xff")
        self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)
        self.assertEqual(module[:8],b"RMT8"+bytes((64,4,4,1)))
        self.assertEqual(module[0x14:0x18],bytes((0x3e,0x45,0x40,0x40)))
        self.assertEqual(module[0x3e:0x45],bytes((0xd8,3,0x7e,0xde,3,0x3e,61)))
        self.assertEqual(module[0x45:0x4c],bytes((0xd8,7,0xbe,0xd2,7,0x3e,60)))
        sequence=int.from_bytes(module[14:16],"little")-0x4000
        self.assertEqual(sequence,0x4c)
        self.assertEqual(module[sequence+8:],bytes((0xfe,0,sequence,0x40)))

    def test_random_case_preserves_retrigger_tracks(self):
        first=make_case(random.Random(7),True)
        second=make_case(random.Random(7),True)
        self.assertEqual(first,second)
        self.assertEqual(first[6+0x3e:6+0x4c],retrigger_fixture(first[12])[6+0x3e:6+0x4c])
        self.assertTrue(any(value!=255 for value in first[6+0x4c:6+0x54]))


if __name__=="__main__":
    unittest.main()
