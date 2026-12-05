#!/usr/bin/env python3
"""Compare high RMT instrument speeds against an externally supplied ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_pcm_transition import fixture
from probe_atari8_rmt_tables import v2_fastplay


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("registers", type=Path)
    parser.add_argument("asapscan", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-high-speed-") as temp:
        module = Path(temp)/"fixture.rmt"
        sap = Path(temp)/"reference.sap"
        cases = 0
        track = bytes((0xc0, 3, 0x3e, 2, 0x7d, 1, 0x3e, 2, 0xd8, 3, 0x3e, 57))
        for with_events in (False, True):
            base = fixture(12, 60, 2, 7, track=track if with_events else None)
            module.write_bytes(base)
            subprocess.run([str(args.asapscan.resolve().with_name("asapconv")), "-o", str(sap), str(module)],
                           check=True, capture_output=True)
            source = sap.read_bytes()
            matches = [(start, end) for addr, start, end in segments(source) if addr == 0x4000]
            if len(matches) != 1:
                raise RuntimeError("reference SAP must contain one module segment")
            start, end = matches[0]
            for ntsc in (False, True):
                for speed in range(5, 9):
                    data = bytearray(base)
                    data[12] = speed
                    interval = (262 if ntsc else 312)//speed
                    header, count = re.subn(rb"(?m)^TIME [^\r\n]*", b"TIME 05:00", source[:start])
                    if count != 1 or header.count(b"TYPE B\r\n") != 1 or b"FASTPLAY " in header:
                        raise RuntimeError("unexpected reference SAP header")
                    header = header.replace(b"TYPE B\r\n", b"TYPE B\r\nFASTPLAY " + str(interval).encode() + b"\r\n")
                    if ntsc:
                        header = header.replace(b"TYPE B\r\n", b"NTSC\r\nTYPE B\r\n", 1)
                    sap.write_bytes(header + data[2:] + source[end:])
                    reference = read_reference(args.asapscan.resolve(), sap, 100)
                    for v2 in ((True, False) if not ntsc and speed in (6, 8) else (True,)):
                        module.write_bytes(v2_fastplay(data, interval, ntsc) if v2 else data)
                        proc = subprocess.run([str(args.registers.resolve()), str(module), "100"],
                                              check=True, capture_output=True, text=True)
                        actual = [[int(x, 16) for x in line.split()[1:]] for line in proc.stdout.splitlines()]
                        if len(actual) != 100:
                            raise RuntimeError("incorrect Sauti trace length")
                        for frame, (left, right) in enumerate(zip(actual, reference)):
                            if left != right:
                                raise RuntimeError(f"speed={speed} ntsc={ntsc} events={with_events} v2={v2} frame={frame}: Sauti={left} ASAP={right}")
                        cases += 1
    print(f"PASS: {cases} high-speed RMT cases, {cases*100} register rows")


if __name__ == "__main__":
    main()
