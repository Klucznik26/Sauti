#!/usr/bin/env python3
"""Compare authored RMT v0/v1/v2 output to the local chip model, PAL 48 kHz."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from rmt_v0_playback_fixture import fixture
from probe_atari8_rmt_v2_map_reference import EXPORT


def main():
    probe = Path(sys.argv[1]).resolve()
    cases = frames = 0
    with tempfile.TemporaryDirectory() as tmp:
        exporter = Path(tmp)/'export'
        subprocess.run([os.environ.get('CC','cc'),'-std=c99','-I'+str(Path(__file__).resolve().parent),
                        '-x','c','-','-o',exporter],input=EXPORT,text=True,check=True)
        module = Path(tmp)/'fixture.rmt'
        for stereo in (False, True):
            for version in (0,1,2):
                if version==0:
                    content = fixture(stereo, True, 192)
                    entries = [(0,223)]
                else:
                    content = subprocess.check_output([exporter,str(int(stereo)),str(version-1),'0'])
                    entries = [(0,37),(2,101),(4,223)]
                assert content[13]==version and content[9]==ord('8' if stereo else '4')
                module.write_bytes(content)
                for line,ms in entries:
                    cycles = (ms*1773447+999)//1000
                    for timed in (False,True):
                        args = [probe,module,str(cycles),'--strict','--pcm','--skctl-init',f'--start-line={line}']
                        if timed:
                            args.append('--timed-writes')
                        log = subprocess.check_output(args,text=True)
                        assert log.count('differing=0\n')==7*(1+stereo)
                        assert log.count('PCM chip=')==1+stereo
                        for chip in range(1+stereo):
                            assert f'PCM chip={chip} frames={48*ms} peak=' in log
                        frames += ms*48
                        cases += 1
        for bad in ('--align','--settled-init','--skctl-init','--pcm'):
            assert subprocess.run([probe,module,'50000','--pcm','--skctl-init',bad]).returncode==2
    print(f'PASS C012294 PAL v0/v1/v2: {cases} cases, {frames} frames, both write schedules')


if __name__=='__main__':
    main()
