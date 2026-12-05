#!/usr/bin/env python3
"""Build a local BSAC test oracle from an external ISO MPEG-4 Audio VM.

Usage: python3 tools/bsac_ref_build.py /path/to/mp4AudVm OUT_DIR
No reference source or binary is shipped with Sauti. Sources retain their own
notices in the caller's external tree. Failed compilation/linking is fatal.
"""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    root = args.reference.resolve()
    output = args.output.resolve()
    sources = [root / 'src_tf' / (name + '.c') for name in (
        'sam_bitbuffer', 'sam_decode_bsac', 'sam_decode_frame', 'sam_decoder',
        'sam_fadecode', 'sam_tns', 'decdata', 'imdct', 'transfo')]
    sources += [root / 'src_frame' / (name + '.c') for name in ('bitstream', 'common_m4a')]
    sources += [Path(__file__).resolve().with_name('bsac_ref_driver.c')]
    for source in sources:
        if not source.is_file():
            parser.error(f'missing reference source: {source}')
    includes = sorted({str(p.parent) for p in root.rglob('*.h')})
    cc = shlex.split(os.environ.get('CC', 'cc'))
    flags = ['-std=gnu89', '-fcommon', '-O1', '-ffunction-sections', '-fdata-sections',
             '-DVERSION2', '-DDOUBLE_WIN', '-DDOLBY_MDCT', '-DSRS']
    flags += [arg for path in includes for arg in ('-I', path)]
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bsac-build-', dir=output) as temp:
        objects = []
        for i, source in enumerate(sources):
            obj = Path(temp) / f'{i}.o'
            subprocess.run(cc + flags + ['-c', str(source), '-o', str(obj)], check=True)
            objects.append(str(obj))
        binary = Path(temp) / 'bsac_ref'
        subprocess.run(cc + ['-Wl,--gc-sections,--wrap=sam_GetBits,--wrap=sam_getUsedBits', '-o', str(binary)] + objects + ['-lm'], check=True)
        os.replace(binary, output / 'bsac_ref')
    print(f'built {output / "bsac_ref"}')


if __name__ == '__main__':
    main()
