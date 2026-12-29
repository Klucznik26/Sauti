#!/usr/bin/env python3
"""Exercise register-comparison exit behavior without external players."""
import contextlib
import io
import sys
import unittest
from types import SimpleNamespace
from unittest.mock import patch

import compare_atari8_rmt_registers as compare
from summarize_rmt_play import check_trace


class TestComparison(unittest.TestCase):
    def run_compare(self, actual, reference, strict=False, ticks=1):
        process=SimpleNamespace(stdout=io.StringIO(reference), stderr=io.StringIO(), wait=lambda: 0)
        result=SimpleNamespace(stdout=actual, stderr="", returncode=0)
        argv=["compare", "song.rmt", "asapscan", "dump", str(ticks)]
        if strict:
            argv.append("--strict")
        with patch.object(sys, "argv", argv), patch.object(compare.subprocess, "run", return_value=result), \
             patch.object(compare.subprocess, "Popen", return_value=process), contextlib.redirect_stdout(io.StringIO()):
            compare.main()

    def test_summary_requires_all_rows_and_registers(self):
        for width in (10, 20):
            rows = ['compared 7/7 rows; Sauti exit=0']
            rows.extend(f'reg {i}: 7/7 exact' for i in range(width))
            check_trace('\n'.join(rows), 7, 'valid')
            for invalid in (rows[:-1], rows[:-1]+[rows[-2]],
                            rows[:-1]+[f'reg {width-1}: 6/7 exact'],
                            ['compared 6/7 rows; Sauti exit=0']+rows[1:]):
                with self.assertRaises(ValueError):
                    check_trace('\n'.join(invalid), 7, 'invalid')

    def test_exact_strict(self):
        self.run_compare("0 00 01 02 03 04 05 06 07 08\n",
                         "0.000: 00 01 02 03 04 05 06 07 08\n", strict=True)

    def test_mismatch_is_diagnostic_unless_strict(self):
        actual="0 00 01 02 03 04 05 06 07 08\n"
        reference="0.000: 00 01 02 03 04 05 06 07 FF\n"
        self.run_compare(actual, reference)
        with self.assertRaises(SystemExit) as failure:
            self.run_compare(actual, reference, strict=True)
        self.assertEqual(failure.exception.code, 1)

    def test_reference_failure_reports_reference_diagnostic(self):
        process=SimpleNamespace(stdout=io.StringIO(""), stderr=io.StringIO("cannot open module\n"),
                                wait=lambda: 1)
        result=SimpleNamespace(stdout="0 00 01 02 03 04 05 06 07 08\n", stderr="", returncode=0)
        argv=["compare", "song.rmt", "asapscan", "dump", "1", "--strict"]
        with patch.object(sys, "argv", argv), patch.object(compare.subprocess, "run", return_value=result), \
             patch.object(compare.subprocess, "Popen", return_value=process):
            with self.assertRaisesRegex(SystemExit, r"ASAP reference ended before row 0.*cannot open module"):
                compare.main()

    def test_stereo_cannot_lose_second_chip_mid_song(self):
        chip = " 00 01 02 03 04 05 06 07 08"
        with self.assertRaisesRegex(RuntimeError, "register count changed at row 1"):
            self.run_compare(f"0{chip}{chip}\n1{chip}\n",
                             f"0.000:{chip} |{chip}\n0.020:{chip}\n", strict=True, ticks=2)

    def test_short_trace_always_fails(self):
        with self.assertRaises(SystemExit) as failure:
            self.run_compare("0 00 00 00 00 00 00 00 00 00\n",
                             "0.000: 00 00 00 00 00 00 00 00 00\n", ticks=2)
        self.assertEqual(failure.exception.code, 1)


if __name__=="__main__":
    unittest.main()
