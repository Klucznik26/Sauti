#!/usr/bin/env python3
"""Check structural invariants of the mixed-effect fixture generator."""
import random
import sys
import unittest
from pathlib import Path

from probe_atari8_rmt_effect_matrix import make_case

SOURCE=None


class EffectFixtureTest(unittest.TestCase):
    def test_wide_cases(self):
        if SOURCE is None:
            self.skipTest('mono fixture not supplied')
        original=SOURCE.read_bytes()
        rng=random.Random(20261213)
        notes=set(); commands=set(); distortions=set(); modes=set(); filters=set()
        for _ in range(1000):
            data=make_case(original,rng,True)
            m=data[6:]
            self.assertEqual(len(data),len(original))
            self.assertEqual(m[:6],original[6:12])
            self.assertEqual(m[7:0x14],original[13:6+0x14])
            self.assertIn(m[6],(1,2,3,4))
            self.assertEqual(sum(x==0 for x in m[0x2b:0x2f]),1)
            self.assertEqual(sum(x==255 for x in m[0x2b:0x2f]),3)
            self.assertLessEqual(m[0x27]&63,60)
            notes.add(m[0x27]&63); modes.add(m[0x18]>>6)
            for offset in (0x21,0x24):
                control=m[offset+1]
                commands.add((control>>4)&7); distortions.add(control&14)
                filters.add(bool(control&0x80))
        self.assertEqual(notes,set(range(61)))
        self.assertEqual(commands,set(range(8)))
        self.assertEqual(distortions,set(range(0,16,2)))
        self.assertEqual(modes,set(range(4)))
        self.assertEqual(filters,{False,True})


if __name__=='__main__':
    if len(sys.argv)>1:
        SOURCE=Path(sys.argv.pop())
    unittest.main()
