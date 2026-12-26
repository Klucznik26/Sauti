#!/usr/bin/env python3
"""Compare historical v0 register traffic and PCM through Sauti's exact cycle EOF."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_rmt_dispatch import build_reference, check, sha
from probe_rmt_sap_pcm_sdk import convert, scores

# Regression lengths for Sauti's intro + one loop, not a TIME from SAP.
TICKS = dict(delta=3840, horror=2112, first=2560, audctl=1024, bassandnoise=512,
             speedchanges=688, likeac64=1024, multiecho=528, humblebee=1024, trackloops=768)
PLAYERS = ['b04d6378cad334533abfa965c6fc4765df9fa77b9f2d0ba54703bcc79e76b76c',
           '26e859c765aea40b4d75c1faae751b1c5dfae695842a20d93ae7909241ed3e04']


def wrapper(data, player, stereo):
    marker, start, end = struct.unpack_from('<HHH', data)
    if marker != 65535 or start != 0x4000 or not start < end <= len(data)+start-7:
        raise ValueError('unexpected module addresses')
    # Test INIT supplies the module address and line zero to the old player.
    init = bytes.fromhex('a2 00 a0 40 a9 00 4c 00 34')
    header = b'SAP\r\nTYPE B\r\nINIT 3F00\r\nPLAYER 3403\r\n'
    if stereo:
        header += b'STEREO\r\n'
    return (header + player + data[:end-start+7] +
            struct.pack('<HHH',65535,0x3f00,0x3f00+len(init)-1) + init)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('audit','asap','chip','tracer','probe','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,11))
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    manifest = here/'rmt_v0_historical_sources.json'
    chip = here/'atari8_pokey_reference_sources.json'
    bridge = here/'asap_pokey_write_bridge.inc'
    files = [manifest,chip,bridge,args.tracer,args.probe,args.asap/'asap.c',args.asap/'asap.h',
             Path(__file__),*(here/p for p in ('probe_rmt_dispatch.py','probe_rmt_init_frame.py',
             'probe_atari8_asap_writes.py','probe_rmt_sap_pcm_sdk.py','probe_rmt_sap_pcm_sdk.c',
             'rmt_reference_pcm.h','trace_atari8_rmt_writes.c'))]
    pins = {str(p):sha(p) for p in files}

    def pinned(p, expected):
        if sha(p)!=expected:
            raise ValueError(f'wrong input {p}')
        pins[str(p)] = expected
        return p

    for f in json.loads(chip.read_bytes())['files']:
        pinned(args.chip/Path(f['path']).name,f['sha256'])
    players = [pinned(args.audit/f'original-player-{i}.obx',h) for i,h in enumerate(PLAYERS)]
    corpus = json.loads(manifest.read_bytes())

    def inputs(group):
        result = {}
        for item in corpus[group]:
            p = args.audit/'extracted'/Path(item['archive']).stem/item['member']
            if p.stem in result:
                raise ValueError('duplicate file')
            result[p.stem] = pinned(p,item['sha256'])
        return result

    modules = inputs('modules')
    exports = inputs('official_sap_controls')
    if modules.keys()!=TICKS.keys() or exports.keys()!={'delta','first','horror'}:
        raise ValueError('unexpected corpus')

    def run(name):
        path = modules[name]
        data = path.read_bytes()
        chips = {b'RMT4':1,b'RMT8':2}[data[6:10]]
        if data[12:14]!=b'\x01\x00':
            raise ValueError('expected v0 at engine speed 1')
        root = work/name
        root.mkdir()
        for binary in ('hooked','plain'):
            (root/binary).symlink_to(work/binary)
        sap = exports.get(name)
        if not sap:
            sap = root/'wrapped.sap'
            sap.write_bytes(wrapper(data,players[chips-1].read_bytes(),chips==2))
        ticks = TICKS[name]
        frames = ticks*35568*48000//1773447
        ms = (frames+47)//48
        entry = dict(song=0,start_line=0,duration_ms=ms,status='pass',scanlines_per_row=312,
                     requested_rows=(ms*1773447+35568000-1)//35568000)
        # ASAP accepts milliseconds. Compare stores through the last PCM clock
        # only, excluding any next PLAY in the partially used millisecond.
        r = check(root,path,entry,args.tracer.resolve(),sap,frames=frames)
        if r['different'] or r['writes']!=ticks*9*chips:
            raise ValueError(f'wrong register trace: {r}')
        events = root/'events'
        convert(root/'dispatch.tsv',events,chips,312,ms,r['writes'],frames=frames)
        log = subprocess.check_output([args.probe.resolve(),path,events,str(frames),
                                       str(chips),'--v0'],text=True,timeout=1200)
        pcm = scores(log,chips,ms,r['writes'],frames=frames)
        print(name,frames,pcm,flush=True)
        return dict(**r,frames=frames,ticks=ticks,pcm=pcm,official=name in exports,
                    sap_sha256=sha(sap),events_sha256=sha(events))

    with tempfile.TemporaryDirectory(dir=args.output.resolve().parent) as tmp:
        work = Path(tmp)
        build_reference(work,args.asap/'asap.c',bridge)
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            rows = list(pool.map(run,TICKS))
    if any(sha(Path(p))!=h for p,h in pins.items()):
        raise ValueError('inputs changed')
    with args.output.open('x') as out:
        json.dump(dict(inputs=pins,rows=rows),out,indent=2)
    print('PASS',len(rows),'modules',sum(r['frames'] for r in rows),'frames')


if __name__=='__main__':
    main()
