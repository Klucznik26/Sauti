#!/usr/bin/env python3
"""Measure steady-tone startup phase against a locally supplied ASAP build."""
import argparse
import tempfile
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, relative_tone_phase
from probe_atari8_rmt_pcm_transition import check_registers, fixture, render


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer', type=Path)
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('dump', type=Path)
    parser.add_argument('asapscan', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-startup-') as tmp:
        directory = Path(tmp)
        for audf in (45, 60, 91, 108, 121, 217, 243):
            module = fixture(audf, audf, 1, 25)
            check_registers(module, directory, args.dump.resolve(),
                            args.asapscan.resolve(), 25, 1, audf, audf)
            actual, reference = render(module, args.renderer.resolve(),
                                       args.asapconv.resolve(), directory, 'tone')
            hz = 1773447 / (56 * (audf + 1))
            phase = [relative_tone_phase(actual, reference, int(t * RATE), hz,
                                         count=3000) for t in (0.1, 0.5, 1.0, 1.5)]
            print(f'AUDF={audf}: ' + ', '.join(f'{v:+.2f}°' for v in phase))
    print('PASS: startup-tone register traces match ASAP')


if __name__ == '__main__':
    main()
