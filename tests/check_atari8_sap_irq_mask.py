#!/usr/bin/env python3
"""Check IRQEN masking, FASTPLAY timing and SoftSynth RAM updates."""
import itertools
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from probe_atari8_sap_gate_corpus import (classify, classify_entry, classify_irq, classify_random, classify_timing,
                                         duration_ms, irq_selection, tasks, video_intervals)
from check_atari8_sap_short_time import fixture, long_irq_fixture, segment


def guest(enable, stereo, clock=None):
    # SEI keeps execution identical across IRQ profiles. Two consecutive
    # LDA/STA pairs take six CPU cycles plus any ANTIC refresh stalls.
    code = bytearray([0x78])
    writes = [(1, 0xaf)]
    if clock is not None:
        writes.extend([(0x1f, clock), (0x1d, 0xaa), (0x1d, 0x55)])
    for reg, value in writes + [(0x1e, enable), (0x1e, 0)]:
        code.extend((0xa9, value, 0x8d, reg, 0xd2))
    if clock is not None:
        # If the guest sees a busy shifter, disable the only active voice.
        code.extend((0xad, 0x1e, 0xd2, 0x29, 8, 0xf0, 5, 0xa9, 0, 0x8d, 1, 0xd2))
    code.extend((0x4c, len(code), 0x20))
    header = b'SAP\r\nTYPE D\r\nINIT 2000\r\n'
    if stereo:
        header += b'STEREO\r\n'
    return header + b'\xff\xff' + struct.pack('<HH', 0x2000, 0x1fff + len(code)) + code


def serial_output(probe, path):
    # Shift the SEROUT write across the T4 setup window, including a write
    # on the pulse. SEI lets us inspect IRQST independently of CPU dispatch.
    for mask, ctl, high, delay in itertools.product((8, 16, 24), (0, 0x20, 0x28),
                                                     (0, 1, 7, 40), range(6)):
        code = bytearray([0x78])
        for reg, value in [(8, ctl), (4, 7), (6, high), (9, 0), (15, 0x23),
                           (14, mask), (13, 0x31)]:
            if reg == 13:
                code.extend([0xea] * delay)
            code.extend((0xa9, value, 0x8d, reg, 0xd2))
        # Also collide a second write with the load, or queue it just
        # afterwards. The latter must keep the transmitter busy twice as long.
        queued = ctl == 0x20 and high == 0
        if queued:
            code.extend([0xea] * 23 + [0xa9, 0x55, 0x8d, 13, 0xd2])
        code.extend((0x4c, len(code), 0x20))
        path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\n\xff\xff' + segment(0x2000, code))
        result = subprocess.run([probe, path, '1', 'standard', '0'],
                                stdout=subprocess.PIPE, text=True)
        chip = json.loads(result.stdout)
        case = mask, ctl, high, delay, chip
        assert chip['serial_status_delta_clocks'] == chip['cpu_irq_delta_clocks'] == 0, case
        assert chip['first_ref_irq'] == chip['first_cpu_irq'], case
        assert chip['serout_writes'] == 1 + queued and not chip['irq_entries'], case
        if not (ctl == 0x28 and high == 40):
            assert chip['ref_irq_asserted'], case
    assert classify_irq([dict(chip, serial_status_delta_clocks=1)]) == 'serial_diff'


def random_inputs(probe, path):
    # PLAYER fetches through $D20A must not count. Read the primary chip
    # once and secondary twice per service, including a mirror after WSYNC.
    header = b'SAP\r\nTYPE D\r\nSTEREO\r\nINIT 2000\r\nPLAYER 2100\r\n\xff\xff'
    init = segment(0x2000, bytes.fromhex('4c 00 20'))
    for code, counts in [('60', [0, 0]),
                         ('a9 80 8d 18 d2 ad 0a d2 ad 1a d2 8d 0a d4 ad fa d2 60', [4, 8])]:
        path.write_bytes(header + init + segment(0x2100, bytes.fromhex(code)))
        result = subprocess.run([probe, path, '4', 'service-stack', '0'],
                                stdout=subprocess.PIPE, text=True)
        chips = [json.loads(line) for line in result.stdout.splitlines()]
        assert classify(result.returncode, chips) == 'inactive'
        assert [c['random_reads'] for c in chips] == counts
        assert classify_random(chips) == ('match' if any(counts) else 'inactive')
        assert all(c['first_random_bad'] == 0 for c in chips)
    assert classify_random([chips[0], dict(chips[1], random_bad=1)]) == 'diff'
    assert classify_random([{}]) == 'unverified'


