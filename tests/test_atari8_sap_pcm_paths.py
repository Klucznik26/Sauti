"""Signed sample offsets in the optional SAP mixer diagnostic."""
import unittest

import numpy as np
from probe_atari8_sap_pcm_paths import score


class PathTest(unittest.TestCase):
    def test_offsets(self):
        a = np.random.default_rng(42).integers(-1000, 1000, 8192, dtype=np.int16)
        for k in (-32, -1, 0, 1, 32):
            with self.subTest(offset=k):
                result = score(a, np.roll(a, k) * 2 + 19)
                self.assertTrue(result.endswith(f'best=1.000000 lag={k}'), result)

    def test_invalid_inputs(self):
        x = np.arange(1024)
        for y in (x[:-1], np.ones_like(x), x[:, None]):
            with self.assertRaises(ValueError):
                score(x, y)


if __name__ == '__main__':
    unittest.main()
