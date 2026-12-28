"""Signed sample offsets in the optional SAP mixer diagnostic."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from check_atari8_sap_short_time import fixture

import numpy as np
from probe_atari8_sap_pcm_paths import score


class PathTest(unittest.TestCase):
    def test_offsets(self):
        a = np.random.default_rng(42).integers(-1000, 1000, 8192, dtype=np.int16)
        for k in (-32, -1, 0, 1, 32):
            with self.subTest(offset=k):
                result = score(a, np.roll(a, k) * 2 + 19)
                self.assertTrue(result.endswith(f'best=1.000000 lag={k}'), result)

    @unittest.skipUnless(os.environ.get('ASAP_SRC'), 'requires local ASAP source')
    def test_volume_only_replay(self):
        # Volume-only bypasses the oscillator. The same guest writes must
        # yield identical ASAP PCM with or without the INIT mute.
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / 'volume.sap'
            path.write_bytes(fixture('B', 2000).replace(b'STEREO\r\n', b''))
            tool = Path(__file__).with_name('probe_atari8_sap_pcm_paths.py')
            output = subprocess.check_output(
                [sys.executable, tool, os.environ['ASAP_SRC'], path, '0', '2000'],
                text=True)
            for label in ('generators', 'init_mute', 'phase_muted', 'phase_running'):
                self.assertIn(f'{label} zero=1.000000 best=1.000000 lag=0 unequal=0', output)
            # Replace volume-only with 17-bit noise. The isolated phase
            # change must now affect both the muted and free-running pair.
            volume = path.read_bytes()
            noise = volume.replace(bytes.fromhex('09 10 8d 01 d2'), bytes.fromhex('09 80 8d 01 d2'))
            self.assertNotEqual(noise, volume)
            path.write_bytes(noise)
            output = subprocess.check_output(
                [sys.executable, tool, os.environ['ASAP_SRC'], path, '0', '2000'],
                text=True)
            for label in ('phase_muted', 'phase_running'):
                self.assertRegex(output, rf'(?m)^{label} .* unequal=[1-9][0-9]*$')

    def test_invalid_inputs(self):
        x = np.arange(1024)
        for y in (x[:-1], np.ones_like(x), x[:, None]):
            with self.assertRaises(ValueError):
                score(x, y)


if __name__ == '__main__':
    unittest.main()
