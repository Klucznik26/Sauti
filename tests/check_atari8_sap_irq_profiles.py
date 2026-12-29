#!/usr/bin/env python3
"""Separate ASAP timer dispatch from guest IRQST reads in the SAP D probe."""
import re
from pathlib import Path
import subprocess
import sys
import tempfile

from check_atari8_sap_short_time import segment


def measure(probe, path, *options):
    output = subprocess.check_output([probe, path, '0', '16', *options], text=True)
    stats = dict(re.findall(r'(\w+)=([\w/]+)', output))
    assert stats['entries'] == '2540/2540', output
    assert stats['audio_pairs'] == '2557'
    assert stats['irq_unpaired'] == stats['audio_unpaired'] == '0'
    assert stats['status_reads'] == stats['status_diff'] == '16'
    return stats


def main(probe):
    # PLAYER copies IRQST to AUDC2. IRQ increments a counter and sends it
    # to AUDC4, then rearms timer 1. This exposes both independent effects.
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'irq.sap'
        path.write_bytes(b'SAP\r\nTYPE D\r\nINIT 2000\r\nPLAYER 2100\r\n\xff\xff'
                         + segment(0x2000, bytes.fromhex('78 a9 07 8d 00 d2 8d 09 d2 a9 01 8d 0e d2 58 4c 0f 20'))
                         + segment(0x2100, bytes.fromhex('ad 0e d2 8d 03 d2 60'))
                         + segment(0x2200, bytes.fromhex('48 a9 00 8d 0e d2 e6 80 a5 80 8d 07 d2 '
                                                        'a9 01 8d 0e d2 68 40'))
                         + segment(0xfffe, b'\x00\x22'))
        base = measure(probe, path)
        irq = measure(probe, path, '--mirror-irq')
        status = measure(probe, path, '--mirror-status')
        both = measure(probe, path, '--mirror-irq', '--mirror-status', '--mirror-random', '--strict-timing')
        assert both['random_reads'] == '0'
        negative = subprocess.run([probe, path, '0', '16', '--mirror-irq', '--strict-timing'],
                                  stdout=subprocess.PIPE, text=True)
        assert negative.returncode == 1 and 'audio_value_diff=16 ' in negative.stdout
        assert base['first'] == status['first'] == '303/306'
        assert irq['first'] == both['first'] == '303/303'
        assert int(base['irq_time_diff']) == int(status['irq_time_diff']) > 0
        assert irq['irq_time_diff'] == both['irq_time_diff'] == '0'
        assert irq['audio_time_diff'] == both['audio_time_diff'] == '0'
        assert irq['audio_value_diff'] == '16'
        assert both['audio_value_diff'] == both['service_diff'] == '0'
        # Continuous CPU, two intervals per frame. RANDOM drives a mirrored
        # CONSOL address. Only the speaker value should fail without alignment.
        header = b'SAP\r\nTYPE D\r\nINIT 2000\r\nFASTPLAY 156\r\n\xff\xff'
        path.write_bytes(header + segment(0x2000, bytes.fromhex('ad 0a d2 8d 3f d0 4c 00 20')))
        args = [probe, path, '0', '4', '--strict-timing']
        raw = subprocess.run(args, stdout=subprocess.PIPE, text=True)
        assert raw.returncode == 1 and 'speaker_time_diff=0 speaker_unpaired=0' in raw.stdout
        assert re.search(r'speaker_value_diff=[1-9]', raw.stdout)
        output = subprocess.check_output(args + ['--mirror-random'], text=True)
        stats = dict(re.findall(r'(\w+)=([\w/]+)', output))
        assert stats['services_per_frame'] == '0'
        assert int(stats['speaker_pairs']) == int(stats['random_reads']) > 10000
        assert int(stats['random_diff']) > 0
        assert int(stats['speaker_edges'].split('/')[0]) > 0

        # INC CONSOL reads backing RAM and writes once only in ASAP mode.
        path.write_bytes(header + segment(0x2000, bytes.fromhex('ee 1f d0 4c 00 20')))
        result = subprocess.run(args, stdout=subprocess.PIPE, text=True)
        if 'rmw_consol=ASAP' in result.stdout:
            assert result.returncode == 0 and 'speaker_edges=1/1 ' in result.stdout
        else:
            assert result.returncode == 1 and re.search(r'speaker_unpaired=[1-9]', result.stdout)
        # Four SoftSynth updates per PAL frame. Start at one so the
        # first update wraps the tick byte and the 257th increments again.
        path.write_bytes(b'SAP\r\nTYPE S\r\nINIT 2000\r\n\xff\xff'
                         + segment(0x45, b'\x01') + segment(0xb07b, b'\xff')
                         + segment(0x2000, bytes.fromhex('ad 7b b0 8d 01 d2 4c 00 20')))
        output = subprocess.check_output([probe, path, '0', '65', '--strict-timing'], text=True)
        assert 'soft_pairs=260 soft_time_diff=0 soft_value_diff=0' in output
        assert 'services_per_frame=0' in output and re.search(r'audio_pairs=[1-9]', output)
    print('PASS: SAP D IRQ dispatch, IRQST reads, timed audio writes and SAP S counters')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve(strict=True))
