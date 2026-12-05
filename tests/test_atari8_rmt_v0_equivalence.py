#!/usr/bin/env python3
"""Check the v0 comparison fixture and unsupported source instruments."""
import unittest

from probe_atari8_rmt_pcm_transition import fixture
from probe_atari8_rmt_v0_equivalence import transplant


class TestV0Transplant(unittest.TestCase):
    def setUp(self):
        self.module=bytearray(fixture(12,60,2,7))

    def test_module_and_instrument_are_relocated(self):
        original_end=int.from_bytes(self.module[4:6],"little")
        converted=transplant(self.module)
        self.assertEqual(converted[13],0)
        self.assertEqual(int.from_bytes(converted[6+0x10:6+0x12],"little"),original_end+1)
        self.assertEqual(int.from_bytes(converted[4:6],"little")+1,0x4000+len(converted)-6)
        self.assertEqual(converted[6:13],self.module[6:13])

    def test_rejects_features_missing_in_v0(self):
        for offset, value in ((0,20),(5,0x40),(9,4)):
            data=self.module.copy()
            data[6+0x14+offset]=value
            with self.assertRaises(ValueError):
                transplant(data)

    def test_rejects_truncation(self):
        with self.assertRaises(ValueError):
            transplant(self.module[:-1])


if __name__=="__main__":
    unittest.main()
