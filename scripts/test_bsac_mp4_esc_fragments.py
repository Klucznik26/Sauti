#!/usr/bin/env python3
"""BSAC ESC in fMP4: sample flag padding, defaults, atomic indexes and live IO.

Generated classes are synthetic bit partitions, not external protected
conformance recordings or a claim of normative ESC category assignment.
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
from test_bsac_mp4_esc import box, mux


def full(tag, flags, *parts):
    return box(tag, struct.pack('>I', flags), *parts)


def children(data):
    pos = 0
    while pos < len(data):
        n, tag = struct.unpack_from('>I4s', data, pos)
        assert 8 <= n <= len(data) - pos
        yield tag, data[pos:pos + n]
        pos += n


def fragmented(frames, config, rate, channels, block, classes=3, segment=17,
               mode='trun', grouped=False, fault=None, bad_fragment=1, time_origin=0, mdhd_version=0, tfdt_mode='alternate', timescales=None, fractional=False, initial_frames=0, phases=None, quantized_origin=False, start_times=None, origin_rounding='floor', edits=None, movie_timescale=None, mvhd_version=0, init_fault=None, composition=None, composition_version=None):
    parts, pads = [[] for _ in range(classes)], [[] for _ in range(classes)]
    for i, frame in enumerate(frames):
        value = ''.join(f'{b:08b}' for b in frame)
        start = 0
        for c in range(classes):
            end = len(value) if c == classes - 1 else start + 3 + (c * 2 + (i if mode in ('trun', 'first', 'negative') else 0)) % 13
            bits = value[start:end];start = end
            padding = -len(bits) % 8
            bits += '1' * padding
            parts[c].append(bytes(int(bits[j:j + 8], 2) for j in range(0, len(bits), 8)))
            pads[c].append(padding)
    scales = [rate] * classes if timescales is None else timescales if isinstance(timescales, list) else [timescales] * classes
    assert len(scales) >= classes
    scales = scales[:classes]
    assert all(scale > 0 and (fractional or block * scale % rate == 0) and (quantized_origin or time_origin * scale % rate == 0) for scale in scales)
    assert origin_rounding in ('floor', 'ceil', 'nearest')
    assert quantized_origin or origin_rounding == 'floor'
    offset = {'floor': 0, 'ceil': rate - 1, 'nearest': rate // 2}[origin_rounding]
    if phases is None:
        phases = [(time_origin * scale + offset) % rate for scale in scales] if quantized_origin else [0] * classes
    assert len(phases) == classes and all(0 <= phase < rate for phase in phases)
    starts = [(time_origin * scale + offset) // rate for scale in scales] if start_times is None else start_times
    assert len(starts) == classes and all(0 <= t <= (1 << 64) - 1 for t in starts)
    assert start_times is None or quantized_origin
    assert 0 <= initial_frames < len(frames) and (not initial_frames or not time_origin)
    def boundary(c, i):
        return (i * block * scales[c] + phases[c]) // rate
    def duration(c, i):
        return boundary(c, i + 1) - boundary(c, i)
    ticks = [duration(c, 0) for c in range(classes)]
    empty = list(children(mux(frames[:initial_frames], config, rate, channels, block, classes=classes,
                              reverse=True, interleaved=True, mdhd_version=mdhd_version, timescales=scales, fractional=fractional, phases=phases, edits=edits, movie_timescale=movie_timescale, mvhd_version=mvhd_version, fault=init_fault, composition=composition, composition_version=composition_version)))
    init = dict(empty)[b'moov'][8:]
    defaults = [struct.pack('>IIIII', c + 1, 1, ticks[c], len(parts[c][0]), pads[c][0] << 17) for c in range(classes)]
    mvex = box(b'mvex', *(full(b'trex', 0, d) for d in defaults))
    init = box(b'moov', init, mvex)
    if initial_frames:
        def shift_chunks(raw):
            tag = raw[4:8]
            if tag in (b'moov', b'trak', b'mdia', b'minf', b'stbl'):
                return box(tag, *(shift_chunks(child) for _, child in children(raw[8:])))
            if tag == b'stco':
                out = bytearray(raw)
                for i in range(struct.unpack_from('>I', out, 12)[0]):
                    offset = struct.unpack_from('>I', out, 16 + 4 * i)[0]
                    struct.pack_into('>I', out, 16 + 4 * i, offset + len(mvex))
                return bytes(out)
            return raw
        init = shift_chunks(init)
    output = dict(empty)[b'ftyp'] + init + (dict(empty)[b'mdat'] if initial_frames else b'')
    for number, begin in enumerate(range(initial_frames, len(frames), segment)):
        end = min(begin + segment, len(frames))
        active = fault if number == bad_fragment else None
        order = [(c, i) for c in range(classes) for i in range(begin, end)] if grouped else [(c, i) for i in range(begin, end) for c in range(classes)]
        relative, payload = {}, bytearray()
        for c, i in order:
            relative[c, i] = len(payload);payload += parts[c][i]
        at = len(output)

        def moof(payload_start):
            tracks = []
            for c in reversed(range(classes)):
                base = payload_start + relative[c, begin] + 64 if mode == 'negative' else at
                flags = 1 if mode == 'negative' else 0x20000
                fields = struct.pack('>Q', base) if mode == 'negative' else b''
                if mode == 'tfhd':
                    flags |= 0x38
                    assert len({len(parts[c][i]) for i in range(begin, end)}) == 1
                    assert len(set(pads[c][begin:end])) == 1
                    fields += struct.pack('>III', duration(c, begin), len(parts[c][begin]), pads[c][begin] << 17)
                if active == 'description' and c == 0:
                    flags |= 2;fields = (struct.pack('>Q', base) if mode == 'negative' else b'') + struct.pack('>I', 2) + (fields[8:] if mode == 'negative' else fields)
                tfhd = full(b'tfhd', flags, struct.pack('>I', c + 1), fields)
                time = starts[c] + boundary(c, begin) + (1 if active == 'dts' and c == 0 else 0)
                if active == 'gap':
                    time += max(1, duration(c, begin))
                elif active == 'overlap':
                    time -= max(1, duration(c, begin))
                if tfdt_mode == 'none' or tfdt_mode == 'initial' and number > 0 or tfdt_mode == 'missing_class' and c == 0 or tfdt_mode == 'missing_later' and number > 0 and c == 0:
                    tfdt = b''
                else:
                    version1 = tfdt_mode == 'v1' or time > 0xffffffff or tfdt_mode == 'alternate' and number % 2
                    tfdt = full(b'tfdt', 0x1000000, struct.pack('>Q', time)) if version1 else full(b'tfdt', 0, struct.pack('>I', time))
                runs = []
                for i in range(begin, end - (1 if active == 'count' and c == 0 else 0)):
                    f = 1 if not (mode == 'inherited' and i != begin) else 0
                    record = struct.pack('>i', payload_start + relative[c, i] - base) if f else b''
                    sample_flags = pads[c][i] << 17
                    if active == 'padding' and c == 0 and i == begin:
                        sample_flags = ((pads[c][i] + 1) % 8) << 17
                    if mode not in ('trex', 'tfhd'):
                        f |= 0x200
                        size = 0 if active == 'size' and c == 0 and i == begin else len(parts[c][i])
                        if mode == 'first':
                            f |= 4;record += struct.pack('>I', sample_flags)
                        f |= 0x100
                        record += struct.pack('>II', duration(c, i - begin if active == 'phase_reset' and c == 0 else i) + (1 if active == 'duration' and c == 0 else 0), size)
                        if mode != 'first':
                            f |= 0x400;record += struct.pack('>I', sample_flags)
                    else:
                        default_duration = duration(c, begin) if mode == 'tfhd' else ticks[c]
                        actual_duration = duration(c, i)
                        if actual_duration != default_duration:
                            f |= 0x100;record += struct.pack('>I', actual_duration)
                        assert len(parts[c][i]) == len(parts[c][begin])
                        assert pads[c][i] == pads[c][begin]
                    if composition is not None or active in ('cts', 'cts_change'):
                        shift = 0 if composition is None else composition[c]
                        if active in ('cts', 'cts_change') and c == 0:
                            shift += 1
                        version = (1 if shift < 0 else 0) if composition_version is None else composition_version[c] if isinstance(composition_version, list) else composition_version
                        f |= 0x800 | version << 24;record += struct.pack('>I', shift & 0xffffffff)
                    if active == 'reserved' and c == 0:
                        f |= 2
                    if active == 'offset' and c == 0:
                        record = struct.pack('>i', -0x80000000) + record[4:]
                    if active == 'conflict' and c == 0:
                        f |= 4;record = record[:4] + struct.pack('>I', 0) + record[4:]
                    runs.append(full(b'trun', f, struct.pack('>I', 1), record))
                if active == 'missing' and c == 0:
                    continue
                tracks.append(box(b'traf', tfhd, tfdt, *runs))
                if active == 'duplicate' and c == 0:
                    tracks.append(tracks[-1])
            result = box(b'moof', full(b'mfhd', 0, struct.pack('>I', number + 1)), *tracks)
            if active == 'length':
                result = struct.pack('>I', len(result) - 1) + result[4:-1]
            return result

        metadata = moof(0)
        metadata = moof(at + len(metadata) + 8)
        output += metadata + box(b'mdat', payload)
    return output


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--smoke', action='store_true', help='only a small all-paths integration case')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_frag_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_frag_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-frag-') as tmp:
        work = Path(tmp)

        def raw(frames, config):
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(f)) + f for f in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, classes=3, mode='trun', grouped=False, oom=False, segment=17):
            nonlocal count
            config = asc(rate, block == 960, channels)
            data = fragmented(frames, config, RATES[rate], channels, block, classes, segment, mode, grouped)
            (work / 'in.mp4').write_bytes(data);raw(frames, config)
            flags = ['--seekable-only'] if grouped else ['--live-bounded']
            if oom:
                flags += ['--fragment-index', '--oom']
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block, *flags])
            count += 1
            print(f'PASS fMP4 ESC {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        check('smoke/atomic index', [quiet(1)] * 3, segment=1, oom=True)
        if a.smoke:
            return
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], classes=6, oom=name == 'harp32')
        for mode, small, channels, short in itertools.product((0, 1), (False, True), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * 130,
                  3, channels, 960 if small else 1024, classes=6)
        for mode in ('trun', 'tfhd', 'trex', 'first', 'negative', 'inherited'):
            check(f'default/offset mode={mode}', [quiet(1)] * 131, classes=1 if mode == 'inherited' else 6, mode=mode)
        for classes in range(1, 7):
            check(f'classes={classes}', [quiet(1)] * 131, classes=classes)
        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            check(f'rate={rate} small={small} ch={channels}', [quiet(channels)] * 3, rate, channels, 960 if small else 1024, segment=1)
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 131, channels=2)
        check('grouped physical classes', [quiet(1)] * 131, grouped=True)
        check('bounded live index over many fragments', [quiet(1)] * 2200, classes=6)

        prefix = [quiet(1)] * 2
        raw(prefix, asc(4, False, 1))
        for fault in ('duration', 'size', 'dts', 'count', 'missing', 'duplicate', 'description', 'cts', 'reserved', 'offset', 'conflict', 'length'):
            data = fragmented(prefix * 2, asc(4, False, 1), 44100, 1, 1024, segment=2, fault=fault)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        data = fragmented(prefix * 2, asc(4, False, 1), 44100, 1, 1024, segment=2, fault='padding')
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail']);damaged += 1
        data = fragmented(prefix + [quiet(1)], asc(4, False, 1), 44100, 1, 1024, segment=2)
        for cut in (1, 7, 31):
            (work / 'bad.mp4').write_bytes(data[:-cut])
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail']);damaged += 1
        clean = fragmented(prefix, asc(4, False, 1), 44100, 1, 1024, segment=2)
        (work / 'bad.mp4').write_bytes(clean + b'\0' * 4)
        run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        print(f'PASS fMP4 ESC: {count} streams, {rejected} rejected fragments, {damaged} damaged tails')


if __name__ == '__main__':
    main()
