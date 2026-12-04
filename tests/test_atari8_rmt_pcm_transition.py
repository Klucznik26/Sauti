#!/usr/bin/env python3
"""Check the synthetic phase-transition fixture independently of ASAP."""
import unittest
from itertools import product

from probe_atari8_rmt_pcm_transition import fixture, renderer_command, wrap
from probe_atari8_rmt_audctl_switch_phase import switch_fixture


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

    def test_audctl_clock_switch_fixture(self):
        for frequency,speed,mask in product((6,12,31,60),(1,2,3,4),(0x01,0x40)):
            control=switch_fixture(frequency,speed,False,mask)
            changed=switch_fixture(frequency,speed,True,mask)
            differences=[i for i,(a,b) in enumerate(zip(control,changed)) if a!=b]
            self.assertEqual(differences,[6+0x18+5])
            m=changed[6:]
            self.assertEqual(m[5],speed)
            self.assertEqual(m[0x18+5],mask)
            self.assertEqual(m[0x2b+5],0)
            self.assertEqual(m[0x3e:0x46],bytes((0xd8,7,0xd8,3,0xd8,7,0x3e,61)))
            self.assertEqual(m[0x4e:0x52],bytes((0,255,255,255)))
            for base in (0x18,0x2b):
                for offset in (13,16):
                    self.assertEqual(m[base+offset+1:base+offset+3],bytes((0x1a,frequency)))

    def test_wrapping(self):
        self.assertEqual(wrap(181),-179)
        self.assertEqual(wrap(-181),179)

    def test_timed_renderer_is_opt_in(self):
        self.assertEqual(renderer_command("render","source","output"),["render","source","output","2"])
        self.assertEqual(renderer_command("render","source","output",True),
                         ["render","source","output","2","--timed-writes"])
        self.assertEqual(renderer_command("render","source","output",True,35586),
                         ["render","source","output","2","--timed-writes","--preroll=35586"])
        self.assertEqual(renderer_command("render","source","output",True,None,True),
                         ["render","source","output","2","--timed-writes","--init-trace"])

    def test_mute_and_retrigger_layout(self):
        track=bytes((0xc0,3,0x3e,5,0xc0,3,0x3e,57))
        module=fixture(12,12,4,25,track=track,mute=True)[6:]
        offset=module[0x12]+256*module[0x13]-0x4000
        self.assertEqual(module[offset:offset+len(track)],track)
        end=module[0x14+2]
        env=module[0x14+13:0x14+end+3]
        self.assertEqual([env[i] for i in range(0,len(env),3)],
                         [255]*25+[0]*4+[255])
        self.assertTrue(all(env[i+2]==12 for i in range(0,len(env),3)))


if __name__=="__main__":
    unittest.main()
