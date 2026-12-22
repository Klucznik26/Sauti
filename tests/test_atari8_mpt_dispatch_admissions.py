"""Admission comparison must preserve discrepancies and the selected clock."""
import unittest
from probe_atari8_mpt_dispatch_admissions import compare


def traces(frame_cycles):
    native, reference = [], []
    for i in range(8):
        # index, PC,A,X,Y,P,SP,mode,deadline,actual cycle
        n = [i, 0xc80, 1, 0, 5, 0x20, 253, 1, i*frame_cycles, i*frame_cycles]
        r = [0]*16
        for value, j in zip(n, (0, 1, 2, 15, 7, 8, 3, 4, 13, 14)):
            r[j] = value
        native.append('ADMISSION '+' '.join(map(str, n)))
        reference.append(' '.join(map(str, r)))
    return '\n'.join(native), '\n'.join(reference)


class AdmissionComparison(unittest.TestCase):
    def test_pal_default_and_ntsc_explicit(self):
        for cycles in (35568, 29868):
            n, r = traces(cycles)
            result = compare(n, r, 8, cycles)
            self.assertEqual(result['equal_admission_states'], 8)
            self.assertFalse(result['equivalence_accepted'])
        n, r = traces(35568)
        self.assertEqual(compare(n, r, 8), compare(n, r, 8, 35568))

    def test_wrong_grid_is_rejected(self):
        n, r = traces(29868)
        with self.assertRaisesRegex(ValueError, 'deadlines'):
            compare(n, r, 8)
        n, r = traces(35568)
        with self.assertRaisesRegex(ValueError, 'deadlines'):
            compare(n, r, 8, 29868)

    def test_incomplete_and_duplicate_indices_rejected(self):
        n, r = traces(29868)
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            compare(n, '\n'.join(r.splitlines()[:-1]), 8, 29868)
        lines = r.splitlines()
        lines[2] = lines[1]
        with self.assertRaisesRegex(ValueError, 'deadlines'):
            compare(n, '\n'.join(lines), 8, 29868)

    def test_later_state_difference_remains_in_report(self):
        n, r = traces(29868)
        lines = r.splitlines()
        fields = lines[1].split()
        fields[1] = str(0xc9f)
        lines[1] = ' '.join(fields)
        result = compare(n, '\n'.join(lines), 8, 29868)
        self.assertEqual(result['equal_admission_states'], 7)
        self.assertEqual(result['first_difference']['different_fields'], ['pc'])
        self.assertFalse(result['equivalence_accepted'])
        fields = lines[0].split()
        fields[1] = str(0xc9f)
        lines[0] = ' '.join(fields)
        with self.assertRaisesRegex(ValueError, 'cold first'):
            compare(n, '\n'.join(lines), 8, 29868)


if __name__ == '__main__':
    unittest.main()
