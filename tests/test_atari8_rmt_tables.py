#!/usr/bin/env python3
"""Check relocation of generated multi-entry table fixtures."""
import random
import sys
import unittest
from pathlib import Path

from probe_atari8_rmt_tables import long_table_case, table_case, zero_speed_command

FIXTURE=None


class TestTableFixture(unittest.TestCase):
    def test_zero_speed_command_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        for seed in range(100):
            old=table_case(original,random.Random(seed),True)
            data=zero_speed_command(old)
            module=data[6:]
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(module[track:track+2],b'\x3f\x00')
            self.assertEqual(module[track+2:sequence],old[6+track:6+sequence-2])
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,sequence&255,(0x4000+sequence)>>8)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)

    def test_crossing_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        endings=set()
        for seed in range(100):
            data=long_table_case(original,random.Random(seed),True)
            module=data[6:]
            end=module[0x16]
            endings.add(end)
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(track,0x14+end+3)
            self.assertEqual(sequence,track+4)
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,(0x4000+sequence)&255,(0x4000+sequence)>>8)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)
        self.assertEqual(endings,{254,255})

    def test_long_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        crossed_page=False
        full_instrument=False
        for seed in range(300):
            data=long_table_case(original,random.Random(seed))
            module=data[6:]
            length=module[0x14]-11
            end=module[0x16]
            loop=module[0x17]
            self.assertLessEqual(12,module[0x15])
            self.assertLessEqual(module[0x15],module[0x14])
            self.assertGreaterEqual(end,12+length)
            self.assertEqual((end-12-length)%3,0)
            self.assertGreaterEqual(loop,12+length)
            self.assertLessEqual(loop,end)
            self.assertEqual((loop-12-length)%3,0)
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(track,0x14+end+3)
            self.assertEqual(sequence,track+4)
            self.assertEqual(module[track+1:track+4],original[6+0x28:6+0x2b])
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,(0x4000+sequence)&255,(0x4000+sequence)>>8)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)
            crossed_page|=track>=256
            full_instrument|=end+3==256
        self.assertTrue(crossed_page)
        self.assertTrue(full_instrument)

    def test_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        for seed in range(100):
            data=table_case(original,random.Random(seed))
            module=data[6:]
            length=module[0x14]-11
            self.assertGreaterEqual(length,2)
            self.assertLessEqual(length,5)
            self.assertLessEqual(12,module[0x15])
            self.assertLessEqual(module[0x15],module[0x14])
            self.assertEqual(module[0x16],15+length)
            self.assertEqual(module[0x17],12+length)
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(track,0x26+length)
            self.assertEqual(sequence,0x2a+length)
            self.assertEqual(module[track+1:track+4],original[6+0x28:6+0x2b])
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,sequence,0x40)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)

    def test_retrigger_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        for seed in range(100):
            data=table_case(original,random.Random(seed),True)
            module=data[6:]
            length=module[0x14]-11
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(track,0x26+length)
            self.assertEqual(sequence,0x2d+length)
            self.assertEqual(module[track+2:track+7],bytes((0x7e,0xd8,3,0x3e,61)))
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,sequence,0x40)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)


if __name__=="__main__":
    if len(sys.argv)>1:
        FIXTURE=Path(sys.argv.pop())
    unittest.main()
