#!/usr/bin/env python3
"""Numbered zero-address tracks read startup RAM; $FF holds channel state."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_atari8_rmt_silent_channels import fixture, single_template
from probe_atari8_rmt_extended_subsongs import player_sap
from probe_atari8_rmt_driver_tuning import read_reference


def module(channels, channel, replace):
    m = bytearray(fixture(channels, 0, 0)[6:6+0x37])
    # Track 1 is explicitly numbered, but its low/high pointer bytes are zero.
    m[0x13] = m[0x16] = 0
    other = 1 if channel == 0 else 0
    for line in range(2):
        entry = bytearray([255]*channels)
        entry[other] = 2
        entry[channel] = 2 if replace and line == 0 else 1
        m.extend(entry)
    target = 1 if replace else 0
    m.extend(bytes((254, target)) + struct.pack('<H', 0x4037+target*channels))
    return b'\xff\xff' + struct.pack('<HH', 0x4000, 0x4000+len(m)-1) + m


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('dump', type=Path)
    p.add_argument('--asapscan', type=Path)
    p.add_argument('--host', type=Path, help='also check public PCM and seek/reopen on generated inputs')
    args = p.parse_args()
    cases = reference_rows = 0
    host_paths = []
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-null-track-') as name:
        root = Path(name); path = root/'fixture.rmt'; sap = root/'reference.sap'
        for channels in (4, 8):
            if args.asapscan:
                path.write_bytes(single_template(channels))
                subprocess.run([str(args.asapscan.resolve().with_name('asapconv')), '-o',
                                str(sap), str(path)], check=True, capture_output=True)
                template = sap.read_bytes()
            for channel in range(channels):
                for replace in (False, True):
                    data = module(channels, channel, replace); path.write_bytes(data)
                    if args.host:
                        host_path = root/f'host-{channels}-{channel}-{int(replace)}.rmt'
                        slower = bytearray(data); slower[11] = 8
                        host_path.write_bytes(slower); host_paths.append(host_path)
                    run = subprocess.run([str(args.dump.resolve()), str(path), '128', '--logical'],
                                         check=True, capture_output=True, text=True)
                    rows = [[int(x, 16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                    if len(rows) != 128:
                        raise RuntimeError('incomplete native trace')
                    control = (channel//4)*9+(channel%4)*2+1
                    other = 1 if channel == 0 else 0
                    other_control = (other//4)*9+(other%4)*2+1
                    if any(row[control] != 0xa0 for row in rows[4 if replace else 0:]):
                        raise RuntimeError(f'{channels}/{channel}/{replace}: null track did not start muted instrument 0')
                    if replace and not all(row[control]&15 for row in rows[:4]):
                        raise RuntimeError('fixture never activated the replaced voice')
                    if not all(row[other_control]&15 for row in rows):
                        raise RuntimeError('null track incorrectly muted another channel')
                    if args.asapscan:
                        sap.write_bytes(player_sap(template, data, 0))
                        reference = read_reference(args.asapscan.resolve(), sap, 128)
                        if reference != rows:
                            raise RuntimeError(f'{channels}/{channel}/{replace}: original register mismatch')
                        reference_rows += len(rows)
                    cases += 1
        # A long explicit null track must stop before unmodelled workspace,
        # rather than treating its unknown contents as an empty channel.
        data = bytearray(module(4, 0, False)); data[10] = 0
        data[6+0x37:6+0x3f] = bytes((1,255,255,255))*2
        path.write_bytes(data)
        run = subprocess.run([str(args.dump.resolve()), str(path), '104', '--logical'],
                             capture_output=True, text=True)
        if not run.returncode or len(run.stdout.splitlines()) >= 104:
            raise RuntimeError('null track read beyond known startup RAM')
        if args.host:
            subprocess.run([str(args.host.resolve())]+[str(path) for path in host_paths],
                           check=True, capture_output=True, text=True)
    print(f'PASS: RMT numbered null tracks: {cases} mono/stereo initial/replacement cases, '
          f'{reference_rows} original register rows, {len(host_paths)} public PCM/seek inputs, '
          'separate $FF behavior and bounded zero RAM')


if __name__ == '__main__':
    main()
