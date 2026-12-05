#!/usr/bin/env python3
"""Compare command 7 in local SAP drivers using a generated RMT fixture.

This is a diagnostic, not a conformance test: drivers and the ASAP executable
are supplied locally, and neither they nor generated modules are retained.
"""
import argparse
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path, help="stereo fixture from test_atari8_rmt_player")
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("sap", type=Path, nargs="+", help="local SAP drivers to compare")
    args = parser.parse_args()
    fixture = args.fixture.read_bytes()
    if len(fixture) != 6 + 0x37 or fixture[6:10] != b"RMT8":
        parser.error("expected stereo fixture from test_atari8_rmt_player")
    load = int.from_bytes(fixture[2:4], "little")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-command7-") as tmp:
        generated = Path(tmp) / "probe.sap"
        for path in args.sap:
            sap = path.read_bytes()
            matches = [(start, end) for address, start, end in segments(sap) if address == load]
            if len(matches) != 1:
                parser.error(f"{path}: expected exactly one segment at fixture load address")
            start, end = matches[0]
            print(path.name)
            for value in (0x7f, 0x80, 0x81, 0xfe, 0xff):
                module = bytearray(fixture)
                module[6 + 0x27] = 0xd8  # note 24
                module[6 + 0x22] = module[6 + 0x25] = 0x7a
                module[6 + 0x23] = module[6 + 0x26] = value
                module[6 + 0x2b:6 + 0x33] = bytes([255] * 8)
                module[6 + 0x2b] = 0
                generated.write_bytes(sap[:start] + module[2:] + sap[end:])
                row = read_reference(args.asapscan.resolve(), generated, 1)[0]
                if len(row) != 18:
                    raise RuntimeError("expected stereo POKEY reference")
                print(f"  parameter={value:02X} AUDF1={row[0]:02X} AUDC1={row[1]:02X}")


if __name__ == "__main__":
    main()
