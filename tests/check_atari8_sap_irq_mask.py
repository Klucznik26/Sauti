#!/usr/bin/env python3
"""Check IRQEN masking independently of the SAP gate verdict."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def guest(enable, stereo):
    # SEI keeps execution identical across IRQ profiles. Two consecutive
    # LDA/STA pairs leave exactly six clocks between IRQEN writes.
    code = bytearray([0x78])
    for reg, value in [(1, 0xaf), (0x1e, enable), (0x1e, 0)]:
        code.extend((0xa9, value, 0x8d, reg, 0xd2))
    code.extend((0x4c, 0x10, 0x20))
    header = b'SAP\r\nTYPE D\r\nINIT 2000\r\n'
    if stereo:
        header += b'STEREO\r\n'
    return header + b'\xff\xff' + struct.pack('<HH', 0x2000, 0x1fff + len(code)) + code


def main(probe):
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'irq-mask.sap'
        for stereo in (False, True):
            for enable in (0, 8, 0xfb):
                path.write_bytes(guest(enable, stereo))
                result = subprocess.run([probe, path, '1', 'standard', '0'],
                                        stdout=subprocess.PIPE, text=True, check=True)
                chips = [json.loads(line) for line in result.stdout.splitlines()]
                assert len(chips) == 1 + stereo
                assert chips[0]['cpu_irq_delta_clocks'] == 0
                for index, chip in enumerate(chips):
                    selected = bool(enable) and index == int(stereo)
                    assert chip['irqen_high'] == chip['seroc_enables'] == int(selected)
                    assert chip['serout_writes'] == chip['bad'] == 0
                    assert chip['irq_mask_delta_clocks'] == 6 * selected, chip
                    assert bool(chip['first_irq_mask_delta']) == selected
    print('PASS: SAP D IRQEN masking on mono mirror and stereo secondary')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve(strict=True))
