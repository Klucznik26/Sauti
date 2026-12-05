#!/usr/bin/env python3
"""Check that generated two-tone switch fixtures actually switch instruments."""
import random
import unittest

from probe_atari8_rmt_two_tone import random_fixture


class TwoToneFixtureTest(unittest.TestCase):
    def test_switch_tracks_contain_volume_and_instrument_changes(self):
        data=random_fixture(random.Random(20261202),True)
        module=memoryview(data)[6:]
        tracks=[(module[0x14+i] | module[0x16+i]<<8)-0x4000 for i in range(2)]
        first=[bytes(module[address:address+8]) for address in tracks]
        self.assertEqual(first[0],bytes((0xd8,3,0x7d,1,0xde,7,0x3e,61)))
        self.assertEqual(first[1],bytes((0xd8,7,0xbd,2,0xd2,3,0x3e,61)))
        sequence=int.from_bytes(module[14:16],'little')-0x4000
        self.assertGreater(sequence,tracks[1])
        self.assertTrue(all(track in (0,1,255) for track in module[sequence:sequence+8]))
        self.assertTrue(any(track!=255 for track in module[sequence:sequence+8]))

    def test_switch_and_stationary_layouts_are_distinct(self):
        switch=random_fixture(random.Random(7),True)
        stationary=random_fixture(random.Random(7),False)
        self.assertNotEqual(int.from_bytes(switch[20:22],'little'),
                            int.from_bytes(stationary[20:22],'little'))


if __name__=='__main__':
    unittest.main()
