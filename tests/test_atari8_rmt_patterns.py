#!/usr/bin/env python3
"""Validate the layout of generated multi-pattern RMT fixtures."""
import random
import unittest

from probe_atari8_rmt_patterns import generated


def word(data, offset):
    return int.from_bytes(data[offset:offset+2], 'little')


class PatternFixtures(unittest.TestCase):
    def test_multiple_instrument_tables(self):
        observed=set()
        for seed in range(100):
            m=generated(random.Random(seed),8,True,8,True,False,True)[6:]
            low=word(m,10)-0x4000; high=word(m,12)-0x4000
            tracks=[m[low+i]+256*m[high+i]-0x4000 for i in range(8)]
            instruments=[word(m,16+2*i)-0x4000 for i in range(8)]
            for start,end in zip(instruments,instruments[1:]+[tracks[0]]):
                length=m[start]-11
                observed.add(length)
                self.assertGreaterEqual(length,2)
                self.assertLessEqual(length,7)
                self.assertEqual(end-start,18+length)
                self.assertGreaterEqual(m[start+1],12)
                self.assertLessEqual(m[start+1],m[start])
                self.assertEqual(m[start+2],15+length)
                self.assertEqual(m[start+3],12+length)
        self.assertEqual(observed,set(range(2,8)))

    def test_extended_pauses_and_lengths(self):
        lengths=set(); pauses=set()
        for seed in range(100):
            m=generated(random.Random(seed),8,True,8,True,True)[6:]
            lengths.add(m[4])
            low=word(m,10)-0x4000; high=word(m,12)-0x4000
            seq=word(m,14)-0x4000
            tracks=[m[low+i]+256*m[high+i]-0x4000 for i in range(8)]
            for start,end in zip(tracks,tracks[1:]+[seq]):
                pos=start
                while pos<end:
                    code=m[pos]; pos+=1
                    if code==0xff:
                        break
                    if code==0xbf:
                        pos+=1
                        break
                    if code in (0x3f,0x3e):
                        self.assertLess(pos,end)
                        if code==0x3e:
                            pauses.add(m[pos])
                            self.assertNotEqual(m[pos],0)
                        pos+=1
                    elif (code&0x3f)<0x3e:
                        self.assertLess(pos,end)
                        pos+=1
                self.assertEqual(pos,end)
        self.assertEqual(lengths,{0,8,32,64,128,255})
        self.assertEqual(pauses,{1,3,4,16,63,127,255})

    def test_multiple_instrument_layout(self):
        for count in range(2,9):
            for seed in range(20):
                m=generated(random.Random(seed),8,True,count)[6:]
                low=word(m,10)-0x4000
                high=word(m,12)-0x4000
                seq=word(m,14)-0x4000
                self.assertEqual(low,16+2*count)
                self.assertEqual(high,low+8)
                instruments=[word(m,16+2*i)-0x4000 for i in range(count)]
                self.assertEqual(instruments,list(range(high+8,high+8+19*count,19)))
                tracks=[m[low+i]+256*m[high+i]-0x4000 for i in range(8)]
                self.assertEqual(tracks[0],instruments[-1]+19)
                for index,(start,end) in enumerate(zip(tracks,tracks[1:]+[seq])):
                    pos=start
                    while pos<end:
                        code=m[pos]; pos+=1
                        if code==0x3f:
                            pos+=1
                            continue
                        if code in (0xbf,0xff):
                            break
                        if (code&0x3f)<0x3e:
                            self.assertLess(pos,end)
                            if (code&0x3f)<0x3d:
                                self.assertEqual(m[pos]>>2,index%count)
                            pos+=1

    def test_switch_instruments(self):
        changed=0
        for seed in range(50):
            m=generated(random.Random(seed),8,True,8,True)[6:]
            low=word(m,10)-0x4000; high=word(m,12)-0x4000
            seq=word(m,14)-0x4000
            tracks=[m[low+i]+256*m[high+i]-0x4000 for i in range(8)]
            for start,end in zip(tracks,tracks[1:]+[seq]):
                instruments=set(); pos=start
                while pos<end:
                    code=m[pos]; pos+=1
                    if code==0x3f:
                        pos+=1
                        continue
                    if code in (0xbf,0xff):
                        break
                    if (code&0x3f)<0x3e:
                        if (code&0x3f)<0x3d:
                            instruments.add(m[pos]>>2)
                        pos+=1
                self.assertTrue(all(i<8 for i in instruments))
                changed+=len(instruments)>1
        self.assertGreater(changed,100)
    def test_backward_track_jumps(self):
        jumps=0
        for seed in range(100):
            m=generated(random.Random(seed),8,True)[6:]
            low=word(m,10)-0x4000
            high=word(m,12)-0x4000
            seq=word(m,14)-0x4000
            addresses=[m[low+i]+256*m[high+i]-0x4000 for i in range(8)]
            for start,end in zip(addresses,addresses[1:]+[seq]):
                pos=start
                row_starts=set()
                while pos<end:
                    row_starts.add(pos-start)
                    first=m[pos]; pos+=1
                    if first==0xbf:
                        self.assertLess(pos,end)
                        target=m[pos]; pos+=1
                        self.assertIn(target,row_starts-{pos-start-2})
                        self.assertEqual(pos,end)
                        jumps+=1
                        break
                    if first==0xff:
                        self.assertEqual(pos,end)
                        break
                    if first==0x3f:
                        self.assertLess(pos,end)
                        pos+=1
                        self.assertLess(pos,end)
                        first=m[pos]; pos+=1
                    if (first&0x3f)<0x3e:
                        self.assertLess(pos,end)
                        pos+=1
                self.assertEqual(pos,end)
        self.assertGreater(jumps,100)

    def test_track_and_sequence_layout(self):
        for count in range(2,9):
            for seed in range(20):
                data=generated(random.Random(seed),count)
                m=data[6:]
                self.assertEqual(word(data,4),0x4000+len(m)-1)
                low=word(m,10)-0x4000
                high=word(m,12)-0x4000
                seq=word(m,14)-0x4000
                self.assertEqual(high-low,count)
                instrument_addresses=[word(m,16+i*2)-0x4000 for i in range(2)]
                self.assertLess(instrument_addresses[0],instrument_addresses[1])
                addresses=[m[low+i]+256*m[high+i]-0x4000 for i in range(count)]
                self.assertEqual(addresses,sorted(addresses))
                self.assertGreaterEqual(addresses[0],instrument_addresses[1]+19)
                for start,end in zip(addresses,addresses[1:]+[seq]):
                    self.assertLess(start,end)
                    self.assertEqual(m[end-1],0xff)
                for line in range(3):
                    channels=m[seq+line*8:seq+line*8+8]
                    self.assertEqual(len(channels),8)
                    self.assertTrue(any(ch!=255 for ch in channels))
                    self.assertTrue(all(ch==255 or ch<count for ch in channels))
                jump=seq+24
                self.assertEqual(m[jump],0xfe)
                self.assertLess(m[jump+1],3)
                self.assertEqual(word(m,jump+2),0x4000+seq+8*m[jump+1])


if __name__=='__main__':
    unittest.main()
