#!/usr/bin/env python3
"""Synthetic tests of RMT PCM diagnostic calculations."""
import math
import unittest

from compare_atari8_rmt_pcm import RATE, asap_fixed_point_clock, best_lag, correlation, crossing_rate, relative_tone_phase


class TestPcmDiagnostic(unittest.TestCase):
    def test_reference_fixed_point_clock(self):
        factor,clock=asap_fixed_point_clock(48000)
        self.assertEqual(factor,7095)
        self.assertAlmostEqual(clock,1773490.063425,places=5)
        self.assertNotEqual(asap_fixed_point_clock(44100)[1],clock)
        self.assertEqual(asap_fixed_point_clock(48000,ntsc=True)[0],7031)
        with self.assertRaises(ValueError):
            asap_fixed_point_clock(0)

    def test_phase_and_lag(self):
        frequency=1000
        shift=3
        samples=[math.sin(2*math.pi*frequency*i/RATE) for i in range(RATE)]
        delayed=[math.sin(2*math.pi*frequency*(i-shift)/RATE) for i in range(RATE)]
        lag,score=best_lag(samples,delayed,1000,limit=12)
        self.assertEqual(lag,shift)
        self.assertGreater(score,0.99999)
        self.assertAlmostEqual(relative_tone_phase(samples,delayed,1000,frequency),-22.5,places=5)

    def test_silence_and_boundaries(self):
        self.assertIsNone(correlation([0,0],[0,0]))
        self.assertEqual(crossing_rate([0,0,0]),0)
        self.assertIsNone(crossing_rate([0]))
        with self.assertRaises(ValueError):
            best_lag([0]*100,[0]*100,0)


if __name__=="__main__":
    unittest.main()
