#!/usr/bin/env python3
"""Measure shared startup alignment of generated RMT tones against ASAP.

This is a renderer comparison, not a hardware calibration. A periodic tone
has ambiguous individual lags; the best lag here maximizes the mean of
correlations across multiple frequencies, with one polarity for all tones.
"""
import argparse
import struct
import tempfile
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, correlation
from probe_atari8_rmt_pcm_transition import check_registers, fixture, render


def alignment(traces, start, count, limit, stride=4):
    """Return (mean correlation, lag, polarity, individual correlations).

    Positive lag compares Sauti sample i with reference sample i+lag. A
    polarity of -1 negates the reference before correlation. Every trace
    participates in every candidate; silent or short traces are errors.
    """
    if not traces or start < limit or count <= 0 or limit < 0 or stride < 1:
        raise ValueError('invalid alignment window')
    best = None
    for lag in range(-limit, limit + 1):
        values = []
        for actual, reference in traces:
            if start + count + limit > min(len(actual), len(reference)):
                raise ValueError('alignment window exceeds PCM')
            value = correlation(actual[start:start + count:stride],
                                reference[start + lag:start + lag + count:stride])
            if value is None:
                raise ValueError('silent or constant PCM trace')
            values.append(value)
        for polarity in (-1, 1):
            signed = tuple(polarity * value for value in values)
            result = (sum(signed) / len(signed), lag, polarity, signed)
            if best is None or result[0] > best[0]:
                best = result
    return best


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer', type=Path)
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('dump', type=Path)
    parser.add_argument('asapscan', type=Path)
    parser.add_argument('--limit', type=int, default=40, help='maximum sample lag (0..1000)')
    parser.add_argument('--timed-writes', action='store_true', help='use Sauti staggered writes')
    parser.add_argument('--preroll', type=int, help='advance silent POKEY state by 0..1000000 clocks')
    parser.add_argument('--init-trace', action='store_true', help='approximate one observed ASAP initialization')
    args = parser.parse_args()
    if not 0 <= args.limit <= 1000:
        parser.error('limit must be 0..1000')
    if args.preroll is not None and not 0 <= args.preroll <= 1000000:
        parser.error('preroll must be 0..1000000')
    if args.preroll is not None and args.init_trace:
        parser.error('init-trace and preroll are mutually exclusive')
    frequencies = (45, 60, 91, 108, 121, 217, 243)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-pcm-align-') as tmp:
        directory = Path(tmp)
        for channel in range(4):
            traces = []
            for audf in frequencies:
                module = bytearray(fixture(audf, audf, 1, 25))
                sequence = 6 + struct.unpack_from('<H', module, 20)[0] - 0x4000
                module[sequence:sequence + 4] = bytes(0 if i == channel else 255 for i in range(4))
                module = bytes(module)
                check_registers(module, directory, args.dump.resolve(),
                                args.asapscan.resolve(), 25, 1, audf, audf, channel)
                traces.append(render(module, args.renderer.resolve(), args.asapconv.resolve(),
                                     directory, f'{channel}-{audf}', args.timed_writes, args.preroll, args.init_trace))
            for start_ms in (100, 1000):
                score, lag, polarity, values = alignment(traces, start_ms * RATE // 1000,
                                                         2 * RATE // 5, args.limit)
                print(f'channel={channel + 1} window={start_ms}ms common lag={lag:+d} samples, '
                      f'reference polarity={polarity:+d}, mean correlation={score:.6f}')
                for audf, value in zip(frequencies, values):
                    print(f'AUDF={audf}: aligned correlation={value:.6f}')
        print('PASS: startup-tone register traces match ASAP; alignment is diagnostic')


if __name__ == '__main__':
    main()
