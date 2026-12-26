#!/usr/bin/env python3
"""Verify timed writes against single clocks and measure both modes against saved WAVs."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import wave

import numpy as np
from probe_rmt_player_pcm import RATE, metrics, require, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus','renderer','baseline','output'):
        parser.add_argument(key,type=Path)
    args = parser.parse_args()
    manifest = json.loads(Path(__file__).with_name('rmt_v1_reported_cases.json').read_text())
    baseline = args.baseline/'report.json'
    report = json.loads(baseline.read_text())
    expected = [(name,i,line) for name,case in manifest.items() for i,line in enumerate(case['lines'])]
    require(report['rate']==RATE and expected==[(r['module'],r['song'],r['line']) for r in report['rows']],
            'need a complete probe_rmt_player_pcm report')
    renderer = args.renderer.resolve()
    result = dict(rate=RATE, renderer=sha(renderer), baseline=sha(baseline), rows=[])
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp)/'output.raw'
        for row in report['rows']:
            name,song = row['module'],row['song']
            module = args.corpus/name
            if not module.exists():
                module = args.corpus/name.replace('.sap.rmt','.rmt')
            require(sha(module)==manifest[name]['sha256']==row['module_sha256'], 'module mismatch')
            folder = args.baseline/name
            with wave.open(str(folder/f'{song}.wav'),'rb') as wav:
                channels = wav.getnchannels()
                require(wav.getframerate()==RATE and wav.getsampwidth()==2 and channels in (1,2)
                        and wav.getnframes()==row['asap_frames'], 'invalid WAV format')
                pcm = wav.readframes(wav.getnframes())
            require(hashlib.sha256(pcm).hexdigest()==row['asap_sha256'], 'reference changed')
            reference = np.frombuffer(pcm,'<i2').reshape(-1,channels)
            player = folder/f'{song}.raw'
            require(sha(player)==row['player_sha256'], 'player capture changed')
            frames = row['player_frames']
            normal = np.memmap(player,dtype='<i2',mode='r',shape=(frames,channels))
            shared = min(frames,len(reference))
            entry = dict(module=name,song=song,line=row['line'],frames=frames,shared=shared)
            for mode in ('batch','scalar'):
                command = [renderer,module,raw,f'--frames={frames}',f'--subsong={song}','--timed-writes']
                if mode=='scalar':
                    command.append('--single-cycle')
                run = subprocess.run(command,check=True,timeout=600,capture_output=True,text=True)
                require(run.stderr.strip()==f"RMT selection: subsong={song} start_line={row['line']}",
                        'wrong song selection')
                require(raw.stat().st_size==frames*channels*2, 'short timed output')
                entry[mode] = sha(raw)
            require(entry['batch']==entry['scalar'], 'timed output differs from single-clock rendering')
            timed = np.fromfile(raw,dtype='<i2').reshape(-1,channels)
            for label,data in (('simultaneous',normal),('staggered',timed)):
                entry[label] = [metrics(data[:shared,ch],reference[:shared,ch]) for ch in range(channels)]
            result['rows'].append(entry)
            print(name,song,frames,entry['batch'],flush=True)
    require(sha(renderer)==result['renderer'] and sha(baseline)==result['baseline'],'inputs changed')
    with args.output.open('x') as out:
        json.dump(result,out,indent=2,allow_nan=False)


if __name__=='__main__':
    main()
