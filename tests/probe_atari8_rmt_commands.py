#!/usr/bin/env python3
"""Probe RMT envelope commands against an external player on own fixtures."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--sauti", type=Path)
    args = p.parse_args()
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        p.error("expected the mono fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-commands-") as tmp:
        path = Path(tmp) / "command.rmt"
        for command in (0, 1, 2, 3, 4, 7):
            for param in (0, 1, 0xff, 0x80):
                data = bytearray(original)
                data[6 + 0x27] = 0xc0 | 24
                data[6 + 0x22] = data[6 + 0x25] = (command << 4) | 0x0a
                data[6 + 0x23] = data[6 + 0x26] = param
                path.write_bytes(data)
                proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                        text=True)
                lines = [proc.stdout.readline() for _ in range(4)]
                proc.stdout.close()
                err = proc.stderr.read()
                proc.stderr.close()
                proc.wait()
                pairs = []
                for line in lines:
                    m = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not m:
                        raise RuntimeError(f"reference failed: {line!r} {err}")
                    pairs.append("/".join(m.groups()))
                print(f"command={command} parameter={param:02x}: {' '.join(pairs)}")
                if args.sauti:
                    actual = subprocess.run([str(args.sauti.resolve()), str(command), str(param)],
                                            capture_output=True, text=True, check=True).stdout.splitlines()
                    if actual != [pair.upper() for pair in pairs]:
                        raise RuntimeError(f"Sauti mismatch: {actual!r} != {pairs!r}")
        for second_command in (0, 1, 2, 7):
            data = bytearray(original)
            data[6 + 0x27] = 0xc0 | 24
            data[6 + 0x22] = 0x4a
            data[6 + 0x23] = 1
            data[6 + 0x25] = (second_command << 4) | 0x0a
            data[6 + 0x26] = 0x80 if second_command == 7 else 2
            path.write_bytes(data)
            proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            lines = [proc.stdout.readline().strip() for _ in range(4)]
            proc.stdout.close()
            err = proc.stderr.read()
            proc.stderr.close()
            proc.wait()
            if any(not line for line in lines):
                raise RuntimeError(f"reference failed on mixed commands: {err}")
            print(f"mixed 4/+1 then {second_command}:", " | ".join(lines))
            if args.sauti:
                expected = []
                for line in lines:
                    m = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not m:
                        raise RuntimeError(f"unexpected reference output {line!r}")
                    expected.append("/".join(m.groups()).upper())
                param = 0x80 if second_command == 7 else 2
                actual = subprocess.run([str(args.sauti.resolve()), "4", "1", str(second_command), str(param)],
                                        capture_output=True, text=True, check=True).stdout.splitlines()
                if actual != expected:
                    raise RuntimeError(f"mixed command mismatch: {actual!r} != {expected!r}")
        data = bytearray(original)
        data[6 + 0x27] = 0xc0 | 24
        data[6 + 0x22] = data[6 + 0x25] = 0x0a
        data[6 + 0x23] = 0
        data[6 + 0x26] = 0x80
        path.write_bytes(data)
        proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        lines = [proc.stdout.readline().strip() for _ in range(4)]
        proc.stdout.close()
        err = proc.stderr.read()
        proc.stderr.close()
        proc.wait()
        if any(not line for line in lines):
            raise RuntimeError(f"reference failed on alternating invalid note: {err}")
        print("alternating valid/invalid:", " | ".join(lines))
    if args.sauti:
        print("PASS: 112 command/tick register pairs match")


if __name__ == "__main__":
    main()
