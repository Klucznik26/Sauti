#!/usr/bin/env python3
"""Exercise diagnostic tuning loading with synthetic data only."""
import argparse
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path, help="stereo fixture from test_atari8_rmt_player")
    parser.add_argument("dump", type=Path, help="compiled dump_atari8_rmt_registers")
    args = parser.parse_args()
    module = bytearray(args.fixture.read_bytes())
    if len(module) != 6 + 0x37 or module[6:10] != b"RMT8":
        parser.error("expected stereo fixture")
    module[6+0x27] = 0xd8
    module[6+0x22] = module[6+0x25] = 6
    module[6+0x23] = module[6+0x26] = 0
    module[6+0x2b:6+0x33] = bytes([255]*8)
    module[6+0x2c] = 0
    # Header, shared tables and dispatch are followed by silent and linked tables.
    raw = bytearray(1810)
    raw[:7] = b"RMTT3" + bytes((8+16, 0))
    bass16 = 7+3*61
    raw[bass16+2*24:bass16+2*24+2] = bytes((0x78,0x56))
    dispatch = 7+3*61+2*61+8*61
    raw[dispatch+3] = 0x3c
    mask = 833
    table = mask+1+3*61*2+24*2
    raw[table:table+2] = bytes((0x34,0x12))
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-tuning-test-") as tmp:
        source = Path(tmp)/"fixture.rmt"
        tuning = Path(tmp)/"tuning.bin"
        source.write_bytes(module)
        for enabled, expected in ((0,(0x78,0x56)), (8,(0x34,0x12))):
            raw[mask] = enabled
            tuning.write_bytes(raw)
            proc = subprocess.run([str(args.dump.resolve()),str(source),"1","--tuning",str(tuning)],
                                  capture_output=True,text=True,check=True)
            registers = [int(x,16) for x in proc.stdout.split()[1:]]
            if (registers[0],registers[2]) != expected:
                raise AssertionError((enabled,registers,expected))
        tuning.write_bytes(raw[:-1])
        proc = subprocess.run([str(args.dump.resolve()),str(source),"1","--tuning",str(tuning)],
                              capture_output=True)
        if proc.returncode == 0:
            raise AssertionError("truncated tuning accepted")
        # RMTT4 adds odd-channel tables and per-distortion AUDCTL masks.
        raw4=bytearray(raw)+bytearray(505)
        raw4[:7]=b"RMTT4"+bytes((16+32,8))
        raw4[dispatch+3]=0x02
        raw4[7+3*61+2*61+3*61+24]=31
        raw4[1810]=8
        raw4[1811+3*61+24]=63
        raw4[1811+8*61+3]=0xd0
        tuning.write_bytes(raw4)
        for channel,frequency,control in ((0,31,0xd0),(1,63,0)):
            module[6+0x2b:6+0x33]=bytes([255]*8)
            module[6+0x2b+channel]=0
            source.write_bytes(module)
            proc=subprocess.run([str(args.dump.resolve()),str(source),"1","--tuning",str(tuning)],
                                capture_output=True,text=True,check=True)
            registers=[int(x,16) for x in proc.stdout.split()[1:]]
            if registers[channel*2]!=frequency or registers[8]!=control:
                raise AssertionError((channel,registers,frequency,control))
        for invalid in (raw4[:-1],raw4+b'\x00'):
            tuning.write_bytes(invalid)
            proc=subprocess.run([str(args.dump.resolve()),str(source),"1","--tuning",str(tuning)],capture_output=True)
            if proc.returncode==0:
                raise AssertionError("invalid RMTT4 size accepted")
        raw5=raw4+bytearray(1561); raw5[:5]=b'RMTT5'
        raw5[2315]=1<<5; raw5[2316+5*195+(254-61)]=25
        module[6+0x2b:6+0x33]=bytes([255]*8); module[6+0x2b]=0
        module[6+0x27]=0xc0; module[6+0x18]=0x80; module[6+0x20]=0
        module[6+0x22]=0x3a; module[6+0x23]=254
        module[6+0x25]=0x5b; module[6+0x26]=0
        source.write_bytes(module); tuning.write_bytes(raw5)
        proc=subprocess.run([str(args.dump.resolve()),str(source),"2","--tuning",str(tuning)],
                            capture_output=True,text=True,check=True)
        rows=[[int(x,16) for x in line.split()[1:]] for line in proc.stdout.splitlines()]
        if len(rows)!=2 or rows[1][0]!=25 or rows[1][1]!=0:
            raise AssertionError(('overflow',rows))
        for invalid in (raw5[:-1],raw5+b'\x00'):
            tuning.write_bytes(invalid)
            proc=subprocess.run([str(args.dump.resolve()),str(source),"1","--tuning",str(tuning)],capture_output=True)
            if proc.returncode==0:
                raise AssertionError("invalid RMTT5 size accepted")
    print("PASS: RMTT3/RMTT4/RMTT5 tuning precedence and truncation")


if __name__ == "__main__":
    main()
