#!/usr/bin/env python3
"""Check unreachable notes after another channel's END in RMT discovery.

Generated inputs only. Optional ASAP runs the original player at explicitly
selected entries, rather than trusting its metadata inference. No external
driver bytes are bundled. The accepted scope is PAL v1, engine speed one,
logical registers; this is not physical write timing or analog PCM acceptance.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from probe_atari8_rmt_extended_subsongs import player_sap
from probe_atari8_rmt_silent_channels import fixture as instrument_fixture
from probe_atari8_rmt_silent_channels import single_template


def fixture(channels, end_channel, note_channel, end_row, note_row):
    m = bytearray(26)
    m[:8] = (b'RMT8' if channels == 8 else b'RMT4') + bytes((4, 1, 1, 1))
    for offset, address in ((8, 0x4010), (10, 0x4012), (12, 0x4016)):
        struct.pack_into('<H', m, offset, address)
    struct.pack_into('<H', m, 16, 0x401a)
    m.extend(instrument_fixture(channels, 0, 0)[6+0x18:6+0x2b])
    pause = lambda rows: bytes((62, rows)) if rows else b''
    tracks = (pause(end_row)+b'\xff', pause(note_row)+bytes((192, 3, 62, 4)),
              bytes((62, 4)), bytes((199, 3, 62, 4)))
    for index, track in enumerate(tracks):
        address = 0x4000+len(m)
        m[0x12+index] = address & 255
        m[0x16+index] = address >> 8
        m.extend(track)
    sequence = 0x4000+len(m)
    struct.pack_into('<H', m, 14, sequence)
    for line in range(5):
        entry = bytearray([255]*channels)
        if line == 0:
            entry[end_channel] = 0
            entry[note_channel] = 1
        elif line == 1:
            # Produce real rows even when the previous pattern ends at row
            # zero. The skipped note channel is empty and never reaches its
            # old bytes before a fresh pattern zero reloads the cursor.
            entry[end_channel] = 2
        elif line == 3:
            entry[0] = 3
        else:
            target = 0 if line == 2 else 3
            entry[:4] = bytes((254, target))+struct.pack('<H', sequence+target*channels)
        m.extend(entry if line != 4 else entry[:4])
    return b'\xff\xff'+struct.pack('<HH', 0x4000, 0x3fff+len(m))+m


def audible(rows, channels):
    indices = (1, 3, 5, 7) + ((10, 12, 14, 16) if channels == 8 else ())
    return any(row[i] & 15 for row in rows for i in indices)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('list_subsongs', type=Path)
    parser.add_argument('dump', type=Path)
    parser.add_argument('--host', type=Path, help='existing public SDK recovery/seek/reset probe')
    parser.add_argument('--asapscan', type=Path)
    parser.add_argument('--output', type=Path, help='new evidence directory; default is temporary')
    args = parser.parse_args()
    scratch = None if args.output else tempfile.TemporaryDirectory(prefix='rmt-early-end-')
    out = args.output.resolve() if args.output else Path(scratch.name)
    if args.output:
        out.mkdir(parents=True, exist_ok=False)
    inputs = [args.list_subsongs.resolve(), args.dump.resolve(), Path(__file__).resolve(),
              Path(__file__).with_name('probe_atari8_rmt_extended_subsongs.py').resolve(),
              Path(__file__).with_name('probe_atari8_rmt_silent_channels.py').resolve()]
    if args.asapscan:
        inputs += [args.asapscan.resolve(), args.asapscan.resolve().with_name('asapconv')]
    if args.host:
        inputs.append(args.host.resolve())
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    pins = {str(p): sha(p) for p in inputs}
    receipts = []

    def run(command, stem):
        result = subprocess.run(list(map(str, command)), capture_output=True, text=True,
                                env={**os.environ, 'ASAN_OPTIONS': os.environ.get('ASAN_OPTIONS', 'detect_leaks=0')})
        (out/(stem+'.stdout')).write_text(result.stdout)
        (out/(stem+'.stderr')).write_text(result.stderr)
        receipts.append({'command': list(map(str, command)), 'exit_code': result.returncode, 'stem': stem})
        (out/'commands.json').write_text(json.dumps(receipts, indent=2)+'\n')
        if result.returncode:
            raise RuntimeError(f'{stem}: command failed with {result.returncode}')
        return result.stdout

    def native(path, line, stem):
        text = run([args.dump.resolve(), path, 64, '--logical',
                    *(['--auto-start'] if line is None else ['--start-line', line])], stem)
        rows = [[int(v, 16) for v in row.split()[1:]] for row in text.splitlines()]
        if len(rows) != 64:
            raise RuntimeError(f'{stem}: incomplete native registers')
        return rows

    def reference(path, stem):
        # asapscan's fixed 15-minute window is cut by closing its stdout
        # after 64 rows. Keep its actual SIGPIPE/normal terminal result.
        command = [str(args.asapscan.resolve()), '-d', str(path)]
        with (out/(stem+'.stderr')).open('w+') as error:
            proc = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=error, text=True)
            lines = [proc.stdout.readline() for _ in range(64)]
            proc.stdout.close()
            code = proc.wait()
            error.seek(0)
            diagnostic = error.read()
        (out/(stem+'.stdout')).write_text(''.join(lines))
        receipts.append({'command': command, 'exit_code': code, 'stem': stem,
                         'bounded_stdout_closed_after_rows': 64})
        (out/'commands.json').write_text(json.dumps(receipts, indent=2)+'\n')
        if code not in (0, -13) or diagnostic:
            raise RuntimeError(f'{stem}: reference failed: {code}, {diagnostic}')
        rows = []
        for line in lines:
            match = re.fullmatch(r'\s*[0-9.]+:\s*(.*?)\s*\n', line)
            if not match:
                raise RuntimeError(f'{stem}: incomplete reference register trace')
            rows.append([int(v, 16) for v in match[1].replace('|', ' ').split()])
        return rows

    cases = silent = compared = 0
    for channels in (4, 8):
        template = None
        if args.asapscan:
            path = out/f'template-{channels}.rmt'
            path.write_bytes(single_template(channels))
            sap = out/f'template-{channels}.sap'
            run([args.asapscan.resolve().with_name('asapconv'), '-o', sap, path], f'template-{channels}')
            template = sap.read_bytes()
        for end_channel in range(channels):
            for note_channel in range(end_channel+1, channels):
                # The note is blocked on the same row, blocked on a later
                # row, or actually decoded before END (positive control).
                for end_row, note_row in ((0, 0), (1, 1), (3, 3), (0, 1), (1, 3), (1, 0), (3, 1)):
                    blocked = note_row >= end_row
                    stem = f'{channels}-{end_channel}-{note_channel}-{end_row}-{note_row}'
                    path = out/(stem+'.rmt')
                    path.write_bytes(fixture(channels, end_channel, note_channel, end_row, note_row))
                    listing = run([args.list_subsongs.resolve(), path], stem+'-list').split()
                    expected = ['1', '3'] if blocked else ['2', '0', '3']
                    if listing != expected:
                        raise RuntimeError(f'{stem}: discovery {listing}, expected {expected}')
                    if args.host:
                        run([args.host.resolve(), '--prefix', path,
                             *(['3'] if blocked else ['0', '3'])], stem+'-sdk')
                    zero = native(path, 0, stem+'-zero')
                    selected = native(path, None, stem+'-auto')
                    explicit = native(path, 3 if blocked else 0, stem+'-selected')
                    if audible(zero, channels) == blocked or not audible(selected, channels) or selected != explicit:
                        raise RuntimeError(f'{stem}: incorrect silence or default entry')
                    for line, actual in ((0, zero), (3, explicit)) if blocked else ((0, zero),):
                        if template:
                            sap = out/(stem+f'-entry{line}.sap')
                            sap.write_bytes(player_sap(template, path.read_bytes(), line))
                            if actual != reference(sap, stem+f'-reference{line}'):
                                raise RuntimeError(f'{stem}: original player differs at entry {line}')
                            compared += 64
                    cases += 1
                    silent += blocked
    if any(sha(Path(p)) != value for p, value in pins.items()):
        raise RuntimeError('input changed during test')
    report = {'scope': 'PAL v1 mono/stereo logical registers, four-row patterns; no analog PCM acceptance',
              'cases': cases, 'silent_entries_omitted': silent,
              'audible_controls_retained': cases-silent, 'independent_register_rows': compared,
              'public_sdk_cases': cases if args.host else 0,
              'input_sha256': pins,
              'artifacts_sha256': {p.name: sha(p) for p in out.iterdir() if p.is_file()}}
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f'PASS: RMT early END: {cases} cases, {silent} silent entries omitted, '
          f'{cases-silent} audible controls retained, {compared} original-player rows')
    if scratch:
        scratch.cleanup()


if __name__ == '__main__':
    main()
