"""Known delays for the optional SAP sample-clock comparison."""
import unittest

import numpy as np

from probe_atari8_sap_b_schedule import clock_lags


class ClockLagTest(unittest.TestCase):
    def test_signed_lags_with_gain_and_bias(self):
        ref = np.random.default_rng(42).integers(-8000, 8000, 44100, dtype=np.int16)
        for delay in (-1024, -193, 0, 481, 1024):
            with self.subTest(delay=delay):
                stock = np.roll(ref, delay) * 2 + 1200
                self.assertEqual(list(clock_lags(stock, ref)), [f'{delay:+d}@1.0000'] * 5)

    def test_quiet(self):
        flat = np.full(44100, 50)
        noise = np.arange(44100)
        for a, b in ((flat, noise), (noise, flat), (flat, flat)):
            self.assertEqual(list(clock_lags(a, b)), ['quiet'] * 5)

    def test_bad_lengths(self):
        for length in (1000, 44100):
            with self.assertRaises(ValueError):
                list(clock_lags(np.zeros(length), np.zeros(1000)))


if __name__ == '__main__':
    unittest.main()
