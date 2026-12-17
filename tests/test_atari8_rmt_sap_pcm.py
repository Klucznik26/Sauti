#!/usr/bin/env python3
"""Synthetic checks for paired RMT/SAP PCM diagnostics; no music/emulator."""
import contextlib
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest import mock
import wave

import probe_atari8_rmt_sap_pcm as probe


def wav(path, samples, channels=1, rate=48000):
    with wave.open(str(path), 'wb') as output:
        output.setparams((channels, 2, rate, 0, 'NONE', 'not compressed'))
        output.writeframes(struct.pack(f'<{len(samples)}h', *samples))


class PairedPcmTest(unittest.TestCase):
    def test_reference_equality_and_shape(self):
        with tempfile.TemporaryDirectory() as name:
            a, b = Path(name) / 'rmt.wav', Path(name) / 'sap.wav'
            wav(a, [0, 100, -100, 0]); wav(b, [0, 100, -100, 0])
            channels, data = probe.reference_pair(a, b, 4)
            self.assertEqual(channels, 1)
            self.assertEqual(data, struct.pack('<4h', 0, 100, -100, 0))
            wav(b, [0, 100, -99, 0])
            with self.assertRaisesRegex(ValueError, 'ASAP PCM differs'):
                probe.reference_pair(a, b, 4)
            wav(b, [0, 100, -100, 0], channels=2)
            with self.assertRaisesRegex(ValueError, 'WAV shape'):
                probe.reference_pair(a, b, 4)
            wav(b, [0, 100, -100, 0], rate=44100)
            with self.assertRaisesRegex(ValueError, 'WAV shape'):
                probe.reference_pair(a, b, 4)

    def test_route_labels_and_silence(self):
        original = [0]*4800 + [1000]*4800
        rows = probe.paired_metrics(original, [-v for v in original], original, 1)
        self.assertAlmostEqual(rows[0]['rmt']['sample_correlation'], 1)
        self.assertAlmostEqual(rows[0]['sap']['sample_correlation'], -1)
        self.assertEqual(rows[0]['sap']['envelope_correlation'], 1)
        self.assertEqual(rows[0]['routes_changed_fraction'], 0.5)
        self.assertAlmostEqual(rows[0]['routes_sample_correlation'], -1)
        silence = probe.paired_metrics([0]*4800, [0]*4800, [0]*4800, 1)
        self.assertIsNone(silence[0]['sap']['sample_correlation'])
        json.dumps(silence, allow_nan=False)

    def run_cli(self, root, timed=False, mismatched=False, bad_native=False, subsong=None, wrong_line=False):
        module = root / 'song.rmt'; module.write_bytes(b'local placeholder')
        report = root / 'report.json'; values = [0]*24000 + [1000]*24000
        calls = []
        def run(command, **kwargs):
            calls.append(command)
            if command[0] == str(root/'reference'):
                target = Path(command[2])
                if '-t' not in command:
                    target.write_bytes(b'converted placeholder')
                else:
                    samples = values if not mismatched or command[-1].endswith('.rmt') else [-v for v in values]
                    wav(target, samples)
            elif command[0] == str(root/'rmt'):
                data = struct.pack('<48000h', *values)
                Path(command[2]).write_bytes(data[:-2] if bad_native else data)
            elif command[0] == str(root/'sap'):
                wav(command[2], values)
            else:
                self.fail(f'unexpected tool {command}')
            line = 0 if wrong_line else 3
            return mock.Mock(stdout=b'', stderr=f'RMT selection: subsong=1 start_line={line}\n'.encode(), returncode=0)
        argv = ['probe', str(module), str(root/'rmt'), str(root/'sap'), str(root/'reference'),
                '--seconds', '1', '--json', str(report)]
        if timed: argv.append('--timed-writes')
        if subsong is not None: argv.extend(['--subsong', str(subsong)])
        failure = None
        with mock.patch('sys.argv', argv), mock.patch.object(probe.subprocess, 'run', side_effect=run), mock.patch.object(probe, 'reference_entries', return_value=[0, 3]), contextlib.redirect_stdout(io.StringIO()):
            try:
                probe.main()
            except SystemExit as error:
                failure = error
        return calls, json.loads(report.read_text()), failure

    def test_cli_controls_and_report(self):
        for timed in (False, True):
            with self.subTest(timed=timed), tempfile.TemporaryDirectory() as name:
                root = Path(name)
                calls, report, failure = self.run_cli(root, timed=timed)
                self.assertIsNone(failure)
                self.assertEqual(report['status'], 'compared')
                self.assertTrue(report['reference_conversion_identical'])
                self.assertEqual(report['rmt_write_timing'], 'staggered' if timed else 'simultaneous')
                rmt = next(call for call in calls if call[0] == str(root/'rmt'))
                sap = next(call for call in calls if call[0] == str(root/'sap'))
                self.assertEqual('--timed-writes' in rmt, timed)
                self.assertNotIn('--timed-writes', sap)
                self.assertEqual(report['channels'][0]['routes_changed_fraction'], 0)

    def test_conversion_mismatch_stops_before_sauti(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            calls, report, failure = self.run_cli(root, mismatched=True)
            self.assertIsNotNone(failure)
            self.assertEqual(report['status'], 'error')
            self.assertFalse(report['reference_conversion_identical'])
            self.assertNotIn('channels', report)
            self.assertEqual(len(calls), 3)
            self.assertTrue(all(call[0] == str(root/'reference') for call in calls))

    def test_bad_pcm_is_not_compared(self):
        with tempfile.TemporaryDirectory() as name:
            _, report, failure = self.run_cli(Path(name), bad_native=True)
            self.assertIsNotNone(failure)
            self.assertEqual(report['status'], 'error')
            self.assertTrue(report['reference_conversion_identical'])
            self.assertNotIn('channels', report)

    def test_explicit_subsong_in_every_route(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            calls, report, failure = self.run_cli(root, timed=True, subsong=1)
            self.assertIsNone(failure)
            self.assertEqual(report['subsong'], 1)
            self.assertEqual(report['reference_start_line'], 3)
            refs = [c for c in calls if c[0] == str(root/'reference') and '-t' in c]
            self.assertEqual(len(refs), 2)
            self.assertTrue(all(c[c.index('-s')+1] == '1' for c in refs))
            native = next(c for c in calls if c[0] == str(root/'rmt'))
            self.assertIn('--subsong=1', native)
            sap = next(c for c in calls if c[0] == str(root/'sap'))
            self.assertEqual(sap[-1], '1')

    def test_wrong_native_entry_is_not_scored(self):
        with tempfile.TemporaryDirectory() as name:
            calls, report, failure = self.run_cli(Path(name), subsong=1, wrong_line=True)
            self.assertIsNotNone(failure)
            self.assertIn('native selection differs', report['error'])
            self.assertNotIn('channels', report)
            self.assertEqual(len(calls), 4)

    def test_reference_out_of_range_stops_before_audio(self):
        with tempfile.TemporaryDirectory() as name:
            calls, report, failure = self.run_cli(Path(name), subsong=2)
            self.assertIsNotNone(failure)
            self.assertIn('outside ASAP entry map', report['error'])
            self.assertFalse(report['reference_conversion_identical'])
            self.assertEqual(len(calls), 1)


if __name__ == '__main__':
    unittest.main()
