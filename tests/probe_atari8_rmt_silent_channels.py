#!/usr/bin/env python3
"""Check per-channel silent-entry inference against an external original RMT player.

Original generated modules only. Driver bytes come from a supplied ASAP tool;
no player/music binaries are bundled. Explicit entry zero is also rendered even
when native discovery omits that silent entry.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_extended_subsongs import player_sap


def fixture(channels, note, volume):
    m = bytearray(0x37)
    m[:8] = (b'RMT8' if channels == 8 else b'RMT4') + bytes((4, 1, 1, 1))
    for offset, address in ((8,0x4010), (10,0x4012), (12,0x4015), (14,0x4037)):
        struct.pack_into('<H',m,offset,address)
    struct.pack_into('<H',m,0x10,0x4018)
    m[0x12:0x18] = bytes((0x2b,0x2f,0x33,0x40,0x40,0x40))
    m[0x18:0x2b] = bytes((12,12,16,13,0,0,0,0,0,0,0,0,0,255,10,0,255,10,0))
    m[0x2b:0x37] = bytes((0,0,62,3,253,3,62,3,192,3,62,3))
    for line in range(5):
        entry = bytearray([255]*channels)
        if line == 0:
            entry[note] = 0
        elif line == 1:
            entry[volume] = 1
        elif line == 3:
            entry[0] = 2
        else:
            target = 0 if line == 2 else 3
            entry[:4] = bytes((254,target)) + struct.pack('<H',0x4037+target*channels)
        m.extend(entry if line != 4 else entry[:4])
    return b'\xff\xff' + struct.pack('<HH',0x4000,0x4000+len(m)-1) + m


def single_template(channels):
    m = bytearray(fixture(channels,0,0)[6:6+0x37])
    entry = bytearray([255]*channels); entry[0] = 2
    m.extend(entry); m.extend(bytes((254,0,0x37,0x40)))
    return b'\xff\xff' + struct.pack('<HH',0x4000,0x4000+len(m)-1) + m


def native_dump(exe,path,frames,auto):
    command = [str(exe.resolve()),str(path),str(frames),'--logical']
    command += ['--auto-start'] if auto else ['--start-line','0']
    output = subprocess.run(command,check=True,capture_output=True,text=True).stdout
    rows = [[int(x,16) for x in line.split()[1:]] for line in output.splitlines()]
    if len(rows) != frames:
        raise RuntimeError('incomplete native register trace')
    return rows


def audible(rows,channels):
    indices = [1,3,5,7] + ([10,12,14,16] if channels == 8 else [])
    return any(row[i]&15 for row in rows for i in indices)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('parser',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=64)
    args = p.parse_args()
    if not 16 <= args.frames <= 1000:
        p.error('frames must be 16..1000')
    cases = omitted = rows_checked = 0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-silent-channels-') as name:
        path = Path(name)/'fixture.rmt'; sap = Path(name)/'reference.sap'; zero = Path(name)/'entry-zero.sap'
        for channels in (4,8):
            # Metadata inference can itself count a volume-only channel as a
            # song. Obtain one verified single-song wrapper, then select the
            # actual entry explicitly in its INIT and run the original code.
            path.write_bytes(single_template(channels))
            subprocess.run([str(args.asapscan.resolve().with_name('asapconv')),'-o',str(sap),str(path)],check=True,capture_output=True)
            template = sap.read_bytes()
            for note in range(channels):
                for volume in range(channels):
                    path.write_bytes(fixture(channels,note,volume))
                    parsed = subprocess.run([str(args.parser.resolve()),str(path)],check=True,capture_output=True,text=True).stdout
                    expected = 'inferred subsongs 2: 0 3)' if note == volume else 'inferred subsongs 1: 3)'
                    if expected not in parsed:
                        raise RuntimeError(f'{channels}/{note}/{volume}: expected {expected}: {parsed}')
                    selected = 0 if note == volume else 3
                    sap.write_bytes(player_sap(template,path.read_bytes(),selected))
                    ref = read_reference(args.asapscan.resolve(),sap,args.frames)
                    actual = native_dump(args.dump,path,args.frames,True)
                    if actual != ref or not audible(ref,channels):
                        raise RuntimeError(f'{channels}/{note}/{volume}: selected entry differs or is silent')
                    rows_checked += args.frames
                    if note != volume:
                        zero.write_bytes(player_sap(template,path.read_bytes(),0))
                        ref = read_reference(args.asapscan.resolve(),zero,args.frames)
                        actual = native_dump(args.dump,path,args.frames,False)
                        if actual != ref or audible(ref,channels):
                            raise RuntimeError(f'{channels}/{note}/{volume}: explicit zero entry differs or is audible')
                        rows_checked += args.frames; omitted += 1
                    cases += 1
    print(f'PASS: original RMT silent-channel discovery: {cases} mono/stereo channel pairs, '
          f'{omitted} silent entries omitted, {rows_checked} identical register rows; same-channel continuations retained')


if __name__ == '__main__':
    main()
