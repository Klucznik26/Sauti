#!/usr/bin/env python3
"""Exercise the external-oracle gate, including failures at the final row."""
import json
from pathlib import Path
import subprocess
import struct
import sys
import tempfile
from probe_atari8_rmt_all_subsongs import reference_entries
from probe_rmt_original_drivers import images, durations


PROBE = Path(__file__).with_name('probe_atari8_rmt_all_subsongs.py').resolve()
STUB = r'''#!/usr/bin/env python3
from pathlib import Path
import struct
import sys
def source_kind():
    data=Path(sys.argv[-1] if Path(sys.argv[0]).name!='registers' else sys.argv[1]).read_bytes()
    if data.startswith(b'\xff\xff'):
        return {10:'enum-map',11:'count-difference',12:'map-difference',13:'bad-wrapper',
                14:'enum-map-late',15:'mapped-multi'}[data[-1]],data
    return data.decode(),data
name=Path(sys.argv[0]).name
if name=='asapconv':
    source,data=source_kind()
    if source in ('reject','both-reject'): sys.exit(1)
    count=2 if source in ('multi','map-difference','mapped-multi') else 1
    header='SAP\r\nSONGS %d\r\n'%count
    if data.startswith(b'\xff\xff'): header+='TYPE B\r\nINIT 0C80\r\nPLAYER 0603\r\n'
    if source.startswith('quad'): header+='FASTPLAY 78\r\n'
    if source!='missing': header+='TIME 00:00.100\r\n'*count
    binary=b''
    if data.startswith(b'\xff\xff'):
        tail=bytes.fromhex('a2 00 a0 40 4c 00 06')
        code=(bytes.fromhex('a8 b9 8b 0c')+tail+bytes((0,4)) if count==2 else
              bytes((0xa9,4 if source.startswith('enum-map') else 0))+tail)
        if source=='bad-wrapper': code=bytes((0xea,))+code[1:]
        binary=data[2:]+struct.pack('<HH',0xc80,0xc80+len(code)-1)+code
    Path(sys.argv[2]).write_bytes(header.encode()+b'\xff\xff'+binary)
elif name=='list':
    source,_=source_kind()
    if source in ('enum-fail','both-reject','enum-map','enum-map-late'): sys.exit(1)
    print('2 0 8' if source=='map-difference' else
          '2 0 4' if source in ('multi','mapped-multi','count-difference') else '1 0')
elif name=='stepper':
    for i in range(int(sys.argv[3])): print(str(i)+': '+'00 '*(10 if '--skctl' in sys.argv else 9))
elif name=='asapscan':
    for i in range(5): print('%6.2f: '%(i*.02)+'00 '*9,flush=True)
else:
    source,_=source_kind()
    for i in range(int(sys.argv[2])):
        extra=(' 03' if source=='quad-skctl' and i==19 else ' 00') if '--skctl' in sys.argv else ''
        print(str(i)+' '+('01' if (source in ('late-error','enum-map-late') and i==4) or (source=='quad-late' and i==19) else '00')+' 00'*8+extra)
'''


def wrapper_contract():
    cases=0
    for base in (0x4000,0xaa00):
        image=bytearray(32); image[:8]=b'RMT4\x04\x01\x01\x01'
        module=b'\xff\xff'+struct.pack('<HH',base,base+31)+image
        def segment(address,data):
            return struct.pack('<HH',address,address+len(data)-1)+data
        for count in (1,2,256):
            starts=[255] if count==1 else list(range(count))
            tail=bytes((0xa2,base&255,0xa0,base>>8,0x4c,0,6))
            code=bytes((0xa9,255))+tail if count==1 else bytes.fromhex('a8 b9 8b 0c')+tail+bytes(starts)
            header=b'SAP\r\nTYPE B\r\nINIT 0C80\r\nPLAYER 0603\r\n'
            sap=header+module+segment(0xc80,code)
            assert reference_entries(sap,module,count)==starts
            corruptions=[
                sap[:-1],
                header+module+segment(0xc80,bytes((0xea,))+code[1:]),
                header+module+segment(0xc80,code+b'\xea'),
                sap+segment(base+1,b'\0'),
                sap+segment(0xc81,b'\0'),
                sap+segment(0xc80,code),
                sap.replace(b'PLAYER 0603',b'PLAYER 0604'),
            ]
            if count!=1:
                corruptions.append(header+module+segment(0xc80,code[:2]+b'\x8c'+code[3:]))
            for bad in corruptions:
                try: reference_entries(bad,module,count)
                except ValueError: pass
                else: raise AssertionError('unrecognized/overlapping reference wrapper was accepted')
            wrong=module[:-1]+b'\x01'
            try: reference_entries(sap,wrong,count)
            except ValueError: pass
            else: raise AssertionError('changed reference module was accepted')
            cases+=len(corruptions)+2
    print(f'PASS: checked ASAP INIT wrappers: {cases} mapping/image/truncation/overlap cases')


