#!/usr/bin/env python3
"""Check synthetic polyphonic retrigger module construction."""
import random
import unittest

from probe_atari8_rmt_polyphonic_effects import expand_tables, make_case, randomize_notes, retrigger_fixture


class TestPolyphonicFixture(unittest.TestCase):
    def test_random_note_layout(self):
        notes=set()
        for mode,offsets in (({},(0,)),({'retrigger':True},(0,3)),
                             ({'switch':True},(0,4)),({'tempo':True},(2,7))):
            rng=random.Random(20261223)
            for seed in range(100):
                original=make_case(random.Random(seed),**mode)
                data=randomize_notes(original,rng,**mode)
                module=original[6:]
                allowed=set()
                for track in range(2):
                    address=module[0x14+track]+256*module[0x16+track]-0x4000
                    for relative in offsets:
                        pos=6+address+relative
                        allowed.add(pos)
                        self.assertEqual(data[pos]&0xc0,original[pos]&0xc0)
                        self.assertLessEqual(data[pos]&63,60)
                        notes.add(data[pos]&63)
                self.assertEqual(len(data),len(original))
                for index in range(len(data)):
                    if index not in allowed:
                        self.assertEqual(data[index],original[index])
        self.assertEqual(notes,set(range(61)))

    def test_wide_cases(self):
        rng=random.Random(20261214)
        audctl=set(); controls=set(); commands=set(); filters=set()
        for _ in range(1000):
            data=make_case(rng,switch=True,wide=True)
            m=data[6:]
            self.assertEqual(m[:4],b'RMT8')
            self.assertEqual(m[0x14:0x18],bytes((0x3e,0x46,0x40,0x40)))
            self.assertEqual(m[0x3e:0x4e],retrigger_fixture(m[6],True)[6+0x3e:6+0x4e])
            sequence=int.from_bytes(m[14:16],'little')-0x4000
            self.assertEqual(sequence,0x4e)
            self.assertTrue(any(x!=255 for x in m[sequence:sequence+8]))
            for base in (0x18,0x2b):
                audctl.add(m[base+5]); controls.add(m[base+4]>>6)
                for offset in (13,16):
                    byte=m[base+offset+1]
                    commands.add((byte>>4)&7); filters.add(bool(byte&0x80))
        self.assertEqual(audctl,set(range(256)))
        self.assertEqual(controls,set(range(4)))
        self.assertEqual(commands,set(range(8)))
        self.assertEqual(filters,{False,True})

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

    def test_two_expanded_instruments(self):
        for seed in range(100):
            original=make_case(random.Random(seed),switch=True)
            data=expand_tables(original,random.Random(seed+1000))
            old=original[6:]; module=data[6:]
            ins0=0x18; extra0=module[ins0]-12
            ins1=int.from_bytes(module[0x12:0x14],"little")-0x4000
            self.assertEqual(ins1,0x2b+extra0)
            extra1=module[ins1]-12
            self.assertTrue(1<=extra0<=4 and 1<=extra1<=4)
            for base,extra,oldbase in ((ins0,extra0,0x18),(ins1,extra1,0x2b)):
                self.assertTrue(12<=module[base+1]<=module[base])
                self.assertEqual(module[base+2],16+extra)
                self.assertEqual(module[base+3],13+extra)
                self.assertEqual(module[base+13+extra:base+19+extra],old[oldbase+13:oldbase+19])
            track0=module[0x14]+256*module[0x16]-0x4000
            track1=module[0x15]+256*module[0x17]-0x4000
            sequence=int.from_bytes(module[14:16],"little")-0x4000
            self.assertEqual(track0,0x3e+extra0+extra1)
            self.assertEqual(track1,0x46+extra0+extra1)
            self.assertEqual(module[track0:sequence],old[0x3e:0x4e])
            self.assertEqual(module[sequence:sequence+8],old[0x4e:0x56])
            self.assertEqual(module[sequence+8:],bytes((0xfe,0,sequence,0x40)))
            self.assertEqual(int.from_bytes(data[4:6],"little"),0x4000+len(module)-1)


if __name__=="__main__":
    unittest.main()
