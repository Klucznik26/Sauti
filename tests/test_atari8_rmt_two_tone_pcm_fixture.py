#!/usr/bin/env python3
"""Validate the synthetic fixture used in the two-tone PCM comparison."""
import unittest

from probe_atari8_rmt_two_tone_pcm import two_tone_fixture


class TwoTonePcmFixtureTest(unittest.TestCase):
    def test_pure_tone_and_silent_modulator(self):
        module=memoryview(two_tone_fixture(28,26,True))[6:]
        self.assertEqual(bytes(module[0x46:0x4e]),bytes((0,1,255,255,255,255,255,255)))
        self.assertEqual(bytes(module[0x3e:0x40]),bytes((0xdc,3)))
        self.assertEqual(bytes(module[0x42:0x44]),bytes((26,4)))
        for offset in (0x26,0x29):
            self.assertEqual(bytes(module[offset:offset+2]),bytes((0x7a,0xfe)))
        for offset in (0x39,0x3c):
            self.assertEqual(bytes(module[offset:offset+2]),bytes((0x0a,0)))

    def test_control_only_changes_two_tone_commands(self):
        active=two_tone_fixture(28,26,True)
        inactive=two_tone_fixture(28,26,False)
        self.assertEqual([i for i,(a,b) in enumerate(zip(active,inactive)) if a!=b],
                         [6+0x27,6+0x2a])
        self.assertEqual((active[6+0x27],inactive[6+0x27]),(0xfe,0xfd))


if __name__=='__main__':
    unittest.main()
