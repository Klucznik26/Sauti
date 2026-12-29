"""Feed 64 verified ASAP PLAY snapshots per control case to C012294 and check SDK PCM."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess

from probe_atari8_rmt_instrument_matrix import PINS, register_rows, sha
from probe_rmt_sap_pcm_sdk import scores
from rmt_v1_instrument_fixture import control_fixtures

MS = 1283
CYCLES = (MS*1773447+999)//1000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('matrix', 'probe', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--jobs', type=int, default=8, choices=range(1, 21))
    args = parser.parse_args()
    manifest = args.matrix/'report.json'
    here = Path(__file__).resolve().parent
    files = [manifest, args.probe, Path(__file__), here/'probe_atari8_rmt_pokey_reference.c',
             here/'rmt_reference_sdk.h', here/'rmt_reference_pcm.h', here/'rmt_v1_instrument_fixture.py',
             here/'probe_atari8_rmt_instrument_matrix.py', here/'probe_rmt_sap_pcm_sdk.py']
    pins = {str(p): sha(p) for p in files}
    report = json.loads(manifest.read_bytes())
    if (not report.get('finished') or report['source_pins'] != PINS or report['failures']
            or len(report['rows']) != 2048 or report['compared_rows'] != 2048*64):
        raise ValueError('incomplete ASAP controls')
    probe = args.probe.resolve()

    def check(case):
        i, data, meta = case
        source = report['rows'][i]
        folder = args.matrix/'controls'/f'{i:04d}'
        module = folder/'test.rmt'
        trace = (folder/'reference.rows').read_bytes()
        if (source['matrix'] != 'controls' or source['index'] != i or not source['equal']
                or source['count'] != 64 or module.read_bytes() != data
                or hashlib.sha256(data).hexdigest() != source['module_sha256']
                or hashlib.sha256(trace).hexdigest() != source['reference']['stdout_sha256']):
            raise ValueError(f'wrong input {i}')
        chips = meta['channels']//4
        raw = b''.join(register_rows(trace, 64, meta['channels'], False))
        cmd = [probe, module, str(CYCLES), '--strict', '--pcm', '--skctl-init',
               '--init-frame', '--play-rows', f'--sdk=0:{MS}']
        if i < 2:
            for bad in (raw[:-1], raw+b'\0', bytes([raw[0]^1])+raw[1:]):
                if subprocess.run(cmd, input=bad, capture_output=True, timeout=60).returncode != 1:
                    raise ValueError(f'undetected PLAY mutation {i}')
        result = subprocess.run(cmd, input=raw, capture_output=True, timeout=60)
        if result.returncode or result.stderr:
            raise ValueError(f'case {i}: {result.stderr[:300]!r}')
        lines = result.stdout.decode().splitlines()
        expected = ['PLAY rows=64 exact',
                    f'PAL cycles={CYCLES} chips={chips} writes={len(raw)} alignment=register Init64 schedule=default',
                    'INIT clocks=35568', 'RMT start_line=0']
        expected.extend(f'chip={chip} {kind}={k} differing=0' for chip in range(chips)
                        for kind, n in [('voice', 4), ('filter', 2), ('level', 1)] for k in range(n))
        if (lines[:len(expected)] != expected or len(lines) != len(expected)+chips+1
                or lines[-1] != f'SDK song=0 frames={MS*48} exact'):
            raise ValueError(f'incomplete digital or SDK output {i}')
        pcm = []
        for chip, line in enumerate(lines[len(expected):-1]):
            prefix = f'PCM chip={chip} frames={MS*48} peak='
            if not line.startswith(prefix):
                raise ValueError(f'wrong PCM layout {i}')
            pcm.append(line[len(prefix):].replace(' rms=', ' '))
        values = scores('\n'.join([f'{MS*48} {chips*11} {len(raw)}', *pcm]), chips, MS, len(raw))
        return dict(index=i, **meta, pcm=values, writes=len(raw), chip_clocks=chips*CYCLES, frames=MS*48)

    with ThreadPoolExecutor(args.jobs) as pool:
        rows = list(pool.map(check, control_fixtures()))
    if len(rows) != 2048 or any(sha(Path(p)) != h for p, h in pins.items()):
        raise ValueError('incomplete matrix or changed files')
    with args.output.open('x') as out:
        json.dump(dict(inputs=pins, rows=rows), out, indent=2)
    print('PASS', len(rows), 'cases', sum(r['chip_clocks'] for r in rows), 'chip clocks',
          sum(r['frames'] for r in rows), 'frames')


if __name__ == '__main__':
    main()
