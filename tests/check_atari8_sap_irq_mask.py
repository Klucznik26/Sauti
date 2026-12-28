#!/usr/bin/env python3
"""Check IRQEN masking, FASTPLAY timing and SoftSynth RAM updates."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from probe_atari8_sap_gate_corpus import (classify, classify_entry, classify_irq, classify_timing,
                                         duration_ms, irq_selection, tasks)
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


def main(probe):
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'irq-mask.sap'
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
        header = dict(fastplay=27500, clock=1773447)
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
    print('PASS: SAP D IRQEN masking, FASTPLAY timing and SAP S SoftSynth counters')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve(strict=True))
