"""Small authored mono/stereo controls for the SAP-to-SDK PCM comparator."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from probe_rmt_sap_pcm_sdk import convert, scores


def reject(function,*args):
    try:
        function(*args)
    except ValueError:
        return
    raise AssertionError('input was not rejected')


def main():
    probe,tracer,mono,stereo = map(Path,sys.argv[1:])
    ms = 37
    cycles = (ms*1773447+999)//1000
    with tempfile.TemporaryDirectory() as d:
        path = Path(d)/'events'
        trace = Path(d)/'trace'
        for chips,module in enumerate((mono,stereo),1):
            _,base,end = struct.unpack_from('<HHH',module.read_bytes())
            bounds = f'{base:04X}-{end:04X}'
            rows = []
            for reg in (8,15,8,7,6,5,4,3,2,1,0):
                for chip in range(chips):
                    rows.append(f'W 0 0 {10*len(rows)} {0xd200+16*chip+reg:04X} {3 if reg==15 else 0:02X}')
            rows.append('B 35568 0 312')
            run = subprocess.run([tracer,module,str(cycles),'--cycles','--timed-writes'],
                                 capture_output=True,text=True,check=True)
            events = run.stdout.splitlines()
            call = 0
            for line in events:
                t,addr,value = line.split()
                if int(t)//35568+1!=call:
                    call += 1
                    rows.append(f'P 1 {call} {35568*call+9}')
                rows.append(f'W 1 {call} {35568+int(t)} {addr} {value}')
            rows.append(f'E {35568+cycles} {call} {ms*96*chips}')
            trace.write_text('\n'.join(rows)+'\n')
            count = len(events)
            reject(convert,trace,path,chips,312,ms,count-1)
            # Two PCM frames end after clock 74. No later write from the
            # otherwise complete millisecond capture may leak into the trace.
            early = [e for e in events if int(e.split()[0]) < 74]
            convert(trace,path,chips,312,ms,len(early),frames=2)
            if path.stat().st_size != (chips*11+len(early))*7:
                raise AssertionError('wrong frame boundary')
            for invalid in (0,ms*48+1):
                try:
                    convert(trace,path,chips,312,ms,count,frames=invalid)
                except ValueError:
                    continue
                raise AssertionError('invalid exact length accepted')
            convert(trace,path,chips,312,ms,count)
            good = path.read_bytes()
            command = [probe,module,path,str(ms),str(chips),bounds,'0','0','staggered']
            output = subprocess.check_output(command,text=True,timeout=30)
            scores(output,chips,ms,count)
            reject(scores,output,chips,ms+1,count)
            reject(scores,output.splitlines()[0]+'\n8 0.1\n'*chips,chips,ms,count)
            reject(scores,output.splitlines()[0]+'\n1 nan\n'*chips,chips,ms,count)
            offset = 11*chips*7
            bad = bytearray(good)
            bad[offset+5] = 0xd3
            wrong_chip = bytearray(good)
            wrong_chip[offset+4] = chips*16
            changed = bytearray(good)
            channel = chips-1
            for pos in range(offset,len(changed),7):
                if changed[pos+4]==16*channel+1:
                    changed[pos+6] = 0x1f
            for blob in (good[:-1],good[:offset],bad,wrong_chip,changed):
                path.write_bytes(blob)
                result = subprocess.run(command,capture_output=True,text=True,timeout=30)
                if (result.returncode!=1 or result.stdout or
                    any(s in result.stderr for s in ('Sanitizer','runtime error:'))):
                    raise AssertionError((chips,result))
                if blob is changed and f'channel={channel} ' not in result.stderr:
                    raise AssertionError('changed AUDC was not detected on the intended channel')
    print('PASS SAP PCM SDK: both layouts, strict counts, invalid scores, truncated writes, address and AUDC')


if __name__=='__main__':
    main()
