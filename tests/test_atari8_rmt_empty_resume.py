#!/usr/bin/env python3
"""Check cycle analysis for a retained cursor in an empty RMT channel."""
import subprocess
import sys
import tempfile
from pathlib import Path

from probe_atari8_rmt_empty_resume import make_module


def main():
    if len(sys.argv)!=4:
        raise SystemExit('usage: test_atari8_rmt_empty_resume.py MONO_FIXTURE CYCLE_TEST DUMP')
    fixture, executable, dump=(Path(x).resolve() for x in sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-empty-cycle-') as tmp:
        module=Path(tmp)/'module.rmt'
        module.write_bytes(make_module(fixture.read_bytes()))
        run=subprocess.run([str(executable),str(module)],check=True,capture_output=True,text=True)
        playback=subprocess.run([str(dump),str(module),'4000'],check=True,capture_output=True,text=True)
        if len(playback.stdout.splitlines())!=4000:
            raise RuntimeError('stale cursor did not complete playback')
    expected='intro rows=3327 ticks=3327; loop rows=256 ticks=256'
    if expected not in run.stdout:
        raise RuntimeError(f'cycle did not retain the cursor state: {run.stdout}')
    print('PASS: RMT cycle with an empty-channel retained cursor')


if __name__=='__main__':
    main()
