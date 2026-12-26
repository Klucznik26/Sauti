#!/usr/bin/env python3
"""Compare authored RMT v0/v1/v2 output to the local chip model, PAL/NTSC."""
import itertools
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from rmt_v0_playback_fixture import fixture
from probe_atari8_rmt_v2_map_reference import EXPORT


def main():
    probe = Path(sys.argv[1]).resolve()
    sdk = sys.argv[2:]==["--sdk"]
    cases = frames = 0
    with tempfile.TemporaryDirectory() as tmp:
        exporter = Path(tmp)/'export'
        subprocess.run([os.environ.get('CC','cc'),'-std=c99','-I'+str(Path(__file__).resolve().parent),
                        '-x','c','-','-o',exporter],input=EXPORT,text=True,check=True)
        module = Path(tmp)/'fixture.rmt'
        rates = (8000,44100,48000,96000,192000)
        for stereo,ntsc,version in itertools.product((False,True),(False,True),range(3)):
            if version==0:
                content = fixture(stereo, True, 192)
                entries = [(0,223)]
            else:
                content = subprocess.check_output([exporter,str(int(stereo)),str(version-1),str(int(ntsc))])
                entries = [(0,37),(2,101),(4,223)]
            assert content[13]==version and content[9]==ord('8' if stereo else '4')
            module.write_bytes(content)
            schedules = [None, '']
            if version==1:
                schedules.extend(['-40'] if stereo else ['-40','-41'])
            for song,(line,ms) in enumerate(entries):
                for rate,timed,init_frame in itertools.product(rates,schedules,(False,True)):
                    count = rate*ms//1000
                    clock,scale = (3579545,2) if ntsc else (1773447,1)
                    cycles = (count*clock+scale*rate-1)//(scale*rate)
                    args = [probe,module,str(cycles),'--strict','--pcm','--skctl-init',
                            f'--start-line={line}',f'--rate={rate}']
                    if timed is not None:
                        args.append('--timed-writes'+timed)
                    if init_frame:
                        args.append('--init-frame')
                    if ntsc:
                        args.append('--ntsc')
                    if sdk:
                        args.append(f'--sdk={song}:{ms}')
                    log = subprocess.check_output(args,text=True)
                    assert log.startswith(('NTSC' if ntsc else 'PAL')+f' cycles={cycles} ')
                    assert (f'INIT clocks={29868 if ntsc else 35568}\n' in log)==init_frame
                    schedule = 'default' if timed is None else 'timed'+timed
                    assert f'schedule={schedule}\n' in log
                    assert log.count('differing=0\n')==7*(1+stereo)
                    assert log.count('PCM chip=')==1+stereo
                    for chip in range(1+stereo):
                        assert f'PCM chip={chip} frames={count} peak=' in log
                    if sdk:
                        assert f'SDK song={song} frames={count} exact\n' in log
                    frames += count
                    cases += 1
        for bad in ('--align','--settled-init','--skctl-init','--pcm','--rate=7999',
                    '--rate=192001','--rate=','--rate=48000x','--sdk=0:0','--sdk=256:1'):
            assert subprocess.run([probe,module,'50000','--pcm','--skctl-init',bad]).returncode==2
    print(f'PASS C012294 PAL/NTSC v0/v1/v2: {cases} cases, {frames} frames, all applicable write schedules, SDK={sdk}')


if __name__=='__main__':
    main()
