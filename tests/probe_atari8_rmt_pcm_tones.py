#!/usr/bin/env python3
"""Compare synthetic constant RMT tones with a locally installed ASAP."""
import argparse
import subprocess
import tempfile
from pathlib import Path


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture",type=Path,help="mono fixture from test_atari8_rmt_player")
    parser.add_argument("renderer",type=Path)
    parser.add_argument("asapconv",type=Path)
    parser.add_argument("--seconds",type=int,default=3)
    args=parser.parse_args()
    original=args.fixture.read_bytes()
    if len(original)!=6+0x33 or original[6:10]!=b"RMT4":
        parser.error("expected mono fixture")
    compare=Path(__file__).with_name("compare_atari8_rmt_pcm.py")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-pcm-tones-") as tmp:
        path=Path(tmp)/"tone.rmt"
        for frequency in (6,12,31,60,100):
            module=bytearray(original)
            module[6+0x21]=module[6+0x24]=0xff
            module[6+0x22]=module[6+0x25]=0x1a
            module[6+0x23]=module[6+0x26]=frequency
            path.write_bytes(module)
            print(f"AUDF={frequency}",flush=True)
            subprocess.run(["python3",str(compare),str(path),str(args.renderer.resolve()),
                            str(args.asapconv.resolve()),"--seconds",str(args.seconds),"--tone-diagnostics",
                            "--tone-divisor",str(frequency)],check=True)


if __name__=="__main__":
    main()
