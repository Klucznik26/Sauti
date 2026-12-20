"""Reject mixed, incomplete and shortened MPT duration acceptance records."""
from copy import deepcopy
import unittest
from verify_atari8_mpt_duration_evidence import combine
from probe_atari8_mpt_sample_corpus import playback_boundaries


def row(name):
    entry = dict(song=0, start_position=0, status='compared', exit=0,
                 duration_ms=25, declared_loop=False, requested_calls=2,
                 required_pcm_frames=200, calls=2, stopped=False,
                 track0_boundary=False, frames=200,
                 diagnostic='PASS: original MPT control state, calls=2 stopped=0 boundary=0\nNative subsong 0/1 start=0\nPASS: public subsong PCM frames=200\n'
                 'PASS: native whole-song MPT/MPD oracle: 200 frames, original CPU writes/PCM/state, seek/reset\n')
    return dict(module=name, status='compared', sha256='module', reference_sha256='sap',
                reference_start_positions=[0], entries=[entry])


def fixture():
    original = dict(calls=100000, rate=8000, native_subsongs=True, declared_time=True,
                    tools={name: {'sha256': name} for name in ('player','labels','asapconv','runner')},
                    modules=[row('one.mpt'), row('two.mpt')])
    retry = deepcopy(original)
    retry['modules'] = [row('two.mpt')]
    original['modules'][1]['status'] = 'playback-or-evidence-error'
    original['modules'][1]['entries'][0].update(status='playback-or-evidence-error', exit=1)
    return original, retry


class Evidence(unittest.TestCase):
    def test_complete_replacement(self):
        a, b = fixture()
        original = deepcopy(a)
        result = combine(a, b)
        self.assertEqual(result['summary'], dict(modules=2, entries=2, pcm_frames=400, retried_modules=1))
        self.assertEqual([x['source'] for x in result['modules']], ['original','retry'])
        self.assertEqual(a, original)

    def test_mutations(self):
        mutations = [
            lambda a,b: b.update(rate=48000),
            lambda a,b: a.update(modules=[]),
            lambda a,b: b['modules'][0]['entries'][0].update(requested_calls=3),
            lambda a,b: b.update(modules=[]),
            lambda a,b: b['modules'].append(row('extra.mpt')),
            lambda a,b: b['modules'].append(deepcopy(b['modules'][0])),
            lambda a,b: b['tools']['asapconv'].update(sha256='different'),
            lambda a,b: b['modules'][0].update(sha256='different'),
            lambda a,b: b['modules'][0].update(reference_sha256='different'),
            lambda a,b: b['modules'][0]['entries'][0].update(duration_ms=24),
            lambda a,b: b['modules'][0]['entries'][0].update(frames=199,stopped=True),
            lambda a,b: b['modules'][0]['entries'][0].update(calls=1),
            lambda a,b: b['modules'][0]['entries'][0].update(diagnostic=''),
            lambda a,b: a['modules'][0]['entries'][0].update(required_pcm_frames=199),
            lambda a,b: a['modules'][0]['entries'][0].update(start_position=1),
            lambda a,b: a['modules'][0]['entries'][0].update(exit=1),
        ]
        for mutate in mutations:
            a,b = fixture()
            mutate(a,b)
            with self.assertRaises(ValueError):
                combine(a,b)


class CorpusBoundaryEvidence(unittest.TestCase):
    @staticmethod
    def receipt(reason, calls=2496, frames=2402855):
        return (f'PASS: real MD1 public boundary: end={reason} '
                f'calls={calls} frames={frames}, reset and tail seek\n').encode()

    def test_explicit_reasons(self):
        for reason in ('limit', 'track0', 'track0-reserved', 'stop'):
            with self.subTest(reason=reason):
                self.assertEqual(playback_boundaries('md1', self.receipt(reason)),
                    [dict(reason=reason, finite=reason!='limit', calls=2496,
                          frames=2402855, ntsc=False)])

    def test_unknown_or_incomplete_receipts_fail(self):
        for text in (self.receipt('track0-reserved-suffix'), self.receipt('unknown'),
                     self.receipt('track0-reserved', calls=0),
                     self.receipt('track0-reserved', frames=0),
                     self.receipt('track0-reserved').replace(b', reset and tail seek', b''),
                     b'PASS: original MD1 boundary: track0-reserved\n'):
            with self.subTest(text=text):
                self.assertIsNone(playback_boundaries('md1', text))

    def test_duplicate_or_mixed_receipts_fail(self):
        text=self.receipt('track0-reserved')
        for other in (text, self.receipt('limit'), self.receipt('track0')):
            with self.subTest(other=other):
                self.assertIsNone(playback_boundaries('md1', text+other))


if __name__ == '__main__':
    unittest.main()