def main(probe):
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'irq-mask.sap'
        random_inputs(probe, path)
        serial_output(probe, path)
        for stereo in (False, True):
            for enable, clock in ((0, None), (8, None), (0xfb, None), (8, 3), (8, 0x13)):
                path.write_bytes(guest(enable, stereo, clock))
                result = subprocess.run([probe, path, '1', 'standard', '0'],
                                        stdout=subprocess.PIPE, text=True, check=True)
                chips = [json.loads(line) for line in result.stdout.splitlines()]
                assert len(chips) == 1 + stereo
                assert chips[0]['cpu_irq_delta_clocks'] == 0, chips
                expected = (6 if clock is None else 8) if enable and not stereo else 0
                assert chips[0]['ref_irq_asserted'] == chips[0]['cpu_irq_asserted'] == expected
                assert classify_irq(chips) == ('match' if expected else 'inactive')
                assert classify_entry(chips) == 'inactive'  # SEI masks even an active line
                assert chips[0]['cpu_irq_with_i'] == expected
                assert chips[0]['active'] > 1000, chips
                for index, chip in enumerate(chips):
                    selected = bool(enable) and index == int(stereo)
                    assert chip['irqen_high'] == chip['seroc_enables'] == int(selected)
                    assert chip['bad'] == 0
                    assert chip['serout_writes'] == (2 if selected and clock is not None else 0)
                    assert chip['irq_mask_delta_clocks'] == (6 if clock is None else 8) * selected, chip
                    assert bool(chip['first_irq_mask_delta']) == selected
        # Timer 1 is enabled only by PLAYER call 33. A short scan sees
        # neither the write nor the following IRQ while INIT loops.
        path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\nPLAYER 2100\r\nFASTPLAY 78\r\n\xff\xff'
                         + segment(0x2000, bytes.fromhex('4c 00 20'))
                         + segment(0x2100, bytes.fromhex('e6 80 a5 80 c9 21 d0 0d a9 04 8d 00 d2 '
                                                        '8d 09 d2 a9 01 8d 0e d2 60'))
                         + segment(0x2200, bytes.fromhex('a9 00 8d 0e d2 40'))
                         + segment(0xfffe, b'\x00\x22'))
        row = next(tasks(Path(work), True, 'D'))
        assert video_intervals(row, 8) == 32
        assert video_intervals(dict(row, clock=1789773), 8) == 27
        assert video_intervals(dict(row, fastplay=160), 500) == 975
        assert video_intervals(dict(row, fastplay=624), 1) == 1
        for periods in (video_intervals(row, 8), 33):
            result = subprocess.run([probe, path, str(periods), 'service-stack', '0'],
                                    stdout=subprocess.PIPE, text=True)
            late = json.loads(result.stdout)
            assert late['timer_enables'] == late['irq_entries'] == periods - 32
            assert not late['first_pcm_frame'] and not late['last_pcm_frame']
        assert late['first_timer_enable'] == 284603
        assert late['first_ref_irq'] == late['first_cpu_irq'] == 284729
        assert late['first_irq_entry'] == 284730
        # TXS with X=0 forces IRQ pushes through $0100, $01ff, $01fe.
        # The IRQEN write takes effect on the last STA cycle. NOP must
        # complete before entry, then the handler clears IRQEN and returns.
        path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\n\xff\xff'
                         + segment(0x2000, bytes.fromhex('a2 00 9a 58 a9 08 8d 0e d2 ea 4c 0a 20'))
                         + segment(0xfffe, b'\x00\x22')
                         + segment(0x2200, bytes.fromhex('a9 00 8d 0e d2 40')))
        result = subprocess.run([probe, path, '1', 'standard', '0'],
                                stdout=subprocess.PIPE, text=True)
        wrapped = [json.loads(result.stdout)]
        assert classify_irq(wrapped) == classify_entry(wrapped) == 'match'
        assert wrapped[0]['irq_entries'] == 1 and wrapped[0]['first_irq_entry'] == 14
        assert 0 < wrapped[0]['cpu_irq_with_i'] < wrapped[0]['cpu_irq_asserted']
        assert classify_entry([dict(wrapped[0], irq_entry_bad=1)]) == 'diff'
        assert classify_entry([{}]) == 'unverified'
        # Include reference-only IRQ activity even if a later retry is quiet.
        row = next(tasks(Path(work), True, 'D'))
        previous = Path(work) / 'previous.jsonl'
        previous.write_text(json.dumps(dict(row, attempts=[
            dict(chips=[dict(ref_irq_asserted=1, cpu_irq_asserted=0)]), dict(chips=chips)])))
        assert list(irq_selection([row, dict(row, song=1)], previous)) == [row]
        try:
            list(irq_selection([dict(row, sha256='changed')], previous))
        except ValueError as exc:
            assert 'changed SAP input' in str(exc)
        else:
            raise AssertionError('stale IRQ report accepted')
        # CONSOL alone must produce PCM without changing either verdict.
        code = bytes.fromhex('78 a9 08 8d 1f d0 a9 00 8d 1f d0 4c 01 20')
        path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\n\xff\xff'
                         + struct.pack('<HH', 0x2000, 0x1fff + len(code)) + code)
        result = subprocess.run([probe, path, '1', 'standard', '0'],
                                stdout=subprocess.PIPE, text=True)
        speaker = [json.loads(result.stdout)]
        assert classify(result.returncode, speaker) == classify_irq(speaker) == 'inactive'
        assert speaker[0]['consol_edges'] > 1000
        assert 0 < speaker[0]['pcm_nonzero'] <= speaker[0]['pcm_frames']
        # Observe the same overlong block used by the native/SDK PCM test.
        path.write_bytes(long_irq_fixture())
        result = subprocess.run([probe, path, '1', 'standard', '0'],
                                stdout=subprocess.PIPE, text=True)
        slow = [json.loads(result.stdout)]
        assert classify(result.returncode, slow) == 'volume_only'
        assert classify_irq(slow) == 'match'
        assert classify_entry(slow) == 'match' and slow[0]['irq_entries'] == 1
        assert slow[0]['first_irq_entry'] == 6135567
        assert slow[0]['ref_irq_asserted'] == 14
        assert slow[0]['checks'] - slow[0]['origin'] == 9352595
        assert slow[0]['missed'] == slow[0]['late'] == 1
        assert slow[0]['max_late'] == 3082595
        # The first call spans two deadlines. A two-period window must
        # stop here instead of running a second call.
        bounded = subprocess.run([probe, path, 'grid:2', 'standard', '0'],
                                 stdout=subprocess.PIPE, text=True)
        assert json.loads(bounded.stdout) == slow[0]
        header = dict(fastplay=27500, clock=1773447)
        assert classify_timing(dict(header, grid_periods_requested=2), 1, slow) == 'match'
        assert classify_timing(dict(header, grid_periods_requested=3), 1, slow) == 'diff'
        assert classify_timing(header, 1, slow) == 'match'
        assert classify_timing(dict(header, clock=1789773), 1, slow) == 'diff'
        assert classify_timing(dict(header, fastplay=27501), 1, slow) == 'diff'
        assert classify_timing(header, 2, slow) == 'diff'
        assert classify_timing(header, 1, [dict(slow[0], grid_bad=1)]) == 'diff'
        # The clock completes a whole interval even when TIME clips PCM.
        assert duration_ms(b'04:41') == 281000
        assert duration_ms(b'00:55.76 LOOP') == 55760
        assert duration_ms(b'60.5') == 60500
        assert duration_ms(b'01:60') is None
        path.write_bytes(fixture('B', 1).replace(
            b'TIME ', b'SONGS 4\r\nTIME 0\r\nTIME ?\r\nTIME 99\r\nTIME '))
        selected = list(tasks(Path(work), True, declared_max_ms=1))
        assert [(row['song'], row['duration_ms']) for row in selected] == [(3, 1)]
        path.write_bytes(fixture('B', 1))
        result = subprocess.run([probe, path, 'declared', 'standard', '0'],
                                stdout=subprocess.PIPE, text=True)
        short = [json.loads(line) for line in result.stdout.splitlines()]
        header = dict(fastplay=312, clock=1773447, duration_ms=1)
        assert classify_timing(header, 1, short) == 'match'
        assert short[0]['declared_eof'] and short[0]['intervals'] == 1
        assert short[0]['pcm_frames'] == 48 < short[0]['generated_frames']
        assert classify_timing(dict(header, duration_ms=2), 1, short) == 'diff'
        # First tick overflows $B07B, next tick follows 256 periods later.
        path.write_bytes(fixture('S', 2000, continuous=True).replace(
            b'INIT 2000', b'INIT 2000\r\nPLAYER 2100')
            + segment(0x45, b'\x01') + segment(0xb07b, b'\xff')
            + segment(0x2100, b'\x02'))  # JAM if PLAYER is erroneously called
        header = dict(type='S', fastplay=78, clock=1773447)
        for periods, ticks in ((1, 1), (256, 1), (257, 2)):
            result = subprocess.run([probe, path, str(periods), 'standard', '0'],
                                    stdout=subprocess.PIPE, text=True)
            soft = [json.loads(line) for line in result.stdout.splitlines()]
            assert classify_timing(header, periods, soft) == 'match'
            assert soft[0]['softsynth_increments'] == ticks
        soft[0]['softsynth_bad'] = 1
        assert classify_timing(header, periods, soft) == 'diff'
        del soft[0]['softsynth_checks']
        assert classify_timing(header, periods, soft) == 'unverified'
        for data in (fixture('B', 0), guest(8, False)):
            path.write_bytes(data)
            result = subprocess.run([probe, path, 'declared', 'standard', '0'],
                                    stdout=subprocess.PIPE, text=True)
            assert result.returncode == 2 and not result.stdout
    # A quiet primary cannot hide a secondary timer status discrepancy.
    assert classify_irq([{}]) == 'unverified'
    chips[1]['timer_status_delta_clocks'] = 1
    assert classify_irq(chips) == 'timer_diff'
    chips[0]['cpu_irq_delta_clocks'] = 1
    assert classify_irq(chips) == 'timer_and_cpu_diff'
    chips[1]['timer_status_delta_clocks'] = 0
    assert classify_irq(chips) == 'cpu_diff'
    print('PASS: 216 SAP D transmitter cases, IRQEN masking, FASTPLAY timing and SAP S SoftSynth counters')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve(strict=True))