def original_contract():
    header=b'SAP\r\nTYPE B\r\nSONGS 2\r\nFASTPLAY 78\r\nTIME 0:02.03 LOOP\r\nTIME 1:00.1\r\n'
    module=struct.pack('<HHH',65535,0x4000,0x401f)+b'RMT4'+bytes(12)+b'RMT8'+bytes(12)
    sap=header+module
    entries=[(0x4010,0),(0x4000,0)]
    assert durations(sap,2)==(78,[2030,60100])
    parts=images(module,sap,entries)
    assert parts[0x4010]==struct.pack('<HHH',65535,0x4010,0x401f)+module[-16:]
    for corrupt in (sap[:-1],sap[:-1]+b'X',sap+module,sap+struct.pack('<HHB',0x401f,0x401f,1)):
        try: images(module,corrupt,entries)
        except ValueError: pass
        else: raise AssertionError('invalid original image accepted')
    for bad in ([],entries[:1],[(0x4000,0),(0x400f,0)],[(0x4000,0),(0x4020,0)]):
        try: images(module,sap,bad)
        except ValueError: pass
        else: raise AssertionError('invalid member boundaries accepted')
    for bad in (b'NTSC',b'FASTPLAY 312',b'TIME 0:01',b'SONGS 2',b'TIME 0:61'):
        try: durations(header+bad+b'\r\n'+module,2)
        except ValueError: pass
        else: raise AssertionError('invalid original timing accepted')


def main():
    wrapper_contract()
    original_contract()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-oracle-gate-') as tmp:
        root=Path(tmp)
        for name in ('asapscan','asapconv','registers','list','stepper'):
            path=root/name
            path.write_text(STUB)
            path.chmod(0o755)
        corpus=root/'corpus'
        corpus.mkdir()
        report=root/'report.json'
        def run(contents, options, expected):
            for path in corpus.iterdir(): path.unlink()
            for i,content in enumerate(contents):
                path=corpus/f'{i}.rmt'
                if isinstance(content,bytes): path.write_bytes(content)
                else: path.write_text(content)
            result=subprocess.run([sys.executable,str(PROBE),str(corpus),str(root/'asapscan'),
                                   str(root/'registers'),str(root/'list'),
                                   '--full-duration','--report-json',str(report)]+options,
                                  capture_output=True,text=True)
            assert (result.returncode==0)==expected, result.stdout+result.stderr
            return json.loads(report.read_text())
        data=run(['single','multi'],['--include-single','--strict-discovery'],True)
        assert data['summary']['entries']==3 and data['summary']['requested_rows']==15
        assert all(song['status']=='pass' for m in data['modules'] for song in m['songs'])
        # All first four rows match; an error at the end must fail the gate.
        data=run(['late-error'],['--include-single'],False)
        assert data['summary']['playback_failures']==1
        assert 'tick, Sauti, ASAP: [(4,' in data['modules'][0]['songs'][0]['diagnostic']
        data=run(['quad'],['--include-single'],True)
        assert data['summary']['requested_rows']==5
        per_play=['--include-single','--stepper',str(root/'stepper')]
        data=run(['quad'],per_play,True)
        assert data['summary']['requested_rows']==20
        assert data['modules'][0]['songs'][0]['scanlines_per_row']==78
        run(['quad'],per_play+['--skctl'],True)
        data=run(['quad-skctl'],per_play+['--skctl'],False)
        assert data['summary']['playback_failures']==1
        assert 'tick, Sauti, ASAP: [(19,' in data['modules'][0]['songs'][0]['diagnostic']
        data=run(['quad-late'],per_play,False)
        assert data['summary']['playback_failures']==1
        assert 'tick, Sauti, ASAP: [(19,' in data['modules'][0]['songs'][0]['diagnostic']
        data=run(['missing'],['--include-single'],False)
        assert data['summary']['unknown_durations']==1
        data=run(['reject'],['--include-single','--strict-discovery'],False)
        assert data['modules'][0]['status']=='asap-rejected'
        data=run(['both-reject'],['--include-single'],False)
        assert data['modules'][0]['status']=='asap-rejected'
        assert data['modules'][0]['sauti_enumeration_exit']==1
        data=run(['enum-fail'],['--include-single'],False)
        assert data['modules'][0]['status']=='sauti-enumeration-failed'
        assert data['modules'][0]['asap_conversion_exit']==0
        # A corpus containing only skipped singles must never produce a pass.
        data=run(['single'],[],False)
        assert data['summary']['entries']==0
        def module(marker):
            image=bytearray(32); image[:8]=b'RMT4\x04\x01\x01\x01'; image[-1]=marker
            return b'\xff\xff\x00\x40\x1f\x40'+image
        options=['--include-single','--asap-entry-map']
        data=run([module(10),module(15)],options,True)
        assert data['summary']['entries']==3 and data['summary']['unknown_modules']==1
        assert data['modules'][0]['status']=='sauti-enumeration-failed'
        assert data['modules'][0]['reference_start_lines']==[4]
        assert data['modules'][1]['reference_start_lines']==[0,4]
        data=run([module(10)],options+['--strict-discovery'],False)
        assert data['summary']['entries']==1 and data['modules'][0]['songs'][0]['status']=='pass'
        data=run([module(11)],options+['--strict-discovery'],False)
        assert data['summary']['count_differences']==1 and data['summary']['entries']==1
        assert data['modules'][0]['status']=='count-difference'
        data=run([module(12)],options+['--strict-discovery'],False)
        assert data['summary']['entry_mapping_differences']==1 and data['summary']['entries']==2
        assert data['modules'][0]['status']=='entry-map-difference'
        data=run([module(13)],options,False)
        assert data['summary']['entries']==0 and data['modules'][0]['reference_mapping_status']=='unsupported'
        assert data['modules'][0]['status']=='reference-mapping-unsupported'
        data=run([module(14)],options,False)
        assert data['summary']['playback_failures']==1
    print('PASS: full-duration oracle gate, last-row negative control and empty/rejected/missing references')


if __name__=='__main__': main()
