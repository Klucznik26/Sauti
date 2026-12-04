#!/usr/bin/env python3
import unittest
from probe_atari8_rmt_pcm_ab import measure


class PcmAbTest(unittest.TestCase):
    def test_identical_and_stereo(self):
        mono = [0] * 4800 + [1000] * 4800
        self.assertEqual(measure(mono, mono, mono, 1), [(1.0, 1.0, 0.0)])
        stereo = [sample for pair in zip(mono, mono) for sample in pair]
        altered = stereo.copy()
        altered[1] = 100
        result = measure(stereo, altered, stereo, 2)
        self.assertEqual(result[0], (1.0, 1.0, 0.0))
        self.assertEqual(result[1][2], 1 / len(mono))

    def test_silence_and_bad_shapes(self):
        self.assertEqual(measure([0] * 4800, [0] * 4800, [0] * 4800, 1), [(None, None, 0.0)])
        for before, after, reference, channels in (([], [], [], 1), ([0], [0], [0], 1),
                                                    ([0] * 4800, [0] * 4801, [0] * 4800, 1),
                                                    ([0] * 4800, [0] * 4800, [0] * 4800, 3)):
            with self.assertRaises(ValueError):
                measure(before, after, reference, channels)


if __name__ == '__main__':
    unittest.main()
