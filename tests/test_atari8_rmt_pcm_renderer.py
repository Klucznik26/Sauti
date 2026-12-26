#!/usr/bin/env python3
"""Exercise actual diagnostic selection using generated mono/stereo modules."""
from pathlib import Path
import subprocess
import sys
import tempfile

from probe_atari8_rmt_extended_subsongs import extended_module


def main():
    renderer = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='rmt-pcm-selection-') as name:
        root = Path(name)
        for channels, fixture in zip((4, 8), sys.argv[2:]):
            module = root / f'{channels}.rmt'
            data = bytearray(extended_module(Path(fixture).read_bytes(), channels))
            # The standard fixture forces an absolute frequency (command 1).
            # Use note-relative envelopes so selecting the wrong entry cannot
            # pass on equal PCM despite the two different pattern notes.
            data[6 + 0x24] = data[6 + 0x27] = 0x0a
            module.write_bytes(data)
            def render(label, *options, success=True, length="1"):
                output = root / f'{channels}-{label}.raw'
                result = subprocess.run([str(renderer), str(module), str(output), length, *options],
                                        capture_output=True)
                if success:
                    assert result.returncode == 0, result.stderr
                    pcm = output.read_bytes()
                    frames = int(length[9:]) if length.startswith("--frames=") else 48000
                    assert len(pcm) == frames * (channels // 4) * 2
                    return pcm, result.stderr
                assert result.returncode != 0, options
                assert not output.exists(), options
            default, _ = render('default')
            first, log = render('first', '--subsong=0')
            assert first == default
            assert log == b'RMT selection: subsong=0 start_line=0\n'
            second, log = render('second', '--subsong=1')
            assert second != first  # The second pattern starts with a different note.
            assert log == b'RMT selection: subsong=1 start_line=255\n'
            for index, value in enumerate(('2', '256', '-1', '', '1x', '999999999999999999999999')):
                render(f'invalid-{index}', f'--subsong={value}', success=False)
            render('duplicate', '--subsong=0', '--subsong=1', success=False)
            for index, value in enumerate(('', '0', '-1', '28800001', '101x', '999999999999999999999')):
                render(f'bad-count-{index}', length='--frames='+value, success=False)
            render('duplicate-cycle', '--single-cycle', '--single-cycle', success=False)
            for i, options in enumerate(((), ('--timed-writes',))):
                batch, _ = render(f'batch-{i}', *options, length='--frames=2051')
                scalar, _ = render(f'scalar-{i}', *options, '--single-cycle', length='--frames=2051')
                assert batch == scalar
                if not options:
                    assert default.startswith(batch)
            trace = root / 'observed-init.tsv'
            trace.write_text('W\t0\t0\t4\tD20F\t00\n'
                             'W\t0\t0\t68\tD20F\t03\nB\t114\t0\t156\n')
            captured, log = render('observed', '--timed-writes', '--init-events='+str(trace))
            assert b'Observed INIT replay: 2 writes, 114 clocks' in log
            repeated, _ = render('observed-again', '--timed-writes', '--init-events='+str(trace))
            assert captured == repeated
            render('mixed-preroll', '--init-events='+str(trace), '--preroll=114', success=False)
            render('mixed-approx', '--init-events='+str(trace), '--init-trace', success=False)
            render('duplicate-events', '--init-events='+str(trace), '--init-events='+str(trace), success=False)
            trace.write_text('W\t0\t0\t4\tD20F\t00\n')
            render('incomplete-events', '--init-events='+str(trace), success=False)

    print('PASS: mono/stereo PCM renderer: default, two distinct entries, seven invalid selectors each; observed INIT replay, determinism and conflicting/incomplete trace rejection')


if __name__ == '__main__':
    if len(sys.argv) != 4:
        raise SystemExit('usage: test_atari8_rmt_pcm_renderer.py RENDERER MONO_FIXTURE STEREO_FIXTURE')
    main()
