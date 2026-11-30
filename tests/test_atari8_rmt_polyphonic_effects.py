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

    def test_instrument_switch_layout(self):
        data=retrigger_fixture(2,True)
        module=data[6:]
        sequence=int.from_bytes(module[14:16],"little")-0x4000
        self.assertEqual(module[0x14:0x18],bytes((0x3e,0x46,0x40,0x40)))
        self.assertEqual(module[0x3e:0x46],bytes((0xd8,3,0x7d,1,0xde,7,0x3e,61)))
        self.assertEqual(module[0x46:0x4e],bytes((0xd8,7,0xbd,2,0xd2,3,0x3e,61)))
        self.assertEqual(sequence,0x4e)
        self.assertEqual(module[sequence+8:],bytes((0xfe,0,sequence,0x40)))
        random_case=make_case(random.Random(7),switch=True)
        self.assertEqual(random_case[6+0x3e:6+0x4e],data[6+0x3e:6+0x4e])

    def test_tempo_jump_layout(self):
        data=retrigger_fixture(3,tempo=True)
        module=data[6:]
        sequence=int.from_bytes(module[14:16],"little")-0x4000
        self.assertEqual(module[0x14:0x18],bytes((0x3e,0x49,0x40,0x40)))
        self.assertEqual(module[0x3e:0x49],bytes((0x3f,2,0xd8,3,0x7e,0x3f,5,0xde,7,0xbf,0)))
        self.assertEqual(module[0x49:0x54],bytes((0x3f,3,0xd8,7,0xbe,0x3f,1,0xd2,3,0xbf,0)))
        self.assertEqual(sequence,0x54)
        self.assertEqual(module[sequence+8:],bytes((0xfe,0,sequence,0x40)))
        case=make_case(random.Random(42),tempo=True)
        self.assertEqual(case[6+sequence:6+sequence+2],bytes((0,1)))


if __name__=="__main__":
    unittest.main()
