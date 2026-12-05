#!/usr/bin/env python3
"""Compare a large RMT track table with a local ASAP player."""
import argparse
import struct
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("dump", type=Path)
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("--entries", type=int, choices=(255,256), default=255)
    args = parser.parse_args()
    original = args.fixture.read_bytes()[6:]
    if original[:4] != b"RMT4" or len(original) != 0x33:
        raise ValueError("expected regression mono fixture")
    high=0x12+args.entries
    instrument=high+args.entries
    track=instrument+0x13
    sequence=track+4
    module = bytearray(sequence+8)
    module[:16] = original[:16]
    for offset, address in ((8, 0x4010), (10, 0x4012), (12, 0x4000+high),
                            (14, 0x4000+sequence), (0x10, 0x4000+instrument)):
        struct.pack_into("<H", module, offset, address)
    for index in ((253,255) if args.entries==256 else (253,)):
        module[0x12 + index] = (0x4000+track)&255
        module[high + index] = (0x4000+track)>>8
    module[instrument:track] = original[0x14:0x27]
    module[track:sequence] = original[0x27:0x2b]
    module[sequence:sequence+4] = bytes((255, 253, 255, 255))
    module[sequence+4:sequence+8] = bytes((254, 0, (0x4000+sequence)&255, (0x4000+sequence)>>8))
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-high-track-") as tmp:
        path = Path(tmp) / "high.rmt"
        path.write_bytes(b"\xff\xff" + struct.pack("<HH", 0x4000, 0x4000+len(module)-1) + module)
        comparison = Path(__file__).with_name("compare_atari8_rmt_registers.py")
        subprocess.run(["python3", str(comparison), str(path), str(args.asapscan),
                        str(args.dump), "100", "--strict"], check=True)
        if args.entries==256:
            print("PASS: 256-entry RMT table with track 253")
            return
        # A $fe in channel 2 jumps using bytes 2 and 3 of the entire line.
        # Populate the apparent track entries there for ASAP's file scanner.
        for index in (0, 0x2f, 0x42, 0xfe):
            module[0x12 + index] = 0x23
            module[0x111 + index] = 0x42
        module[0x227:0x22b] = bytes((0, 254, 0x2f, 0x42))
        module[0x22b:0x22f] = bytes((0, 0, 0, 0))
        module.extend(bytes((255, 0, 255, 255, 254, 0, 0x2f, 0x42)))
        path.write_bytes(b"\xff\xff" + struct.pack("<HH", 0x4000, 0x4236) + module)
        subprocess.run(["python3", str(comparison), str(path), str(args.asapscan),
                        str(args.dump), "100", "--strict"], check=True)
    print("PASS: 255-entry RMT table with track 253")
    print("PASS: $fe jump in the second sequence channel")


if __name__ == "__main__":
    main()
