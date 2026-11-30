#!/usr/bin/env python3
"""Validate the independently generated linked-voice fixtures."""
import unittest
from probe_atari8_rmt_linked_slide import fixture
from probe_atari8_rmt_stereo_slide_change import configure_module, make_module


class LinkedSlideFixtureTest(unittest.TestCase):
    def test_delayed_borrow_and_release(self):
        data=fixture(0x40,5,7,2,4,delay=4)
        module=memoryview(data)[6:]
        tracks=[(module[0x14+i] | module[0x16+i]<<8)-0x4000 for i in range(2)]
        self.assertEqual(bytes(module[tracks[0]:tracks[0]+4]),bytes((0x58,1,0x3e,63)))
        self.assertEqual(bytes(module[tracks[1]:tracks[1]+10]),
                         bytes((0x3e,4,0xcc,7,0x3e,7,0x3d,0,0x3e,49)))
        seq=int.from_bytes(module[14:16],'little')-0x4000
        self.assertEqual(bytes(module[seq:seq+8]),bytes((255,255,0,1,255,255,0,1)))

    def test_alternating_control_and_dac(self):
        data=fixture(0x10,15,3,0,1,alternating=True)
        module=memoryview(data)[6:]
        inst=int.from_bytes(module[0x10:0x12],'little')-0x4000
        self.assertEqual(bytes(module[inst+13:inst+19]),bytes((0xff,0x1a,20,0x55,0x1a,100)))
        data=fixture(0x10,15,3,0,1,dac=True,modern=True)
        module=memoryview(data)[6:]
        inst=int.from_bytes(module[0x10:0x12],'little')-0x4000
        self.assertEqual(bytes(module[inst+13:inst+19]),bytes((0xff,0x7a,0xff,0xff,0x7a,0xff)))

    def test_lower_voice_retrigger_is_encoded(self):
        data=fixture(0x10,15,7,0,4,low_retrigger=True)
        module=memoryview(data)[6:]
        track=(module[0x14] | module[0x16]<<8)-0x4000
        self.assertEqual(bytes(module[track:track+8]),bytes((0xd8,3,0x3e,2,0xdc,3,0x3e,60)))

    def test_slide_change_pause_relocates_tracks_and_sequence(self):
        data=configure_module(make_module(10,10,4,0x18,5),5,4,True,9,True,3)
        module=memoryview(data)[6:]
        self.assertEqual(len(module),0x41)
        self.assertEqual((module[5],module[0x1d],module[0x24],module[0x26]),(5,0x40,0x14,0x99))
        self.assertEqual(bytes(module[0x29:0x2f]),bytes((0x98,2,0x3e,3,0x1e,1)))
        self.assertEqual(module[0x13],0x31)
        self.assertEqual(int.from_bytes(module[14:16],'little'),0x4035)
        self.assertEqual(int.from_bytes(module[-2:],'little'),0x4035)


if __name__=='__main__':
    unittest.main()
