#!/usr/bin/env python3
"""Check relocation of generated multi-entry table fixtures."""
import random
import sys
import unittest
from pathlib import Path

from probe_atari8_rmt_tables import long_table_case, table_case, v2_fastplay, speed_command

FIXTURE=None


class TestTableFixture(unittest.TestCase):
    def test_v2_fastplay_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        for value in (1,78,100,312,32767):
            data=v2_fastplay(original,value)
            self.assertEqual(data[13],2)
            self.assertEqual(data[:13],original[:13])
            self.assertEqual(data[14:len(original)],original[14:])
            start=len(original)
            self.assertEqual(int.from_bytes(data[start:start+2],"little"),0x2000)
            end=int.from_bytes(data[start+2:start+4],"little")
            payload=data[start+4:-6]
            self.assertEqual(payload,b'RMX1\x9bFASTPLAY '+str(value).encode()+b'\x9b\x00\x60')
            self.assertEqual(end,0x2000+len(payload)-1)
            self.assertEqual(data[-6:],bytes((0xe0,2,0xe1,2,end&255,end>>8)))
        ntsc=v2_fastplay(original,131,True)
        start=len(original)
        self.assertEqual(ntsc[start+4:-6],b'RMX1\x9bNTSC\x9bFASTPLAY 131\x9b\x00\x60')
        end=int.from_bytes(ntsc[start+2:start+4],"little")
        self.assertEqual(end,0x2000+len(ntsc[start+4:-6])-1)
        self.assertEqual(ntsc[-6:],bytes((0xe0,2,0xe1,2,end&255,end>>8)))

    def test_speed_command_layout(self):
        if FIXTURE is None:
            self.skipTest("generated mono fixture not supplied")
        original=FIXTURE.read_bytes()
        for seed in range(100):
            old=table_case(original,random.Random(seed),True)
            speed=(0,1,255)[seed%3]
            data=speed_command(old,speed)
            module=data[6:]
            track=module[0x12]+256*module[0x13]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(module[track:track+2],bytes((0x3f,speed)))
            self.assertEqual(module[track+2:sequence],old[6+track:6+sequence-2])
            self.assertEqual(module[sequence+4:sequence+8],bytes((0xfe,0,sequence&255,(0x4000+sequence)>>8)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)
        for invalid in (-1,256):
            with self.assertRaises(ValueError):
                speed_command(original,invalid)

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
