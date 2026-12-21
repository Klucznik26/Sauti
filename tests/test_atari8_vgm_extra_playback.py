#!/usr/bin/env python3
"""Reject wrong independent device evidence before accepting extra-header PCM."""
import struct
import unittest

from probe_atari8_vgm_extra_playback import check_devices, devices, fixture


class TestDeviceEvidence(unittest.TestCase):
    def test_reference_global_normalization_preserves_balance(self):
        check_devices([(1789772, 128), (1773447, 384)],
                      (1789772, 1773447), (0x8080, 192))

    def test_relative_rounding_and_mute(self):
        check_devices([(1789772, 4), (1773447, 512)],
                      (1789772, 1773447), (0x8001, 0x8100))
        check_devices([(1789772, 0), (1773447, 512)],
                      (1789772, 1773447), (0, 128))

    def test_wrong_clock_rejected(self):
        with self.assertRaisesRegex(ValueError, 'clock'):
            check_devices([(1789772, 128), (1789772, 384)],
                          (1789772, 1773447), (0x8080, 192))

    def test_wrong_balance_rejected(self):
        with self.assertRaisesRegex(ValueError, 'balance'):
            check_devices([(1789772, 128), (1773447, 128)],
                          (1789772, 1773447), (0x8080, 192))

    def test_wrong_mute_rejected(self):
        with self.assertRaisesRegex(ValueError, 'mute'):
            check_devices([(1789772, 1), (1773447, 512)],
                          (1789772, 1773447), (0, 128))

    def test_device_log_complete_and_ordered(self):
        log = ('  Dev 0: Type 0x1E #0, Core MAME, Clock 1789772, Rate 1789772, Volume 0x80\n'
               '  Dev 1: Type 0x1E #1, Core MAME, Clock 1773447, Rate 1773447, Volume 0x180\n')
        self.assertEqual(devices(log), [(1789772, 128), (1773447, 384)])
        for bad in (log.splitlines()[0], log+log, log.replace('#1', '#0')):
            with self.subTest(log=bad), self.assertRaises(ValueError):
                devices(bad)

    def test_authored_extra_header_relative_offsets(self):
        data, ticks, loop_ticks = fixture(0x170, (1789772, 1773447), (0x8080, 192))
        self.assertEqual(struct.unpack_from('<I', data, 8)[0], 0x170)
        extra = 0xbc+struct.unpack_from('<I', data, 0xbc)[0]
        clock = extra+4+struct.unpack_from('<I', data, extra+4)[0]
        volume = extra+8+struct.unpack_from('<I', data, extra+8)[0]
        self.assertEqual(data[clock], 1)
        self.assertEqual(struct.unpack_from('<BI', data, clock+1), (0x1e, 1773447))
        self.assertEqual(data[volume], 2)
        self.assertEqual(struct.unpack_from('<BBH', data, volume+1), (0x1e, 0, 0x8080))
        self.assertEqual(struct.unpack_from('<BBH', data, volume+5), (0x1e, 1, 192))
        self.assertEqual((ticks, loop_ticks), (3240, 3103))


if __name__ == '__main__':
    unittest.main()
