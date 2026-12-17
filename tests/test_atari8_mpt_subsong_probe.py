#!/usr/bin/env python3
"""Reject guessed MPT reference maps and incomplete playback evidence."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from probe_atari8_mpt_all_subsongs import reference_entries, duration_windows


def fixture(count):
    module = bytearray(0x1d0)
    struct.pack_into('<HHH', module, 0, 0xffff, 0x4000, 0x4000+len(module)-7)
    start = 0x500-(13 if count == 1 else 17+count)
    music = b'\xa0\x00\xa2\x40\xa9\0\x20\0\x05'
    if count == 1:
        code = music+b'\xa2\0\xa9\x02'
    else:
        code = bytes(range(count))+b'\x48'+music+b'\x68\xa8\xbe'+start.to_bytes(2, 'little')+b'\xa9\x02'
    code += b'\x4c\xcd\x0b'
    header = (f'SAP\r\nTYPE B\r\nSONGS {count}\r\nINIT {0x4f3 if count == 1 else 0x4ef:04X}\r\nPLAYER 0503\r\n').encode()
    return bytes(module), header+b'\xff\xff'+module[2:]+struct.pack('<HH', start, start+len(code)-1)+code


def refuses(sap, module):
    try:
        reference_entries(sap, module)
    except ValueError:
        return
    raise AssertionError('unverified map accepted')


def main():
    for count in (1, 2, 32):
        module, sap = fixture(count)
        assert reference_entries(sap, module) == list(range(count))
        for old, new in ((b'PLAYER 0503', b'PLAYER 0603'), (b'TYPE B', b'TYPE D'),
                         (b'INIT 04', b'INIT 05'), (b'PLAYER 0503', b'PLAYER 0503\r\nPLAYER 0503')):
            refuses(sap.replace(old, new), module)
        refuses(sap[:-1], module)
        changed = bytearray(module); changed[-1] ^= 1; refuses(sap, bytes(changed))
        refuses(sap+struct.pack('<HHB', 0x4000, 0x4000, 0), module)
        refuses(sap.replace(b'\x4c\xcd\x0b', b'\x4c\xcc\x0b'), module)
        if count > 1:
            at = len(sap)-(count+17+3)
            changed = bytearray(sap); changed[at+1] = changed[at]; refuses(bytes(changed), module)
            changed = bytearray(sap); changed[at+1] = 128; refuses(bytes(changed), module)
    header=b'SAP\r\nTYPE B\r\nTIME 00:01\r\nTIME 00:00.025 LOOP\r\n\xff\xff'
    windows=duration_windows(header,2,'mpt',100000)
    assert windows==[{'duration_ms':1000,'declared_loop':False,'requested_calls':50},
                     {'duration_ms':25,'declared_loop':True,'requested_calls':2}]
    assert duration_windows(header,2,'mpd',100000)[0]['requested_calls']==100
    for bad,count,variant,limit in [(header,1,'mpt',100000),(header,2,'mpt',49),
            (header.replace(b'00:01',b'00:00'),2,'mpt',100000),
            (header.replace(b'TYPE B',b'NTSC'),2,'mpt',100000),
            (header.replace(b'TYPE B',b'FASTPLAY 156'),2,'mpt',100000),
            (header.replace(b'00:01',b'00:60'),2,'mpt',100000)]:
        try:duration_windows(bad,count,variant,limit)
        except ValueError:pass
        else:raise AssertionError('unverified TIME accepted')
    module, sap = fixture(2)
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-probe-test-') as name:
        root = Path(name); corpus = root/'corpus'; corpus.mkdir(); (corpus/'music.mpt').write_bytes(module)
        player = root/'player'; player.write_text('external test resource')
        converter = root/'converter'
        converter.write_text('#!/usr/bin/env python3\nimport sys\nfrom pathlib import Path\nPath(sys.argv[2]).write_bytes('+repr(sap)+')\n'); converter.chmod(0o755)
        probe = root/'probe'; report = root/'report.json'
        runner = Path(__file__).with_name('probe_atari8_mpt_all_subsongs.py')
        valid = 'PASS: original MPT control state, calls=128 rows=32 orders=1 stopped=0 boundary=0\nPASS: native whole-song MPT/MPD oracle: 123 frames, original CPU writes/PCM/state, seek/reset\n'
        for text, expected in [(valid, 0), (valid.replace('123 frames', 'no frames'), 1),
                               (valid.replace('calls=128', 'calls=127'), 1),
                               (valid.replace('calls=128', 'calls=127').replace('boundary=0', 'boundary=1'), 0)]:
            probe.write_text('#!/usr/bin/env python3\nprint('+repr(text)+')\n'); probe.chmod(0o755)
            p = subprocess.run([sys.executable, str(runner), str(corpus), str(probe), str(player), str(player), str(converter), str(report)], capture_output=True, text=True)
            assert p.returncode == expected, p.stdout+p.stderr
            summary = json.loads(report.read_text())['summary']
            assert summary['reference_entries'] == 2
            assert summary['compared_entries'] == (2 if not expected else 0)
        native = "Native subsong {song}/2 start={song}\nPASS: public subsong PCM frames=123\n"
        for proof, count in [(native, 2), ('', 0), (native.replace('/2', '/3'), 0),
                             (native.replace('frames=123', 'frames=122'), 0),
                             (native.replace('start={song}', 'start=0'), 1)]:
            probe.write_text('#!/usr/bin/env python3\nimport os\nprint(' + repr(valid+proof) +
                             '.format(song=os.environ["MPT_PUBLIC_SUBSONG"]))\n')
            p = subprocess.run([sys.executable, str(runner), str(corpus), str(probe), str(player),
                                str(player), str(converter), str(report), '--native-subsongs'],
                               capture_output=True, text=True)
            assert p.returncode == (0 if count==2 else 1), p.stdout+p.stderr
            result = json.loads(report.read_text())
            assert result['native_subsongs'] and result['summary']['compared_entries']==count
        timed=sap.replace(b'TYPE B',b'TYPE B\r\nTIME 00:00.025\r\nTIME 00:00.025')
        converter.write_text('#!/usr/bin/env python3\nimport sys\nfrom pathlib import Path\nPath(sys.argv[2]).write_bytes('+repr(timed)+')\n')
        for number, (calls, frames, stopped, want) in enumerate([(2,200,0,2),(1,199,1,0),(1,200,0,0)]):
            text=valid.replace('calls=128',f'calls={calls}').replace('123 frames',f'{frames} frames').replace('stopped=0',f'stopped={stopped}')
            probe.write_text('#!/usr/bin/env python3\nprint('+repr(text)+')\n')
            cases=root/f'cases-{number}'
            cmd=[sys.executable,str(runner),str(corpus),str(probe),str(player),str(player),str(converter),str(report),
                 '--declared-time','--cases',str(cases)]
            result=subprocess.run(cmd,capture_output=True,text=True)
            assert result.returncode==(0 if want==2 else 1),result.stdout+result.stderr
            summary=json.loads(report.read_text())['summary']
            assert summary['compared_entries']==want
            case=json.loads((cases/'0000.json').read_text())
            assert case['entries'][0]['requested_calls']==2 and case['entries'][0]['required_pcm_frames']==200
            assert (cases/'manifest.json').exists()
            result=subprocess.run(cmd,capture_output=True,text=True)
            assert result.returncode!=0 and 'must be empty' in result.stderr
    print('PASS: MPT checked single/multiple INIT maps, overlap/mutation/truncation refusal; CLI fails missing PCM evidence and short nonterminal windows')


if __name__ == '__main__':
    main()
