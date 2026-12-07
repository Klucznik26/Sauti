#!/usr/bin/env python3
import unittest
import contextlib
import io
import json
from pathlib import Path
import struct
import tempfile
from unittest import mock
import wave

import probe_atari8_rmt_pcm_ab as probe
from probe_atari8_rmt_pcm_ab import measure, measure_details


class PcmAbTest(unittest.TestCase):
    def test_identical_and_stereo(self):
        mono = [0] * 4800 + [1000] * 4800
        self.assertEqual(measure(mono, mono, mono, 1), [(1.0, 1.0, 0.0)])
        stereo = [sample for pair in zip(mono, mono) for sample in pair]
        altered = stereo.copy()
        altered[1] = 100
        result = measure(stereo, altered, stereo, 2)
        self.assertEqual(result[0], (1.0, 1.0, 0.0))
        self.assertEqual(result[1][2], 1 / len(mono))

    def test_silence_and_bad_shapes(self):
        self.assertEqual(measure([0] * 4800, [0] * 4800, [0] * 4800, 1), [(None, None, 0.0)])
        for before, after, reference, channels in (([], [], [], 1), ([0], [0], [0], 1),
                                                    ([0] * 4800, [0] * 4801, [0] * 4800, 1),
                                                    ([0] * 4800, [0] * 4800, [0] * 4800, 3)):
            with self.assertRaises(ValueError):
                measure(before, after, reference, channels)


    def test_inversion_is_hidden_by_envelope(self):
        target=[0]*4800+[1000]*4800
        inverted=[-value for value in target]
        row=measure_details(target,inverted,target,1)[0]
        self.assertAlmostEqual(row['before']['sample_correlation'],1)
        self.assertAlmostEqual(row['after']['sample_correlation'],-1)
        self.assertEqual(row['before']['envelope_correlation'],1)
        self.assertEqual(row['after']['envelope_correlation'],1)
        self.assertEqual(row['changed_fraction'],0.5)
        self.assertEqual(row['before']['rms'],row['after']['rms'])
        self.assertEqual(row['before']['rms'],row['reference_rms'])

    def test_stereo_silent_channel_has_no_score(self):
        signal=[0]*4800+[1000]*4800
        before=[v for pair in zip(signal,[0]*9600) for v in pair]
        after=[v for pair in zip(signal,[1]*9600) for v in pair]
        rows=measure_details(before,after,before,2)
        self.assertEqual([row['channel'] for row in rows],[0,1])
        self.assertEqual(rows[0]['changed_fraction'],0)
        self.assertEqual(rows[1]['changed_fraction'],1)
        self.assertIsNone(rows[1]['after']['sample_correlation'])
        self.assertIsNone(rows[1]['after']['envelope_correlation'])
        self.assertEqual(rows[1]['reference_rms'],0)
        self.assertEqual(rows[1]['after']['rms'],1)
        encoded=json.dumps(rows,allow_nan=False)
        self.assertIn('null',encoded)

    def test_cli_report_and_both_write_schedules(self):
        for timed in (False,True):
            with self.subTest(timed=timed),tempfile.TemporaryDirectory() as name:
                root=Path(name);corpus=root/'corpus';corpus.mkdir()
                (corpus/'synthetic.rmt').write_bytes(b'local test placeholder')
                report=root/'metrics.json';calls=[]
                values=[0]*24000+[1000]*24000
                def run(command,**kwargs):
                    calls.append(command)
                    if command[0]==str(root/'reference'):
                        with wave.open(command[2],'wb') as wav:
                            wav.setparams((1,2,48000,0,'NONE','not compressed'))
                            wav.writeframes(struct.pack('<48000h',*values))
                    else:
                        samples=values if command[0]==str(root/'before') else [-v for v in values]
                        Path(command[2]).write_bytes(struct.pack('<48000h',*samples))
                    return mock.Mock(stdout='',returncode=0)
                argv=['probe',str(corpus),str(root/'before'),str(root/'after'),str(root/'reference'),
                      '--seconds','1','--jobs','1','--json',str(report)]
                if timed:argv.append('--timed-writes')
                with mock.patch('sys.argv',argv),mock.patch.object(probe.subprocess,'run',side_effect=run),contextlib.redirect_stdout(io.StringIO()):
                    probe.main()
                for command in calls[:2]:
                    self.assertEqual('--timed-writes' in command,timed)
                self.assertNotIn('--timed-writes',calls[2])
                data=json.loads(report.read_text())
                self.assertEqual(data['write_timing'],'staggered' if timed else 'simultaneous')
                self.assertEqual(data['startup'],'renderer-default')
                self.assertEqual(data['sample_rate'],48000)
                self.assertEqual(data['modules'][0]['status'],'compared')
                row=data['modules'][0]['channels'][0]
                self.assertAlmostEqual(row['after']['sample_correlation'],-1)
                self.assertEqual(row['after']['envelope_correlation'],1)

    def test_cli_reference_failure_is_reported(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);corpus=root/'corpus';corpus.mkdir()
            (corpus/'broken.rmt').write_bytes(b'placeholder')
            report=root/'metrics.json'
            argv=['probe',str(corpus),str(root/'before'),str(root/'after'),str(root/'reference'),
                  '--seconds','1','--jobs','1','--json',str(report)]
            def run(command,**kwargs):
                if command[0]==str(root/'reference'):
                    raise probe.subprocess.CalledProcessError(1,command)
                Path(command[2]).write_bytes(b'')
            with mock.patch('sys.argv',argv),mock.patch.object(probe.subprocess,'run',side_effect=run),contextlib.redirect_stdout(io.StringIO()):
                with self.assertRaises(SystemExit) as failure:probe.main()
            self.assertEqual(failure.exception.code,1)
            row=json.loads(report.read_text())['modules'][0]
            self.assertEqual(row['status'],'error')
            self.assertIsNone(row['channels'])
            self.assertTrue(row['error'])


    def test_cli_skipped_input_is_not_a_comparison(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);corpus=root/'corpus';corpus.mkdir()
            (corpus/'skipped.rmt').write_bytes(b'placeholder')
            report=root/'metrics.json'
            argv=['probe',str(corpus),str(root/'before'),str(root/'after'),str(root/'reference'),
                  '--seconds','1','--jobs','1','--clock-dump',str(root/'dump'),'--json',str(report)]
            with mock.patch('sys.argv',argv),mock.patch.object(probe.subprocess,'run',return_value=mock.Mock(stdout='')) as run, \
                    mock.patch.object(probe,'inspect_rows',return_value=(None,False)),contextlib.redirect_stdout(io.StringIO()):
                with self.assertRaises(SystemExit) as failure:probe.main()
            self.assertEqual(failure.exception.code,1)
            self.assertEqual(run.call_count,1)
            row=json.loads(report.read_text())['modules'][0]
            self.assertEqual(row['status'],'skipped')
            self.assertIsNone(row['channels'])
            self.assertIsNone(row['error'])


if __name__ == '__main__':
    unittest.main()
