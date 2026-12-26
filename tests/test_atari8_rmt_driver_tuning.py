#!/usr/bin/env python3
"""Check export of measured driver tuning as public decoder options."""
import unittest
from probe_atari8_rmt_driver_tuning import driver_map, probe_module, tuning_options


class TestTuningOptions(unittest.TestCase):
    def test_driver_map(self):
        module=bytearray(22)
        module[:10]=bytes.fromhex("ffff00160f16")+b"RMT4"
        for version in (0,1):
            module[13]=version
            self.assertEqual(driver_map(module,{"rmt.fastplay":"312","rmt.command7":"audctl"}),
                "rmt.command7=audctl\nrmt.fastplay=312\n1600-160F:0:0\n")
            with self.assertRaises(ValueError):
                driver_map(module[:-1],{})
        module[13]=2
        with self.assertRaises(ValueError):
            driver_map(module,{})

    def test_probe_preserves_sequence_jump(self):
        for channels in (4,8):
            fixture=bytearray(6+0x2b+channels+4)
            fixture[6+0x2b+channels:]=b'\xfe\x00\x2b\x40'
            for channel in range(channels):
                result=probe_module(fixture,channels,24,10,channel,1)
                self.assertEqual(result[6+0x2b+channels:],b'\xfe\x00\x2b\x40')
                self.assertEqual(result[6+0x2b:6+0x2b+channels],
                                 bytes(0 if i==channel else 255 for i in range(channels)))
                self.assertEqual(result[6+0x27],0xd8)
                self.assertEqual((result[6+0x22],result[6+0x25]),(10,10))
            with self.assertRaises(ValueError):
                probe_module(fixture,channels,24,10,channels,0)

    def test_tables_and_masks(self):
        tables=[bytes((i+n)&255 for n in range(61)) for i in range(8)]
        linked=[[i*1000+n for n in range(61)] for i in range(8)]
        options=tuning_options(tables,linked,0x24,bytes(range(8)),bytes(range(8,16)),
                               list(range(256,264)),0x12,0x08)
        self.assertEqual(options['rmt.tuning.dispatch'],bytes(range(8)).hex())
        self.assertEqual(options['rmt.tuning.fastclock'],'08')
        self.assertEqual(options['rmt.tuning.silent8'],bytes(range(8,16)).hex())
        self.assertEqual(bytes.fromhex(options['rmt.tuning.silent16']),
                         b'\x12'+b''.join(n.to_bytes(2,'little') for n in range(256,264)))
        for i in range(8):
            suffix=f'{i*2:x}'
            self.assertEqual(bytes.fromhex(options['rmt.tuning.dist'+suffix]),tables[i])
            key='rmt.tuning.dist16_'+suffix
            self.assertEqual(key in options,bool(0x24&(1<<i)))
            if key in options:
                self.assertEqual(bytes.fromhex(options[key]),b''.join(n.to_bytes(2,'little') for n in linked[i]))

    def test_invalid_dimensions(self):
        tables=[bytes(61) for _ in range(8)]
        linked=[[0]*61 for _ in range(8)]
        with self.assertRaises(ValueError):
            tuning_options(tables[:-1],linked,0,bytes(8),bytes(8),[0]*8,0)
        with self.assertRaises(ValueError):
            tuning_options(tables,linked,256,bytes(8),bytes(8),[0]*8,0)

    def test_odd_tables_and_audctl(self):
        tables=[bytes(61) for _ in range(8)]
        odd=[bytes([i]*61) for i in range(8)]
        linked=[[0]*61 for _ in range(8)]
        masks=[bytes((0,0,0,0xd0,0,0,0,0)),bytes((0,0,0,0xa8,0,0,0,0))]
        options=tuning_options(tables,linked,0,bytes(8),bytes(8),[0]*8,0,0,odd,8,masks)
        self.assertEqual(bytes.fromhex(options['rmt.tuning.odd6']),odd[3])
        self.assertNotIn('rmt.tuning.odd4',options)
        self.assertEqual(bytes.fromhex(options['rmt.tuning.audctl0']),masks[0])
        self.assertEqual(bytes.fromhex(options['rmt.tuning.audctl2']),masks[1])

    def test_overflow_tables(self):
        tables=[bytes(61) for _ in range(8)]
        linked=[[0]*61 for _ in range(8)]
        overflow=[bytes((i+n)&255 for n in range(195)) for i in range(8)]
        options=tuning_options(tables,linked,0,bytes(8),bytes(8),[0]*8,0,
                               overflow=overflow,overflow_mask=0x20)
        self.assertEqual(bytes.fromhex(options['rmt.tuning.overflowa']),overflow[5])
        self.assertNotIn('rmt.tuning.overflow6',options)
        with self.assertRaises(ValueError):
            tuning_options(tables,linked,0,bytes(8),bytes(8),[0]*8,0,overflow_mask=1)


if __name__=='__main__':
    unittest.main()
