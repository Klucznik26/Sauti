#!/usr/bin/env python3
"""Validate routing constraints for the external voice diagnostic."""
import unittest
from probe_atari8_rmt_pcm_voices import require_uncoupled


def row(index, audctl, skctl):
    return f'{index} 00 00 00 00 00 00 00 00 {audctl:02X} {skctl:02X}\n'


class RoutingTest(unittest.TestCase):
    def test_independent_fast_and_noise_modes_are_allowed(self):
        require_uncoupled(row(0,0xe1,0x03)+row(1,0x00,0x03),2)

    def test_filter_join_and_serial_or_two_tone_are_rejected(self):
        for audctl,skctl in ((2,3),(4,3),(8,3),(16,3),(0,0x0b),(0,0x13)):
            with self.subTest(audctl=audctl,skctl=skctl):
                with self.assertRaisesRegex(ValueError,'ASAP mute stops timers'):
                    require_uncoupled(row(0,audctl,skctl),1)

    def test_incomplete_or_invalid_snapshots_fail(self):
        for text,frames in ((row(0,0,3),2),('0 00\n',1),(row(1,0,3),1),
                            ('0 00 00 00 00 00 00 00 00 GG 03\n',1)):
            with self.subTest(text=text,frames=frames):
                with self.assertRaises(ValueError):
                    require_uncoupled(text,frames)


if __name__=='__main__':
    unittest.main()
