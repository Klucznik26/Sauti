#!/usr/bin/env python3
import math
import unittest

from probe_atari8_rmt_pcm_alignment import alignment


class AlignmentTest(unittest.TestCase):
    def test_common_lag_and_polarity(self):
        traces = []
        for period in (37, 53, 83):
            actual = [math.sin(2 * math.pi * i / period) for i in range(1000)]
            reference = [-math.sin(2 * math.pi * (i - 7) / period) for i in range(1000)]
            traces.append((actual, reference))
        score, lag, polarity, values = alignment(traces, 50, 800, 20, 1)
        self.assertEqual((lag, polarity), (7, -1))
        self.assertAlmostEqual(score, 1.0)
        self.assertTrue(all(abs(value - 1.0) < 1e-12 for value in values))

    def test_invalid_and_silent_windows(self):
        with self.assertRaises(ValueError):
            alignment([], 20, 30, 10)
        with self.assertRaises(ValueError):
            alignment([([0] * 100, [0] * 100)], 20, 30, 10)
        with self.assertRaises(ValueError):
            alignment([([0] * 10, [0] * 10)], 20, 30, 10)


if __name__ == '__main__':
    unittest.main()
