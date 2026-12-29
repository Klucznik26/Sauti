#!/usr/bin/env python3
"""Check exact TIME boundaries in native SAP streams and public SDK playback."""
import argparse
import io
import wave
from concurrent.futures import ThreadPoolExecutor
import re
from pathlib import Path
import struct
import subprocess
import tempfile


def segment(address, code):
    return struct.pack('<HH', address, address + len(code) - 1) + code


def fixture(kind, ms, continuous=False, main_loop=False, slow=False):
    # A nonempty service changes AUDC1 each call. C has two INIT calls
    # at base+3, while D keeps executing an idle loop between services.
    player = bytes.fromhex('e6 80 a5 80 29 0f 09 10 8d 01 d2 60')
    if slow:
        # Five nested 256 x 256 countdowns consume four FASTPLAY 4800 periods.
        player = bytes.fromhex('a9 05 85 82 a2 00 a0 00 88 d0 fd ca d0 f8 c6 82 d0 f2') + player
    if main_loop:
        player = player[:-1] + bytes.fromhex('4c 0b 21')
    if continuous:
        # S advances the SoftSynth counter at $45, D runs its own INC.
        # Neither path calls a PLAYER subroutine.
        addresses = 'INIT 2000'
        update = b'' if kind == 'S' else bytes.fromhex('e6 45')
        body = segment(0x2000, update + bytes.fromhex('a5 45 29 0f 09 10 8d 01 d2 4c 00 20'))
    elif kind == 'C':
        addresses = 'MUSIC 2000\r\nPLAYER 2000'
        body = segment(0x2000, bytes.fromhex('00 00 00 60 00 00') + player)
    else:
        addresses = 'INIT 2000\r\nPLAYER 2100'
        init = bytes.fromhex('4c 00 20') if kind == 'D' else b'\x60'
        body = segment(0x2000, init) + segment(0x2100, player)
    header = (f'SAP\r\nTYPE {kind}\r\n{addresses}\r\nSTEREO\r\n'
              f'TIME 00:{ms // 1000:02d}.{ms % 1000:03d}\r\n')
    return header.encode() + b'\xff\xff' + body


def long_irq_fixture():
    # PLAYER takes just over one period, then starts joined slow timer 4
    # before RTS. The IRQ arrives while parked and runs across the next
    # deadline. Both countdowns fit their independent two-second budgets.
    delay = bytes.fromhex('a9 09 85 82 a2 00 a0 00 88 d0 fd ca d0 f8 c6 82 d0 f2')
    player = bytes.fromhex('78 a9 1f 8d 01 d2') + delay + bytes.fromhex('a9 09 8d 08 d2 a9 00 8d 04 d2 a9 64 8d 06 d2 8d 09 d2 a9 04 8d 0e d2 58 60')
    handler = bytes.fromhex('a9 00 8d 0e d2 a9 12 8d 01 d2') + delay + bytes.fromhex('e6 83 40')
    head = b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nFASTPLAY 27500\r\nTIME 00:05.400\r\n\xff\xff'
    return head + segment(0x2000, b'\x60') + segment(0x2100, player) + segment(0x2200, handler) + segment(0xfffe, b'\x00\x22')


def short_songs(root):
    """Select explicit minute:second TIME tags up to ten seconds, including zero."""
    for path in sorted(root.rglob('*')):
        if path.suffix.lower() != '.sap' or not path.is_file():
            continue
        header = path.read_bytes().split(b'\xff\xff', 1)[0].splitlines()
        kind = next((line[5:] for line in header if line.startswith(b'TYPE ')), None)
        if kind not in (b'B', b'C', b'D', b'S'):
            continue
        for song, line in enumerate(x for x in header if x.startswith(b'TIME ')):
            match = re.fullmatch(rb'TIME 0+:([0-9]{2})(?:\.([0-9]{1,3}))?(?: LOOP)?', line)
            if match:
                ms = int(match[1]) * 1000 + int((match[2] or b'').ljust(3, b'0'))
                if ms <= 10000:
                    yield path, song, ms, kind == b'D' and any(x.startswith(b'PLAYER ') for x in header)


