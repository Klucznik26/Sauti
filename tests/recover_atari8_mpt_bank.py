#!/usr/bin/env python3
"""Extract an intact MD1/MD2 bank rejected by a canonical ASAP export check.

This does not recognize a codec or repair samples. Supply an independently
identified native module and explicit bank variant. Every output byte comes
from an unchanged SAP segment. Extraction is not playback acceptance.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def sha(data):
    return hashlib.sha256(data).hexdigest()


def recover(sap, native):
    if not sap.startswith((b'SAP\r\n', b'SAP\n')):
        raise ValueError('expected SAP header')
    offset = sap.find(b'\xff\xff')
    if offset < 0 or b'TYPE D' not in sap[:offset].splitlines():
        raise ValueError('expected SAP-D binary image')
    segments = []
    while offset < len(sap):
        if sap[offset:offset+2] == b'\xff\xff':
            offset += 2
        if len(sap)-offset < 4:
            raise ValueError('truncated load header')
        start, end = struct.unpack_from('<HH', sap, offset)
        offset += 4
        length = end-start+1
        if length <= 0 or length > len(sap)-offset:
            raise ValueError('invalid or truncated load segment')
        if any(start <= hi and lo <= end for lo, hi, _ in segments):
            raise ValueError('overlapping load segments')
        segments.append((start, end, sap[offset:offset+length]))
        offset += length
    if len(segments) < 2:
        raise ValueError('missing bank segment')
    start, end, module = segments[0]
    expected = b'\xff\xff'+struct.pack('<HH', start, end)+module
    if native != expected:
        raise ValueError('native module is not the unchanged first SAP segment')
    start, end, bank = segments[1]
    if start & 255 != 0xe0 or len(bank) < 32 or bank[0]*256 != start+32:
        raise ValueError('bank header address mismatch')
    used, page, count = 32, bank[0], 0
    for i in range(16):
        first, stop = bank[i], bank[i+16]
        if not first:
            if any(bank[i:16]) or any(bank[i+16:32]):
                raise ValueError('nonempty sample after table terminator')
            break
        if first != page or stop <= first:
            raise ValueError('noncontiguous or empty sample')
        length = (stop-first)*256
        if length > len(bank)-used:
            raise ValueError('missing sample bytes; padding is forbidden')
        used += length
        page = stop
        count += 1
    if not count:
        raise ValueError('empty sample bank')
    return bank, {'segment_start': start, 'segment_end': end,
                  'sample_count': count, 'used_bytes': used,
                  'trailing_bytes': len(bank)-used}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sap', type=Path)
    parser.add_argument('native', type=Path)
    parser.add_argument('output', type=Path, help='new directory')
    parser.add_argument('--bank', choices=('d8', 'd15'), required=True,
                        help='independently established variant; never guessed')
    args = parser.parse_args()
    family = args.native.suffix.lower()[1:]
    if family not in ('md1', 'md2') or (family == 'md2' and args.bank != 'd8'):
        parser.error('expected MD1 with D8/D15, or MD2 with D8')
    for path in (args.sap, args.native):
        if not 0 < path.stat().st_size <= 8*1024*1024:
            parser.error('input size outside 1 byte..8 MiB')
    sap, native = args.sap.read_bytes(), args.native.read_bytes()
    try:
        bank, details = recover(sap, native)
    except ValueError as exc:
        parser.error(str(exc))
    args.output.mkdir(parents=True, exist_ok=False)
    module_path = args.output/('recovered.'+family)
    bank_path = args.output/('recovered.'+args.bank)
    module_path.write_bytes(native)
    bank_path.write_bytes(bank)
    report = {'scope': __doc__, 'source': str(args.sap.resolve()),
              'source_sha256': sha(sap), 'native': str(args.native.resolve()),
              'native_sha256': sha(native), 'bank_variant': args.bank,
              'bank_variant_basis': 'explicit caller selection',
              'bank_sha256': sha(bank), 'bank_size': len(bank), **details,
              'script_sha256': sha(Path(__file__).read_bytes()),
              'playback_accepted': False}
    (args.output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f'EXTRACTED: {details["sample_count"]} intact samples, '
          f'{len(bank)} unchanged bytes; playback not yet accepted')


if __name__ == '__main__':
    main()
