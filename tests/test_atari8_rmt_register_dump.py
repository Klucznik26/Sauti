#!/usr/bin/env python3
"""Check logical register traces against rendered traces at every engine speed."""
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    if len(sys.argv)!=4:
        raise SystemExit('usage: test_atari8_rmt_register_dump.py DUMP MONO STEREO')
    dump=Path(sys.argv[1]).resolve()
    count=0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-register-dump-') as tmp:
        path=Path(tmp)/'module.rmt'
        for fixture in sys.argv[2:]:
            data=bytearray(Path(fixture).read_bytes())
            for speed in range(1,9):
                data[12]=speed
                path.write_bytes(data)
                base=[str(dump),str(path),'32']
                rendered=subprocess.run(base,check=True,capture_output=True).stdout
                logical=subprocess.run(base+['--logical'],check=True,capture_output=True).stdout
                if rendered!=logical:
                    raise AssertionError(f'{fixture}: engine speed {speed}: register traces differ')
                count+=1
    print(f'PASS: {count} logical/rendered register traces at engine speeds 1–8')


if __name__=='__main__':
    main()
