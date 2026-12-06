#!/usr/bin/env python3
"""Build a test-only AudioVM AL oracle from an external, unmodified ISO VM."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('reference', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--descriptor', action='store_true', help='build the OLD_DESCRIPTORS parser oracle')
p.add_argument('--ep-config', action='store_true', help='build the EP configuration oracle')
p.add_argument('--esc', action='store_true', help='build the bit-accurate ESC concatenation oracle')
a = p.parse_args()
if sum((a.esc, a.descriptor, a.ep_config)) > 1:
    p.error('--esc, --descriptor and --ep-config are mutually exclusive')
root = a.reference.resolve()
sources = [Path(__file__).with_name('bsac_ep_config_ref.c' if a.ep_config else 'bsac_esc_join_cases.c' if a.esc else 'bsac_vm_descriptor_ref.c' if a.descriptor else 'bsac_vm_transport_ref.c')]
sources += [root / 'src_frame' / (name + '.c') for name in (('bitstream', 'common_m4a') if a.esc else ('flex_mux', 'bitstream', 'common_m4a'))]
for source in sources:
    if not source.is_file():
        p.error(f'missing reference source: {source}')
a.output.parent.mkdir(parents=True, exist_ok=True)
command = shlex.split(os.environ.get('CC', 'cc'))
command += ['-std=gnu99', '-fcommon', '-O1', '-ffunction-sections', '-fdata-sections', '-DVERSION2']
if a.ep_config:
    command += ['-DCT_SBR']
if a.descriptor:
    command += ['-DOLD_DESCRIPTORS']
for directory in sorted({str(h.parent) for h in root.rglob('*.h')}):
    command += ['-I', directory]
subprocess.run(command + [str(s) for s in sources] + ['-Wl,--gc-sections', '-lm', '-o', str(a.output)], check=True)
