#!/usr/bin/env python3
"""Round-trip real mono video-frame snapshots through external lzss-sap.

asapscan -d samples once per video frame, even for faster players. This
checks the compressed dump, not the waveform of the original executable.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from convert_atari8_asapscan_sapr import convert, timing


def run(cmd):
    proc = subprocess.run(list(map(str, cmd)), capture_output=True, text=True)
    if proc.returncode:
        raise SystemExit(f'{cmd}: {proc.stderr} {proc.stdout[:300]}')
    return proc.stdout.strip()


def source(path, song, scanner):
    data = path.read_bytes()
    header, _, payload = data.partition(b'\r\n\r\n' if song is None else b'\xff\xff')
    lines = header.split(b'\r\n')
    if not payload or lines[0] != b'SAP' or b'STEREO' in lines or any(x.startswith(b'COVOX') for x in lines):
        raise SystemExit(f'Expected a mono SAP without COVOX: {path}')
    ntsc = b'NTSC' in lines
    period, source_clock, clock = timing(ntsc)
    if song is None:
        if b'TYPE R' not in lines or any(x.startswith(b'FASTPLAY') and x.split()[1:] != [str(period//114).encode()] for x in lines):
            raise SystemExit('Expected video-rate SAP R')
        raw = payload
    else:
        times = [x[5:] for x in lines if x.startswith(b'TIME ')]
        if not scanner or not 0 <= song < len(times):
            raise SystemExit('Executable SAP needs --asapscan and a subsong with TIME')
        match = re.fullmatch(rb'(\d\d?):([0-5]\d)(?:\.(\d{1,3}))?(?: LOOP)?', times[song])
        if not match:
            raise SystemExit(f'Unsupported TIME {times[song]}')
        ms = (int(match[1])*60+int(match[2]))*1000+int((match[3] or b'').ljust(3,b'0'))
        rows = (ms*source_clock+period*1000-1)//(period*1000)
        if not 1 <= rows <= 30000:
            raise SystemExit(f"Out-of-budget TIME {times[song]}")
        dump = run([scanner, '-d', '-s', song, path]).splitlines()
        sapr, _, chips = convert(dump, rows, ntsc)
        if chips != 1:
            raise SystemExit('Expected one POKEY in ASAP dump')
        raw = sapr.split(b'\r\n\r\n', 1)[1]
    if not 0 < len(raw) <= 30000*9 or len(raw)%9:
        raise SystemExit('Invalid or over-budget register dump')
    return ('ntsc' if ntsc else 'pal'), bytes(raw), len(raw)//9*period*8000//clock


def canonical(raw):
    # Producer simplifies silent, volume-only and pure-tone AUDC bits.
    expected = bytearray(raw)
    for reg in (1, 3, 5, 7):
        for i in range(reg, len(raw), 9):
            v = raw[i]
            if not v & 15:
                expected[i] = 0
            elif v & 16:
                expected[i] = v & 0x1f
            elif v & 32:
                expected[i] = v & 0xbf
    return expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('encoder', type=Path)
    parser.add_argument('bin', type=Path, help='output of run_atari8_lzss_custom_tests.sh')
    parser.add_argument('--asapscan', type=Path)
    parser.add_argument('--sap', nargs=2, action='append', default=[], metavar=('FILE','SONG'))
    parser.add_argument('--sapr', type=Path, action='append', default=[])
    parser.add_argument('--case', type=int, choices=range(16),
                        help='4 * profile index (8,12,16,custom) + 2 * legacy + exact')
    args = parser.parse_args()
    sources = [(Path(p), int(s)) for p,s in args.sap]+[(p,None) for p in args.sapr]
    if not sources:
        parser.error('provide --sap FILE SONG or --sapr FILE')
    cases = adapters = pcm = 0
    with tempfile.TemporaryDirectory() as tmp:
        sap, raw, packed = [Path(tmp)/name for name in ('input.sapr','expected.raw','out.lzss')]
        for path, song in sources:
            clock, data, frames = source(path, song, args.asapscan)
            rows = len(data)//9
            sap.write_bytes(b'SAP\r\nTYPE R\r\n\r\n'+data)
            expected = canonical(data)
            raw.write_bytes(expected)
            print(path.name, song, clock, rows, frames, 'AUDC changes', sum(a!=b for a,b in zip(data,expected)), flush=True)
            for profile, off, length, minimum, flags in [
                    ('lzss8',4,4,2,['-8']), ('lzss12',7,5,2,['-2']), ('lzss16',8,8,1,['-6']),
                    ('custom',10,6,3,['-o','10','-l','6','-m','3'])]:
                for version in ('current','legacy'):
                    for tail in ('normal','exact'):
                        legacy, exact = int(version=='legacy'), int(tail=='exact')
                        index = ('lzss8', 'lzss12', 'lzss16', 'custom').index(profile)
                        if args.case is not None and args.case != 4*index + 2*legacy + exact:
                            continue
                        packed.unlink(missing_ok=True)
                        run([args.encoder,'-q',*flags,*(['-x'] if legacy else []),*(['-e'] if exact else []),sap,packed])
                        params = [packed,raw,off,length,minimum,version,tail]
                        proof = run([args.bin/'native',*params])
                        if proof != f'PASS: custom registers offset={off} length={length} minimum={minimum} legacy={legacy} exact={exact} frames={rows}':
                            raise SystemExit(f'Incomplete register evidence {proof}')
                        proof = run([args.bin/'host',*params,clock,profile])
                        count = 1 if profile=='custom' else 3
                        if proof != f'PASS: song {clock} {profile} {version} {tail} rows={rows} frames={frames} adapters={count}':
                            raise SystemExit(f'Incomplete PCM evidence {proof}')
                        cases += 1
                        adapters += count
                        pcm += frames*count
    print(f'PASS: {len(sources)} sources, {cases} register streams, {adapters} adapter runs, {pcm} PCM frames')


if __name__ == '__main__':
    main()
