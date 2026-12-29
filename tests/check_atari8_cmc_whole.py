"""Check every native POKEY row against ASAP and replay complete SDK PCM."""
import argparse
from pathlib import Path
import subprocess
import tempfile

CASES = {'11223344.cmc': 2304, '12th_Warrior.cms': 8129, 'Asleep.cmr': 34944,
         'Chaos.dmc': 9600, 'Koleda_3.cm3': 15120}


def half_frame_scanner(source, temp):
    # Only the register snapshots are used. Printed timestamps stay at video rate.
    text = (source / 'asapscan.c').read_text()
    call = 'ASAP_Do6502Frame(asap);'
    if text.count(call) != 1:
        raise SystemExit('Unexpected ASAP scanner source')
    file = temp / 'half.c'
    file.write_text(text.replace(call, 'ASAP_Do6502Cycles(asap, 156 * 114);'))
    binary = temp / 'half'
    subprocess.run(['cc', '-O2', '-I', source, file, source / 'asap-stdio.c',
                    '-lm', '-o', binary], check=True)
    return binary


def verify(args, temp):
    half = half_frame_scanner(args.asap, temp)
    for name, calls in CASES.items():
        path = args.modules / name
        width = 18 if path.suffix == '.cms' else 9
        scan = half if path.suffix == '.dmc' else args.asap / 'asapscan'
        lines = subprocess.check_output([scan, '-d', '-s', '0', path], text=True).splitlines()
        if len(lines) < calls:
            raise SystemExit(f'{name}: short ASAP dump')
        expected = bytearray()
        for line in lines[:calls]:
            row = bytes.fromhex(line.split(': ', 1)[1].replace('|', ''))
            if len(row) != width:
                raise SystemExit(f'{name}: wrong register count')
            expected.extend(row)
        actual = subprocess.check_output([args.probe, 'rows', path])
        if len(actual) != len(expected):
            raise SystemExit(f'{name}: wrong native length')
        if actual != expected:
            i = next(i for i, v in enumerate(actual) if expected[i] != v)
            raise SystemExit(f'{name}: mismatch at call {i//width}, register {i%width}')
        print(f'PASS: {name} {calls} calls, {len(actual)} bytes', flush=True)
        if not args.rows_only:
            subprocess.run([args.probe, 'full', path], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('modules', type=Path)
    parser.add_argument('asap', type=Path, help='local ASAP source and built asapscan')
    parser.add_argument('--rows-only', action='store_true')
    with tempfile.TemporaryDirectory() as directory:
        verify(parser.parse_args(), Path(directory))
