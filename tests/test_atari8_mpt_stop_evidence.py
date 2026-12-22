"""STOP acceptance must retain CPU-boundary differences and exact NTSC time."""
import unittest
from probe_atari8_mpt_stop import boundary, boundary_observation, expected_frames


def traces(mode=1):
    pc=0xd07 if mode==1 else 0xd74
    native=[677138,pc,0,0,45,0x23,255,0,17,1,1,0,1]
    reference=[677140,pc,0,0,45,0x23,255,0,17,1]
    return native,reference


def line(row):
    return 'END '+' '.join(map(str,row))+'\n'


class StopEvidence(unittest.TestCase):
    def test_exact_registers_do_not_accept_raw_timing(self):
        for mode in (1,2):
            native,reference=traces(mode)
            result=boundary(line(native),line(reference),mode)
            self.assertTrue(result['boundary_registers_match'])
            self.assertTrue(result['native_stops_before_outer_RTS'])
            self.assertFalse(result['timing_accepted'])
            self.assertNotEqual(result['native'][0],result['asap'][0])

    def test_false_or_missing_stop_boundary_rejected(self):
        n,r=traces()
        for left,right in (('',line(r)),(line(n),''),(line(n)*2,line(r)),(line(n),line(r)*2)):
            with self.assertRaises(ValueError):
                boundary(left,right,1)
        for index,value in ((1,0xd06),(5,0xa3),(6,253),(7,1),(8,1),(9,2),(10,0),(11,1),(12,2)):
            changed=n.copy();changed[index]=value
            with self.subTest(index=index),self.assertRaises(ValueError):
                boundary(line(changed),line(r),1)
        changed=r.copy();changed[9]=2
        with self.assertRaises(ValueError):
            boundary(line(n),line(changed),1)
        changed=n.copy();changed[1]-=1
        self.assertFalse(boundary_observation(line(changed),line(r),1)['native_stops_before_outer_RTS'])

    def test_pcm_origin_and_fractional_ntsc_clock(self):
        # Whole-second identities exercise NTSC's half-Hz clock. Rounding
        # 1789772.5 to 1789773 would return 15999 rather than 16000 here.
        self.assertEqual(expected_frames(106704),0)
        self.assertEqual(expected_frames(106704+1773447),8000)
        self.assertEqual(expected_frames(106704+1773447-1),7999)
        self.assertEqual(expected_frames(89604,'ntsc'),0)
        self.assertEqual(expected_frames(89604+3579545,'ntsc'),16000)
        self.assertEqual(expected_frames(89604+3579545-1,'ntsc'),15999)
        self.assertEqual(expected_frames(677138),2573)
        for clock,origin in (('pal',106704),('ntsc',89604)):
            with self.assertRaises(ValueError):
                expected_frames(origin-1,clock)
        with self.assertRaises(ValueError):
            expected_frames(106704,'other')

    def test_carry_difference_is_saved_but_not_accepted(self):
        n,r=traces(2);n[5]^=1
        result=boundary_observation(line(n),line(r),2)
        self.assertFalse(result['boundary_registers_match'])
        self.assertEqual(result['different_fields'],['p'])
        self.assertEqual(result['native'],n)
        self.assertEqual(result['asap'],r)
        self.assertFalse(result['timing_accepted'])
        with self.assertRaises(ValueError):
            boundary(line(n),line(r),2)
        with self.assertRaises(ValueError):
            boundary_observation('',line(r),2)


if __name__=='__main__':
    unittest.main()