def corpus(args):
    tool = (args.sdk if args.public else args.native).resolve(strict=True)
    cases = list(short_songs(args.archive))
    if not cases:
        raise ValueError('no short SAP B/C/D/S songs')

    def check(case):
        path, song, ms, service = case
        options = (['--default', '--physical-stimer'] if args.public else []) if service else ['--standard']
        cmd = [tool, path, str(song), '44100', '--declared-time', *options]
        text = subprocess.check_output(cmd, text=True)
        frames = 44100 * ms // 1000
        if (f'song={song} rate=44100, {frames} exact PCM frames,' not in text
                or f'duration_ms={ms} declared_eof=1' not in text
                or (not ms and ' 0 PLAYER calls,' not in text)):
            raise ValueError(f'{path} song {song}: {text}')
        if args.asapconv and ms:
            # Let ASAP read the file's TIME. Do not pass an explicit duration.
            data = subprocess.check_output([args.asapconv.resolve(), '-s', str(song), '-R',
                                            '44100', '-o', '-.wav', path], timeout=30)
            with wave.open(io.BytesIO(data)) as wav:
                if (wav.getframerate() != 44100 or wav.getnframes() != frames
                        or wav.getsampwidth() != 2
                        or len(wav.readframes(frames)) != frames * wav.getnchannels() * 2):
                    raise ValueError(f'ASAP length mismatch: {path} song {song}')
        return frames

    with ThreadPoolExecutor(args.jobs) as pool:
        total = sum(pool.map(check, cases))
    print(f'PASS: {len(cases)} complete short SAP B/C/D/S songs, {total} frames at 44100 Hz')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('native', type=Path)
    parser.add_argument('sdk', type=Path)
    parser.add_argument('--checkpoint', action='store_true', help='include ten-second boundaries')
    parser.add_argument('--archive', type=Path, help='also compare complete short SAP B/C/D/S streams at 44100 Hz')
    parser.add_argument('--asapconv', type=Path, help='check nonzero archive durations against ASAP')
    parser.add_argument('--public', action='store_true', help='use the SDK probe for the archive')
    parser.add_argument('--jobs', type=int, default=2)
    args = parser.parse_args()
    if not 1 <= args.jobs <= 32 or ((args.public or args.asapconv) and not args.archive):
        parser.error('expected 1..32 jobs and --archive with --public or --asapconv')
    cases = [('B', ['--standard']), ('B', ['--frame-restart']), ('C', ['--standard']), ('D', []),
             ('D', ['--standard']), ('S', ['--standard'])]
    # At 8 kHz, 4 and 5 ms straddle the original 37-frame test window.
    lengths = [(0, 48000), (1, 8000), (4, 8000), (4, 9250), (5, 8000), (37, 44100)]
    count = 0
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'short.sap'
        for kind, mode in cases:
            for ms, rate in lengths + ([(10000, 8000), (10005, 8000)] if args.checkpoint else []):
                continuous = kind in ('D', 'S') and mode == ['--standard']
                path.write_bytes(fixture(kind, ms, continuous))
                for probe in (args.native, args.sdk):
                    cmd = [probe.resolve(), path, '0', str(rate), '--declared-time', *mode]
                    text = subprocess.check_output(cmd, text=True)
                    expected = f'song=0 rate={rate}, {rate * ms // 1000} exact PCM frames, '
                    if (expected not in text or f'duration_ms={ms} declared_eof=1' not in text
                            or ((not ms or continuous) and ' 0 PLAYER calls,' not in text)
                            or (ms == 10005 and probe == args.native and 'checkpoint=80000;' not in text)):
                        raise ValueError(f'unexpected TIME result for {kind} {ms} ms: {text}')
                    count += 1
        # Exercise the public default without passing sap.scheduler.
        # The second PLAYER increments AUDC1 on each entry and never
        # returns. Its first call must select restart before PCM delivery.
        for restart in (False, True):
            path.write_bytes(fixture('B', 120, main_loop=restart))
            model = 'frame-restart' if restart else 'standard'
            mode = '--default-restart' if restart else '--default-standard'
            text = subprocess.check_output(
                [args.sdk.resolve(), path, '0', '44100', '--declared-time', mode],
                text=True)
            if (f'public {model}: song=0 rate=44100, 5292 exact PCM frames' not in text
                    or 'selection=default' not in text):
                raise ValueError(f'unexpected default SAP B selection: {text}')
            count += 1
            text = subprocess.check_output(
                [args.sdk.resolve(), path, '0', '44100', '--prefix', mode], text=True)
            if f'public {model} prefix=4410 seek/reset' not in text:
                raise ValueError(f'unexpected bounded SAP B comparison: {text}')
            count += 1
        if args.checkpoint:
            # At maximum FASTPLAY the fifth interval has 102062 unread
            # frames at 10 s. The drained fourth interval is the fallback.
            # A shorter TIME lets the exact snapshot replace the fallback.
            for ms, replay in ((13000, 302351), (10100, 0)):
                path.write_bytes(fixture('B', ms).replace(b'STEREO', b'FASTPLAY 32767'))
                text = subprocess.check_output(
                    [args.native.resolve(), path, '0', '192000', '--declared-time', '--standard'],
                    text=True)
                if (f'checkpoint replay={replay} frames' not in text
                        or f'{ms * 192} exact PCM frames' not in text):
                    raise ValueError(f'long FASTPLAY checkpoint failed: {text}')
                count += 1
            # One nominal period fits the cache, but a delayed PLAYER
            # crosses the checkpoint with more than 65536 frames left.
            path.write_bytes(fixture('B', 12000, slow=True).replace(b'STEREO', b'FASTPLAY 4800'))
            for binary, mode in ((args.native, '--standard'), (args.sdk, '--default-standard')):
                text = subprocess.check_output(
                    [binary.resolve(), path, '0', '192000', '--declared-time', mode], text=True)
                if ('2304000 exact PCM frames, 10 PLAYER calls, 30 missed deadlines' not in text
                        or (binary == args.native and 'checkpoint replay=24259 frames' not in text)):
                    raise ValueError(f'overlong PLAYER checkpoint failed: {text}')
                count += 1
            path.write_bytes(long_irq_fixture())
            for binary, mode in ((args.native, '--standard'), (args.sdk, '--default-standard')):
                text = subprocess.check_output(
                    [binary.resolve(), path, '0', '192000', '--declared-time', mode],
                    text=True)
                if ('1036800 exact PCM frames, 2 PLAYER calls, 3 missed deadlines' not in text
                        or (binary == args.native and 'largest PCM block=1012546 frames' not in text)):
                    raise ValueError(f'long PLAYER and idle IRQ failed: {text}')
                count += 1
            # At 44.1 kHz both snapshots have more than the maximum
            # unread tail left. Force two consecutive backwards restores.
            path.write_bytes(fixture('B', 22000))
            for mode in ('--standard', '--frame-restart'):
                text = subprocess.check_output(
                    [args.native.resolve(), path, '0', '44100', '--declared-time', mode],
                    text=True)
                if 'reverse checkpoints=2 beyond maximum cached tail=2' not in text:
                    raise ValueError(f'missing reverse checkpoint coverage {mode}: {text}')
                count += 1
    print(f'PASS: {count} SAP B/C/D/S native and SDK TIME/seek/EOF cases')
    if args.archive:
        corpus(args)


if __name__ == '__main__':
    main()
