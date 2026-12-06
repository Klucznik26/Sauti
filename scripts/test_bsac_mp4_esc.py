#!/usr/bin/env python3
"""BSAC epConfig=1 MP4 dependency tracks with exact per-sample padb bits.

Synthetic bit partitions exercise transport reconstruction; they are not
new external protected recordings or normative category assignments.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, RATES, asc, byte_aligned, load, quiet


def box(tag, *parts):
    body = b''.join(parts)
    return struct.pack('>I4s', len(body) + 8, tag) + body


def full(tag, *parts):
    return box(tag, b'\0' * 4, *parts)


def desc(tag, body):
    assert len(body) < 128
    return bytes((tag, len(body))) + body


def mux(frames, config, rate, channels, block, classes=3, reverse=False, fault=None, interleaved=False, gap=0, faststart=True, mdat_per_au=False, mdhd_version=0, timescales=None, fractional=False, phases=None, first_durations=None, edits=None, movie_timescale=None, mvhd_version=0, composition=None, composition_version=None, ctts_tables=None):
    phases = [0] * classes if phases is None else phases
    assert len(phases) == classes and all(0 <= phase < rate for phase in phases)
    data = [[] for _ in range(classes)]
    pads = [[] for _ in range(classes)]
    for i, frame in enumerate(frames):
        value = ''.join(f'{b:08b}' for b in frame)
        start = 0
        for c in range(classes):
            end = len(value) if c == classes - 1 else start + 1 + (2 * c + i) % 17
            bits = value[start:end];start = end
            padding = -len(bits) % 8
            # Pad values are metadata, unused bits deliberately nonzero.
            padded = bits + '1' * padding
            data[c].append(bytes(int(padded[j:j + 8], 2) for j in range(0, len(padded), 8)))
            pads[c].append(padding)
    config = byte_aligned(config[:-2] + '01')
    order = list(reversed(range(classes))) if reverse else list(range(classes))
    ftyp = box(b'ftyp', b'isom\0\0\0\0isommp42')

    def moov(offsets):
        tracks = []
        for c in order:
            n = len(frames)
            if fault == 'count' and c == classes - 1:
                n -= 1
            dep = c if c else 0
            if fault == 'cycle' and c == 0:
                dep = classes
            if fault == 'roots' and c == classes - 1:
                dep = 0
            if fault == 'unknown' and c == classes - 1:
                dep = 123
            dsi = config if not (fault == 'config' and c == classes - 1) else byte_aligned(asc(5, block == 960, channels)[:-2] + '01')
            esds = full(b'esds', desc(3, struct.pack('>HB', c + 1, 0) + desc(4, b'\x40\x15' + b'\0' * 11 + desc(5, dsi)) + desc(6, b'\x02')))
            entry = box(b'mp4a', b'\0' * 6 + struct.pack('>H', 1) + b'\0' * 8 + struct.pack('>HHHHI', channels, 16, 0, 0, rate << 16 if rate < 65536 else 0), esds)
            stsd = full(b'stsd', struct.pack('>I', 1), entry)
            scale = rate if timescales is None else timescales[c] if isinstance(timescales, list) else timescales
            assert scale > 0 and (fractional or block * scale % rate == 0)
            durations = [((i + 1) * block * scale + phases[c]) // rate - (i * block * scale + phases[c]) // rate for i in range(n)]
            if first_durations is not None and c == 0:
                assert len(first_durations) == n
                durations = list(first_durations)
            if fault == 'duration' and c == classes - 1:
                durations = [d + 1 for d in durations]
            if fault == 'shift_stts' and c == 0:
                durations = durations[1:] + durations[:1]
            if fault == 'break_stts' and c == 0:
                carries = [i for i, d in enumerate(durations) if d == block * scale // rate + 1]
                left, right = carries[0] + 1, carries[1]
                assert durations[left] != durations[right]
                durations[left], durations[right] = durations[right], durations[left]
            runs = []
            for duration in durations:
                if runs and runs[-1][1] == duration:
                    runs[-1][0] += 1
                else:
                    runs.append([1, duration])
            stts = full(b'stts', struct.pack('>I', len(runs)), *(struct.pack('>II', *run) for run in runs))
            stsc = full(b'stsc', struct.pack('>IIII', 1, 1, 1 if interleaved else n, 1)) if n else full(b'stsc', struct.pack('>I', 0))
            sizes = b''.join(struct.pack('>I', len(s)) for s in data[c][:n])
            stsz = full(b'stsz', struct.pack('>II', 0, n), sizes)
            stco = full(b'stco', struct.pack('>I', n), b''.join(struct.pack('>I', x) for x in offsets[c][:n])) if interleaved else full(b'stco', struct.pack('>II', 1, offsets[c]))
            if not n:
                stco = full(b'stco', struct.pack('>I', 0))
            pad = bytearray()
            for i in range(0, n, 2):
                values = list(pads[c])
                if fault == 'tail_pad' and c == 0:
                    values[-1] = (values[-1] + 1) % 8
                pad.append(values[i] | ((values[i + 1] if i + 1 < n else 0) << 4))
            if fault == 'reserved' and c == 0:
                pad[0] |= 8
            if fault == 'odd' and c == 0:
                pad[-1] |= 0x10
            padb = full(b'padb', struct.pack('>I', n + (1 if fault == 'pad_count' and c == 0 else 0)), pad)
            if fault == 'missing_pad' and c == 0:
                padb = b''
            stbl = box(b'stbl', stsd, stts, stsc, stsz, stco, padb)
            composition_box = b''
            if composition is not None:
                value = composition[c]
                version = (1 if value < 0 else 0) if composition_version is None else composition_version[c] if isinstance(composition_version, list) else composition_version
                runs = [(n // 2, value), (n - n // 2, value)] if n > 2 else [(n, value)] if n else []
                composition_box = box(b'ctts', struct.pack('>II', version << 24, len(runs)), *(struct.pack('>II', count, offset & 0xffffffff) for count, offset in runs))
            if ctts_tables is not None and ctts_tables[c] is not None:
                composition_box = box(b'ctts', ctts_tables[c])
            if fault == 'ctts' and c == 0:
                composition_box = full(b'ctts', struct.pack('>III', 1, n, 1))
            if fault == 'duplicate_ctts' and c == 0:
                composition_box += composition_box
            stbl = box(b'stbl', stsd, stts, stsc, stsz, stco, padb, composition_box)
            minf = box(b'minf', full(b'smhd', b'\0' * 4), box(b'dinf', full(b'dref', struct.pack('>I', 1), box(b'url ', b'\0\0\0\1'))), stbl)
            elapsed = sum(durations)
            mdhd = box(b'mdhd', struct.pack('>IQQIQHH', 0x1000000, 0x100000001, 0x100000002, scale, elapsed, 0, 0)) if mdhd_version == 1 else full(b'mdhd', struct.pack('>IIIIHH', 0, 0, scale, elapsed, 0, 0))
            mdia = box(b'mdia', mdhd, full(b'hdlr', struct.pack('>I4s', 0, b'soun'), b'\0' * 12), minf)
            ident = 1 if fault == 'id' and c == classes - 1 else c + 1
            tkhd = full(b'tkhd', struct.pack('>IIIII', 0, 0, ident, 0, n * block), b'\0' * 60)
            tref = box(b'tref', box(b'dpnd', struct.pack('>I', dep))) if dep else b''
            edit_box = box(b'edts', full(b'elst', struct.pack('>I', 0))) if fault == 'edits' and c == 0 else b''
            if edits is not None and edits[c] is not None:
                edit_payload = box(b'elst', edits[c])
                if fault == 'duplicate_elst' and c == 0:
                    edit_payload += edit_payload
                edit_box = box(b'edts', edit_payload)
            if fault == 'duplicate_edts' and c == 0:
                edit_box += edit_box
            tags = b''
            if fault == 'smpb':
                priming = 2 * block + 9
                text = f'00000000 {priming:08x} 00000007 {len(frames) * block - priming - 7:08x}'.encode()
                tags = box(b'udta', b'iTunSMPB', box(b'data', b'\0' * 8, text))
            tracks.append(box(b'trak', tkhd, tref, mdia, edit_box, tags))
        movie = b''
        if movie_timescale is not None:
            head = struct.pack('>IQQIQ', mvhd_version << 24, 0, 0, movie_timescale, 0) if mvhd_version == 1 else struct.pack('>IIIII', mvhd_version << 24, 0, 0, movie_timescale, 0)
            movie = box(b'mvhd', head, b'\0' * 80)
            if fault == 'duplicate_mvhd':
                movie += movie
        return box(b'moov', movie, *tracks, box(b'mvex') if fault == 'mvex' else b'')

    metadata = moov([[0] * len(frames) for _ in range(classes)] if interleaved else [0] * classes)
    offset = len(ftyp) + (len(metadata) if faststart else 0) + (0 if mdat_per_au else 8)
    offsets = [[] for _ in range(classes)] if interleaved else []
    body = []
    if interleaved:
        for i in range(len(frames)):
            frame_parts = []
            if mdat_per_au:
                offset += 8
            for c in range(classes):
                frame_parts.append(b'\xa5' * gap);offset += gap
                offsets[c].append(offset)
                frame_parts.append(data[c][i]);offset += len(data[c][i])
            if mdat_per_au:
                body.append(box(b'mdat', *frame_parts))
            else:
                body.extend(frame_parts)
    else:
        for c in range(classes):
            offsets.append(offset)
            body.extend(data[c]);offset += sum(map(len, data[c]))
    metadata = moov(offsets)
    assert not mdat_per_au or interleaved
    media = b''.join(body) if mdat_per_au else box(b'mdat', *body)
    return ftyp + metadata + media if faststart else ftyp + media + metadata



def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    args = p.parse_args()
    vm = load('bsac_mp4_esc_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_mp4_esc_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-mp4-esc-') as tmp:
        work = Path(tmp)

        def check(name, frames, rate=4, channels=1, block=1024, classes=3, reverse=False, oom=False):
            nonlocal count
            config = asc(rate, block == 960, channels)
            (work / 'in.mp4').write_bytes(mux(frames, config, RATES[rate], channels, block, classes, reverse))
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(f)) + f for f in frames))
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            run([args.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block, *(['--seekable-only'] if classes > 1 and len(frames) > 1 else []), *(['--oom'] if oom else [])])
            count += 1
            print(f'PASS MP4 ESC {name}: {len(frames)} AUs exact PCM/seek/reset and input-mode checks', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], classes=6, reverse=True, oom=name == 'harp32')
        for mode, small, channels, short in itertools.product((0, 1), (False, True), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * (3 if short else 130),
                  3, channels, 960 if small else 1024, classes=2 if short else 6, reverse=bool(mode))
        for classes in range(1, 7):
            check(f'classes={classes}', [quiet(1)] * 131, classes=classes, reverse=True)
        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            check(f'rate={rate} small={small} ch={channels}', [quiet(channels)], rate, channels, 960 if small else 1024)
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 131, channels=2, reverse=True)
        for fault in ('count', 'cycle', 'roots', 'unknown', 'config', 'duration', 'reserved', 'odd', 'pad_count', 'missing_pad', 'ctts', 'id', 'edits', 'mvex'):
            data = mux([quiet(1)] * 3, asc(4, False, 1), 44100, 1, 1024, fault=fault)
            (work / 'bad.mp4').write_bytes(data)
            run([args.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        (work / 'in.asc').write_bytes(byte_aligned(asc(4, False, 1)))
        (work / 'in.aus').write_bytes(struct.pack('>I', 64) + quiet(1))
        run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'first.f32'])
        bad = mux([quiet(1)] * 2, asc(4, False, 1), 44100, 1, 1024, fault='tail_pad')
        (work / 'tail.mp4').write_bytes(bad)
        run([args.probe.resolve(), work / 'tail.mp4', work / 'first.f32', 44100, 1, 1024, '--seekable-only', '--bad-tail'])
        print(f'PASS MP4 ESC: {count} streams, {rejected} rejected inputs, damaged-tail seek/reset recovery')


if __name__ == '__main__':
    main()
