"""Full local SAP regression. Inputs stay outside the repository."""
import argparse
import io
from pathlib import Path
import subprocess
import wave

# File, type, expected S16 frames at 48 kHz. D covers both PLAYER layouts.
CASES = (
    ('07_zglos_sie_Ingame.sap', 'B', 6931296),
    ('12th_Warrior.sap', 'C', 7180320),
    ('1_bit_Synthetic.sap', 'D', 5837760),
    ('Garfield_Part_2.sap', 'D', 10356000),
    ('Aquanaut.sap', 'S', 3320640),
    ('face-reference.sapr', 'R', 16595764),
    ('bad_apple.sapr', 'R', 1444021),
)


def check(name, kind, frames, args):
    raw = kind == 'R'
    path = (args.root if raw else args.root / 'sap-fuzz-corpus') / name
    if not raw:
        data = subprocess.check_output([args.asapconv, '-s', '0', '-R', '48000',
                                        '-o', '-.wav', path])
        with wave.open(io.BytesIO(data)) as wav:
            if (wav.getframerate() != 48000 or wav.getnframes() != frames
                    or wav.getsampwidth() != 2
                    or len(wav.readframes(frames)) != frames * wav.getnchannels() * 2):
                raise SystemExit(f'{name}: ASAP duration mismatch')
    options = ['--declared-time', '--default-standard']
    if raw:
        options = ['--payload']
    elif name == 'Garfield_Part_2.sap':
        options = ['--declared-time', '--default', '--physical-stimer']
    output = subprocess.check_output([args.probe, path, '0', '48000', *options], text=True)
    evidence = f'frames={frames} ' if raw else f', {frames} exact PCM frames,'
    if (f'SAP-{kind} ' not in output or evidence not in output
            or 'PASS: public SAP selection=default' not in output):
        raise SystemExit(f'{name}: incomplete evidence: {output}')
    print(name, output.strip(), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('--root', type=Path, default=Path('build'))
    args = parser.parse_args()
    for case in CASES:
        check(*case, args)
    print(f'PASS: {len(CASES)} sources, {sum(c[2] for c in CASES)} PCM frames')
