"""Validate and export clocked register traces for the pinned VGM 1.61 POKEY corpus."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import hashlib
import json
from pathlib import Path
import struct


def digest(data):
    return hashlib.sha256(data).hexdigest()


def decode(data):
    def word(offset):
        return struct.unpack_from('<I', data, offset)[0]

    if data[:4] != b'Vgm ' or word(8) != 0x161:
        raise ValueError('Expected VGM 1.61')
    pos, end = 0x34 + word(0x34), 4 + word(4)
    if not 0xb4 <= pos < end <= len(data):
        raise ValueError('Invalid data bounds')
    chips = 2 if word(0xb0) & 0x40000000 else 1
    hz = word(0xb0) & 0x3fffffff
    events, ticks = [], 0
    while pos < end:
        op = data[pos]
        pos += 1
        if op == 0xbb:
            reg, value = data[pos:pos+2]
            pos += 2
            events.append(((ticks*hz+44099)//44100, reg >> 7, reg & 127, value))
        elif op == 0x61:
            ticks += struct.unpack_from('<H', data, pos)[0]
            pos += 2
        elif op in (0x62, 0x63):
            ticks += 735 if op == 0x62 else 882
        elif 0x70 <= op <= 0x7f:
            ticks += (op & 15) + 1
        elif op == 0x66:
            break
        else:
            raise ValueError(f'Unexpected command {op:#x}')
    else:
        raise ValueError('Missing end command')
    if not events or ticks != word(0x18):
        raise ValueError('Incomplete trace')
    # Observe a write exactly at EOF without adding an output PCM frame.
    clocks = max((ticks*hz+44099)//44100, events[-1][0]+1)
    return chips, hz, clocks, events


def run(row):
    packed = Path(row['file']).read_bytes()
    data = Path(row['expanded']).read_bytes()
    if gzip.decompress(packed) != data or digest(data) != row['expanded_sha256']:
        raise ValueError(row['file'])
    chips, hz, clocks, events = decode(data)
    if not 192000 <= hz <= 20000000 or any(chip >= chips or reg > 15 for _, chip, reg, _ in events):
        raise ValueError('Invalid POKEY trace')
    with (directory / (row['expanded_sha256'] + '.events')).open('x') as trace:
        print(chips, len(events), clocks, hz, file=trace)
        for event in events:
            print(*event, file=trace)
    print(row['file'], len(events), clocks, flush=True)
    return len(events), clocks, chips*clocks


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--jobs', type=int, default=3)
    args = parser.parse_args()
    pinned = json.loads(Path('tests/vgm_pokey_corpus_sources.json').read_text())['tracks']
    rows = json.loads(args.manifest.read_text())
    actual = [(digest(Path(r['file']).read_bytes()), r['expanded_sha256']) for r in rows]
    if sorted(actual) != sorted((r['sha256'], r['expanded_sha256']) for r in pinned):
        raise SystemExit('Corpus differs from pinned inputs')
    directory = args.output
    directory.mkdir()
    with ThreadPoolExecutor(args.jobs) as pool:
        totals = tuple(map(sum, zip(*pool.map(run, rows))))
    if totals != (82363, 1238210250, 1889056105):
        raise SystemExit(f'Unexpected trace totals {totals}')
    print('PASS: writes, clocks, chip steps', totals)
