#!/usr/bin/env python3
"""Validate the layout of generated multi-pattern RMT fixtures."""
import random
import unittest

from probe_atari8_rmt_patterns import generated


def word(data, offset):
    return int.from_bytes(data[offset:offset+2], 'little')


class PatternFixtures(unittest.TestCase):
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
