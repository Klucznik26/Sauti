#!/usr/bin/env python3
"""Exercise the optional external-C012294 SAP IRQ probe with own tiny guests.

The optional second probe must flip only its first CPU IRQ comparison; it
checks that a discrepancy is retained even without any reference IRQ edge.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('--b-reset', action='store_true', help='also check GNU ld SAP B observers')
    parser.add_argument('--cpu-negative-probe', type=Path)
    parser.add_argument('--report-jsonl', type=Path, help='new per-invocation evidence file')
    args = parser.parse_args()
    probe = args.probe.resolve(strict=True)
    count = 0
    report = args.report_jsonl.open('x') if args.report_jsonl else None
    with tempfile.TemporaryDirectory(prefix='sauti-irq-observer-') as name:
        out = Path(name)

        def guest(label, code, kind='D', extra_header=''):
            code = bytes(code)
            if kind == 'D':
                address = 0x2000 + len(code)
                code += bytes((0x4c, address & 255, address >> 8))
            header = f'SAP\r\nTYPE {kind}\r\nINIT 2000\r\n' + extra_header
            if kind == 'B':
                header += 'PLAYER 2000\r\n'
            p = out / (label + '.sap')
            p.write_bytes(header.encode()+b'\xff\xff'+struct.pack('<HH', 0x2000, 0x2000+len(code)-1)+code)
            return p

        active_code = ([0x78, 0xa9, 0, 0x8d, 14, 0xd2, 0x8d, 15, 0xd2]
                       + [0xea]*40 + [0xa9, 0x40, 0x8d, 8, 0xd2, 0xa9, 31, 0x8d, 0, 0xd2,
                          0xa9, 0xaf, 0x8d, 1, 0xd2, 0xa9, 3, 0x8d, 15, 0xd2,
                          0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 1, 0x8d, 14, 0xd2])
        active = guest('active', active_code)
        inactive_code = ( [0x78, 0xa9, 0, 0x8d, 14, 0xd2, 0xa9, 0x28, 0x8d, 8, 0xd2,
                         0xa9, 255, 0x8d, 4, 0xd2, 0x8d, 6, 0xd2, 0xa9, 3, 0x8d, 15, 0xd2,
                         0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 4, 0x8d, 14, 0xd2])
        inactive = guest('inactive', inactive_code)
        os_baseline = guest('os-baseline', [0x78, 0xa9, 0, 0x8d, 14, 0xd2,
                            0x8d, 8, 0xd2, 0xa9, 7, 0x8d, 0, 0xd2,
                            0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 1, 0x8d, 14, 0xd2])
        def second_chip(code, mirror=0):
            code = list(code)
            # Relocate only STA absolute operands, never constants/opcodes.
            for i in range(len(code)-2):
                if code[i] == 0x8d and code[i+2] == 0xd2:
                    code[i+1] += 0x10 + mirror
            return code

        stereo_base = guest('stereo-base', active_code, extra_header='STEREO\r\n')
        stereo_second = guest('stereo-second', second_chip(active_code), extra_header='STEREO\r\n')
        stereo_mirror = guest('stereo-mirror', second_chip(active_code, 0x40), extra_header='STEREO\r\n')
        mono_mirror = guest('mono-mirror', second_chip(active_code))
        stereo_both = guest('stereo-both', active_code + second_chip(active_code), extra_header='STEREO\r\n')
        # Song 0 configures base only; song 1 falls through to second chip.
        both_songs = guest('songs', [0xaa] + active_code + [0x8a, 0xf0, len(active_code)]
                           + second_chip(active_code), extra_header='STEREO\r\nSONGS 2\r\nDEFSONG 1\r\n')
        partial = guest('partial', active_code + second_chip(inactive_code), extra_header='STEREO\r\n')
        stereo_external = guest('stereo-external', [0x78, 0xa9, 0x80, 0x8d, 30, 0xd2], extra_header='STEREO\r\n')
        silent = guest('silent', [0x78])
        other_type = guest('other-type', [0x60], 'B')
        external_irq = guest('external-irq', [0x78, 0xa9, 0x80, 0x8d, 14, 0xd2])

        def run(binary, command, expected):
            nonlocal count
            result = subprocess.run([str(binary), *map(str, command)], capture_output=True, text=True, timeout=30)
            # Persist the actual verdict before assertions, including known
            # inherited SKCTL, inactive windows and failing controls.
            if report:
                report.write(json.dumps({'arguments': list(map(str, command)),
                    'expected_exit': expected, 'exit': result.returncode,
                    'stdout': result.stdout, 'stderr': result.stderr})+'\n')
                report.flush()
            assert result.returncode in ((expected,) if isinstance(expected, int) else expected), (command, result.returncode, result.stdout, result.stderr)
            assert 'runtime error:' not in result.stderr and 'AddressSanitizer' not in result.stderr, result.stderr
            count += 1
            return result

        r = run(probe, [active, 1, 'physical'], 0)
        row = json.loads(r.stdout)
        assert row['reference_irq_observed'] and row['native_irq_observed']
        assert row['status_bad'] == row['pad_bad'] == row['cpu_bad'] == 0 and row['checks'] > 0
        r = run(probe, [inactive, 1, 'physical'], 2)
        row = json.loads(r.stdout)
        assert not row['reference_irq_observed'] and not row['native_irq_observed']
        assert row['checks'] > 0 and row['enabled_timer_mask'] == 4
        assert row['status_bad'] == row['pad_bad'] == row['cpu_bad'] == 0
        # This guest inherits OS SKCTL=3. Raw power-on SKCTL=0 would stop
        # the reference's slow clock and hide a real reference IRQ forever.
        r = run(probe, [os_baseline, 1, 'physical'], 0)
        row = json.loads(r.stdout)
        assert row['reference_irq_observed'] and row['native_irq_observed']
        for path, masks in ((stereo_base, [1, 0]), (stereo_second, [0, 1]),
                            (stereo_mirror, [0, 1]), (stereo_both, [1, 1]),
                            (mono_mirror, [1])):
            row = json.loads(run(probe, [path, 1, 'physical'], 0).stdout)
            assert [c['enabled_timer_mask'] for c in row['chips']] == masks
            assert row['cpu_bad'] == row['status_bad'] == row['pad_bad'] == 0
            assert row['cpu_irq_source_chip'] == 0 and row['cpu_checks'] > 0
            for chip, mask in zip(row['chips'], masks):
                assert bool(chip['first_reference_irq_boundary']) == bool(mask)
                assert bool(chip['first_native_irq_boundary']) == bool(mask)
                assert (chip['writes'] > 0) == bool(mask)
        row = json.loads(run(probe, [partial, 1, 'physical'], 2).stdout)
        assert row['reference_irq_observed'] and row['native_irq_observed']
        assert row['chips'][0]['first_reference_irq_boundary'] > 0
        assert row['chips'][1]['enabled_timer_mask'] == 4
        assert row['chips'][1]['first_reference_irq_boundary'] == 0
        assert row['cpu_bad'] == row['status_bad'] == row['pad_bad'] == 0
        for selected, masks in ((None, [1, 0]), (0, [1, 0]), (1, [1, 1]), (-1, [1, 1])):
            command = [both_songs, 1, 'physical']
            if selected is not None:
                command.append(selected)
            row = json.loads(run(probe, command, 0).stdout)
            assert row['song'] == (1 if selected == -1 else selected or 0)
            assert [c['enabled_timer_mask'] for c in row['chips']] == masks
        for command in ([], [active, 0, 'physical'], [active, -1, 'physical'],
                        [active, 100001, 'physical'], [active, 'x', 'physical'],
                        [active, 1, 'unknown'], [silent, 1, 'physical'],
                        [other_type, 1, 'physical'], [external_irq, 1, 'physical'],
                        [stereo_external, 1, 'physical'], [both_songs, 1, 'physical', 2],
                        [both_songs, 1, 'physical', -2], [both_songs, 1, 'physical', 'x'],
                        [both_songs, 1, 'physical', '+1'], [active, 1, 'physical', 1],
                        [active, 1, 'physical', ''], [active, 1, 'physical', 0, 0]):
            assert not run(probe, command, 2).stdout
        # These D guests have no PLAYER, so their scheduler is identical.
        # The normal API must select the physical timer itself, without the
        # observer forcing model flags. Inactive/missing-edge refusals stay
        # meaningful rather than being turned into passes.
        for path, selected in ((active, None), (inactive, None),
                               (os_baseline, None), (stereo_base, None),
                               (stereo_second, None), (stereo_mirror, None),
                               (mono_mirror, None), (stereo_both, None),
                               (partial, None), (both_songs, 0),
                               (both_songs, 1), (both_songs, -1)):
            suffix = [] if selected is None else [selected]
            verdicts = 0 if path == os_baseline else (0, 2)
            physical = run(probe, [path, 1, 'physical', *suffix], verdicts)
            normal = run(probe, [path, 1, 'normal-push', *suffix], physical.returncode)
            expected, actual = json.loads(physical.stdout), json.loads(normal.stdout)
            assert actual.pop('profile') == 'normal-push'
            assert expected.pop('profile') == 'physical'
            assert actual == expected and normal.stderr == physical.stderr
        # Timer-only compares isolated timers and the combined CPU line.
        # Strict profiles must continue refusing non-timer sources.
        mixed = guest('mixed', active_code[:-4] + [0xf9, 0x8d, 14, 0xd2])
        for mode in ('physical', 'legacy', 'normal-push'):
            run(probe, [mixed, 1, mode], 2)
        row = json.loads(run(probe, [mixed, 1, 'timer-only'], 0).stdout)
        assert row['masked_irqen_writes'] == 1 and row['enabled_timer_mask'] == 1
        assert row['status_bad'] == row['pad_bad'] == row['cpu_bad'] == 0
        assert row['reference_irq_observed'] and row['native_irq_observed']
        transfer = guest('transfer', active_code + [0x8d, 13, 0xd2])
        run(probe, [transfer, 1, 'timer-only'], 2)
        run(probe, [other_type, 1, 'timer-only'], 2)
        if args.b_reset:
            # INIT alone sets up timer 4. PLAYER is just RTS, so attaching
            # after open would lose all writes. SEI allows the timer to
            # assert while the CPU is parked at the return marker.
            for ntsc in (False, True):
                head = 'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\n'
                if ntsc:
                    head += 'NTSC\r\n'
                code = bytes.fromhex('78 a9 28 8d 08 d2 a9 1b 8d 04 d2 a9 04 8d 0e d2 60')
                path = out / 'b-reset.sap'
                path.write_bytes(head.encode() + b'\xff\xff' + struct.pack('<HH', 0x2000, 0x1fff+len(code))
                                 + code + bytes.fromhex('00 21 00 21 60'))
                for mode in ('b-standard-reset', 'b-restart-reset'):
                    row = json.loads(run(probe, [path, 2, mode], 0).stdout)
                    assert row['clock_checks'] == row['master_cycles'] > 0
                    assert row['cpu_checks'] == row['checks'] > row['clock_checks']
                    assert row['first_stimer'] == 0 and row['writes'] == 3
                    assert row['enabled_timer_mask'] == 4
                    assert row['first_native_irq_boundary'] == row['first_reference_irq_boundary'] > 0
                    assert row['status_bad'] == row['cpu_bad'] == row['pad_bad'] == 0
                    assert row['polls'] > 0
                    assert row['entries'] == row['accepted'] == row['idle_requests'] == 0
                    assert row['poll_bad'] == row['entry_bad'] == row['first_poll_bad'] == 0
                    run(probe, [active, 1, mode], 2)
                    run(probe, [other_type, 1, mode], 2)
                # Same timing source, serviced either while PLAYER is
                # executing a countdown or while parked after RTS.
                def segment(address, data):
                    return struct.pack('<HH', address, address + len(data) - 1) + data

                for parked in (False, True):
                    init = bytes.fromhex('78 a9 28 8d 08 d2 a9 40 8d 04 d2 60')
                    player = bytes.fromhex('78 a9 00 8d 09 d2 a9 04 8d 0e d2 58')
                    if not parked:
                        player += bytes.fromhex('a2 30 ca d0 fd')
                    handler = bytes.fromhex('48 a9 00 8d 0e d2 68 40')
                    body = (b'\xff\xff' + segment(0x2000, init)
                            + segment(0x2100, player + b'\x60')
                            + segment(0x2200, handler) + segment(0xfffe, b'\x00\x22'))
                    path.write_bytes(head.encode() + body)
                    cmc = out / 'c-reset.sap'
                    c_head = 'SAP\r\nTYPE C\r\nMUSIC 2000\r\nPLAYER 20FA\r\n'
                    if ntsc:
                        c_head += 'NTSC\r\n'
                    # PLAYER+3 jumps to the same INIT, PLAYER+6 is $2100.
                    cmc.write_bytes(c_head.encode() + body + segment(0x20fa, bytes.fromhex('ea ea ea 4c 00 20')))
                    for source, mode in ((path, 'b-standard-reset'), (path, 'b-restart-reset'),
                                         (cmc, 'c-standard-reset')):
                        row = json.loads(run(probe, [source, 4, mode], 0).stdout)
                        assert row['status_bad'] == row['cpu_bad'] == row['pad_bad'] == 0
                        assert row['entries'] == 4 and row['polls'] > 0
                        assert row['accepted'] == (0 if parked else 4)
                        assert row['idle_requests'] == (4 if parked else 0)
                        assert row['poll_bad'] == row['entry_bad'] == row['first_poll_bad'] == 0
        if args.cpu_negative_probe:
            r = run(args.cpu_negative_probe.resolve(strict=True), [inactive, 1, 'physical'], 1)
            row = json.loads(r.stdout)
            assert not row['reference_irq_observed'] and not row['native_irq_observed']
            assert row['status_bad'] == row['pad_bad'] == 0 and row['cpu_bad'] == 1
    if report:
        report.close()
    print(f'PASS: SAP IRQ observer: {count} active/inactive/invalid cases; normal-push routing checked against explicit physical; inherited SKCTL checked, inactive summaries retained, differences precede missing-edge refusal')


if __name__ == '__main__':
    main()
