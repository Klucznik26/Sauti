"""Controls for replacing inert register initialization with one PAL frame."""
from pathlib import Path
import subprocess
import sys
import tempfile

from probe_rmt_init_frame import verify


def main():
    probe = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as d:
        path = Path(d)/'trace'
        for chips in (1,2):
            def check(text,shape,rc):
                if verify([line.split() for line in text.splitlines()],chips,78)!=shape:
                    raise AssertionError('unexpected INIT shape')
                path.write_text(text)
                run = subprocess.run([probe,path,str(chips)],capture_output=True,timeout=10)
                if run.returncode!=rc:
                    raise AssertionError((chips,rc,run.returncode,run.stderr))
            time = 100
            text = ''
            for reg in (8,15,8,7,6,5,4,3,2,1,0):
                for chip in range(chips):
                    addr = 0xd200+chip*16+reg
                    text += f'W 0 0 {time} {addr:04X} {3 if reg==15 else 0:02X}\n'
                    time += 6
            boundary = 'B 35568 0 78\n'
            good = text+boundary
            check(good,True,0)
            for cycle in (29867,29868,29869,35568):
                rows = [line.split() for line in (text+f'B {cycle} 0 262').splitlines()]
                if verify(rows,chips,262,ntsc=True)!=(cycle==29868):
                    raise AssertionError('wrong NTSC INIT boundary')
                if verify(rows,chips,262)!=(cycle==35568):
                    raise AssertionError('FASTPLAY must not select the clock')
            check(text,False,2)
            check(good.replace('35568','35567'),False,1)
            check(good.replace('0 78','0 156'),False,0)
            check(good.replace('D20F 03','D20F 00'),False,1)
            reg = 'D210' if chips==2 else 'D200'
            check(good.replace(reg+' 00',reg+' 01'),False,1)
            check(good.replace('100 D208','999 D208'),False,2)
            check(good.split('\n',1)[1],False,1)
    print('PASS PAL/NTSC INIT controls: full core, count, value, order, FASTPLAY and boundary')


if __name__=='__main__':
    main()
