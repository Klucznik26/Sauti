#!/usr/bin/env python3
"""Exercise the external-oracle gate, including failures at the final row."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


PROBE = Path(__file__).with_name('probe_atari8_rmt_all_subsongs.py').resolve()
STUB = r'''#!/usr/bin/env python3
from pathlib import Path
import sys
name=Path(sys.argv[0]).name
if name=='asapconv':
    source=Path(sys.argv[-1]).read_text()
    if source in ('reject','both-reject'): sys.exit(1)
    count=2 if source=='multi' else 1
    header='SAP\r\nSONGS %d\r\n'%count
    if source!='missing': header+='TIME 00:00.100\r\n'*count
    Path(sys.argv[2]).write_bytes(header.encode()+b'\xff\xff')
elif name=='list':
    if Path(sys.argv[-1]).read_text() in ('enum-fail','both-reject'): sys.exit(1)
    print('2 0 4' if Path(sys.argv[-1]).read_text()=='multi' else '1 0')
elif name=='asapscan':
    for i in range(5): print('%6.2f: '%(i*.02)+'00 '*9,flush=True)
else:
    source=Path(sys.argv[1]).read_text()
    for i in range(int(sys.argv[2])):
        print(str(i)+' '+('01' if source=='late-error' and i==4 else '00')+' 00'*8)
'''


def main():
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-oracle-gate-') as tmp:
        root=Path(tmp)
        for name in ('asapscan','asapconv','registers','list'):
            path=root/name
            path.write_text(STUB)
            path.chmod(0o755)
        corpus=root/'corpus'
        corpus.mkdir()
        report=root/'report.json'
        def run(contents, options, expected):
            for path in corpus.iterdir(): path.unlink()
            for i,content in enumerate(contents): (corpus/f'{i}.rmt').write_text(content)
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
    print('PASS: full-duration oracle gate, last-row negative control and empty/rejected/missing references')


if __name__=='__main__': main()
