#!/usr/bin/env python3
"""Validate addresses and ordering in generated early-end fixtures."""
import sys
import unittest
from pathlib import Path

from probe_atari8_rmt_early_end import fixture

SOURCE=None


class EarlyEndFixtureTest(unittest.TestCase):
    def test_replacement_layout(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        for channel in range(7):
            for reverse in (False,True):
                for kind in ('volume','note'):
                    data=fixture(SOURCE.read_bytes(),2,channel,5,reverse,True,False,False,True,kind)
                    m=data[6:]
                    self.assertEqual(int.from_bytes(m[12:14],'little'),0x4016)
                    ptrs=[m[0x12+i]+256*m[0x16+i]-0x4000 for i in range(4)]
                    sequence=int.from_bytes(m[14:16],'little')-0x4000
                    expected=bytes((0xbd,0,0x3e,7)) if kind=='volume' else bytes((0x12,2,0x3e,7))
                    self.assertEqual(m[ptrs[3]:sequence],expected)
                    second=[255]*8
                    second[0]=2
                    second[channel+(1 if reverse else 0)]=3
                    self.assertEqual(m[sequence+8:sequence+16],bytes(second))

    def test_stereo_layout(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        for channel in range(7):
            for reverse in (False,True):
                data=fixture(SOURCE.read_bytes(),2,channel,5,reverse,True,False,True,True)
                m=data[6:]
                sequence=int.from_bytes(m[14:16],'little')-0x4000
                first=[255]*8
                first[channel]=1 if reverse else 0
                first[channel+1]=0 if reverse else 1
                self.assertEqual(m[:4],b'RMT8')
                self.assertEqual(m[sequence:sequence+16],bytes(first)*2)
                self.assertEqual(m[sequence+16:sequence+24],bytes((2,255,255,255,255,255,255,255)))
                target=0x4000+sequence+16
                self.assertEqual(m[sequence+24:sequence+28],bytes((0xfe,2,target&255,target>>8)))
                self.assertEqual(int.from_bytes(data[4:6],'little'),0x4000+len(m)-1)

    def test_chain_layout(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        data=fixture(SOURCE.read_bytes(),1,1,2,False,True,False,True)
        m=data[6:]
        sequence=int.from_bytes(m[14:16],'little')-0x4000
        self.assertEqual(m[sequence:sequence+8],bytes((255,0,1,255))*2)
        self.assertEqual(m[sequence+8:sequence+12],bytes((2,255,255,255)))
        target=0x4000+sequence+8
        self.assertEqual(m[sequence+12:sequence+16],bytes((0xfe,2,target&255,target>>8)))
        self.assertEqual(int.from_bytes(data[4:6],'little'),0x4000+len(m)-1)

    def test_active_layout(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        for note in (False,True):
            data=fixture(SOURCE.read_bytes(),2,1,5,False,True,note)
            m=data[6:]
            ptr=[m[0x12+i]+256*m[0x15+i]-0x4000 for i in range(3)]
            self.assertEqual(m[ptr[0]:ptr[1]],
                             bytes((0xd8,3,0x3f,5,0x1e if note else 0x7d,3 if note else 0,0x3e,6)))
            self.assertEqual(m[ptr[1]:ptr[2]],bytes((0xd2,3,0xff)))

    def test_layout(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        original=SOURCE.read_bytes()
        for speed in range(1,5):
            for channel in range(3):
                for tempo in (0,1,2,5):
                  for end_first in (False,True):
                    data=fixture(original,speed,channel,tempo,end_first)
                    m=data[6:]
                    self.assertEqual(int.from_bytes(data[4:6],'little'),0x4000+len(m)-1)
                    self.assertEqual(m[4:7],bytes((8,3,speed)))
                    ptrs=[m[0x12+i]+256*m[0x15+i]-0x4000 for i in range(3)]
                    self.assertEqual(m[ptrs[0]:ptrs[1]],bytes((0x3f,tempo,0xd8,3,0x3e,7)))
                    self.assertEqual(m[ptrs[1]:ptrs[2]],b'\xff')
                    sequence=int.from_bytes(m[14:16],'little')-0x4000
                    self.assertEqual(m[ptrs[2]:sequence],bytes((0xde,3,0x7e,0xd2,3,0x3e,5)))
                    first=[255]*4
                    first[channel]=1 if end_first else 0
                    first[channel+1]=0 if end_first else 1
                    self.assertEqual(m[sequence:sequence+4],bytes(first))
                    self.assertEqual(m[sequence+4:sequence+8],bytes((2,255,255,255)))
                    self.assertEqual(m[sequence+8:sequence+12],
                                     bytes((0xfe,1,(sequence+4)&255,(0x4000+sequence+4)>>8)))


if __name__=='__main__':
    if len(sys.argv)>1:
        SOURCE=Path(sys.argv.pop())
    unittest.main()
