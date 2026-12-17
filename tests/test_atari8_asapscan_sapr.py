"""Video timing and register ownership in the external ASAP dump reader."""
import unittest
from convert_atari8_asapscan_sapr import convert, timing


class DumpTiming(unittest.TestCase):
    def test_video_frames(self):
        for ntsc, period, hz in ((False, 35568, 1773447), (True, 29868, 1789772)):
            for chips in (1, 2):
                lines = []
                raw = bytearray()
                for index in range(1000):
                    row = bytes((index+i) % 256 for i in range(9*chips))
                    raw.extend(row)
                    text = ' | '.join(row[i:i+9].hex(' ') for i in range(0, len(row), 9))
                    lines.append(f'{index*period/hz:6.2f}: {text}')
                data, rows, channels = convert(lines, 1000, ntsc)
                header, payload = data.split(b'\r\n\r\n', 1)
                self.assertEqual((rows, channels, payload), (1000, chips, raw))
                self.assertEqual(b'NTSC' in header, ntsc)
                self.assertEqual(b'STEREO' in header, chips == 2)
                self.assertIn(b'FASTPLAY 262' if ntsc else b'FASTPLAY 312', header)
                with self.assertRaises(ValueError):
                    convert(lines, 1000, not ntsc)
                for broken in (lines[:12]+lines[13:], lines[:12]+lines[11:], lines[:-1]):
                    with self.assertRaises(ValueError):
                        convert(broken, 1000, ntsc)

    def test_ntsc_clocks(self):
        period, source, render = timing(True)
        self.assertEqual((period, source, render), (262*114, 1789772, 1789773))
        # A long track exposes an otherwise hidden one-Hz clock mismatch.
        self.assertNotEqual(30000*period*48000//source, 30000*period*48000//render)


if __name__ == '__main__':
    unittest.main()
