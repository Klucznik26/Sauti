"""No external recordings, emulator or generated source required."""
import subprocess
import sys
import unittest
from probe_rmt_dispatch import compare, dispatch

PROBE = MONO = None
TRACE = """W 0 0 10 D20F 03
B 100 0 312
P 1 1 109
W 1 1 138 D200 12
W 1 1 142 D201 A0
W 1 1 154 D202 01
E 200 1 96"""
WRITES = [(38, 0xd200, 0x12), (42, 0xd201, 0xa0)]


class Dispatch(unittest.TestCase):
    def events(self, text=TRACE):
        return dispatch(text.splitlines(), 54, 312, 96)

    def test_exact_interval(self):
        self.assertEqual(list(self.events()), WRITES)
        self.assertEqual(compare(self.events(), WRITES)['different'], 0)

    def test_last_write(self):
        for changed in ((43, 0xd201, 0xa0), (42, 0xd202, 0xa0), (42, 0xd201, 0xa1), None):
            actual = WRITES[:1] + ([changed] if changed else [])
            result = compare(self.events(), actual)
            self.assertEqual(result['different'], 1)
            self.assertEqual(result['first']['index'], 1)
        self.assertEqual(compare(self.events(), WRITES+WRITES[:1])['different'], 1)
        self.assertEqual(compare(self.events(), reversed(WRITES))['different'], 2)

    def test_incomplete(self):
        for before, after in [('E 200 1 96',''), ('E 200','E 153'), ('1 96','1 94'),
                              ('0 312','0 156'), ('P 1 1','P 1 2'), ('142','137'),
                              ('W 1 1','W 0 0'), ('E 200','E 200 1 96\\nE 201')]:
            with self.assertRaises(ValueError):
                list(self.events(TRACE.replace(before, after)))
        with self.assertRaises(ValueError):
            compare([], [])

    def test_native(self):
        if not PROBE:
            self.skipTest("requires native write tracer and mono fixture")

        def run(count, *args):
            return subprocess.run([PROBE, MONO, str(count), '--timed-writes', *args],
                                  capture_output=True, text=True, timeout=5)
        for end, times in [(38, []), (39, [38]), (42, [38]), (43, [38,42])]:
            result = run(end, '--cycles','--start-line=0')
            self.assertEqual(result.returncode, 0)
            self.assertEqual([int(row.split()[0]) for row in result.stdout.splitlines()], times)
        for args in [('--cycles','--cycles'), ('--start-line=256',), ('--start-line=-1',),
                     ('--start-line=0','--start-line=1')]:
            self.assertEqual(run(1, *args).returncode, 2)
        self.assertEqual(run(15001).returncode, 2)
        self.assertEqual(run(1064068201, '--cycles').returncode, 2)


if __name__ == '__main__':
    PROBE, MONO = sys.argv[1:]
    unittest.main(argv=sys.argv[:1])
