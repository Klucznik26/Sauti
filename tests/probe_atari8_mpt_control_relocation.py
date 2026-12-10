#!/usr/bin/env python3
"""Verify native PLAY control timing over all 256 original-player code phases.

Requires external original mpt.asx and xasm; neither is bundled. Only its ORG
is changed in a temporary copy. The compiled oracle executes original control
code and compares native prefix cycles, value/state and PCM after every call.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from probe_atari8_mpt_sequence_reference import envelope_fixture, fixture


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('probe',type=Path)
    p.add_argument('source',type=Path)
    p.add_argument('--xasm',default='xasm')
    args = p.parse_args()
    source = args.source.read_text()
    pattern = r'(?mi)^\s*org\s+\$0500\s*$'
    if len(re.findall(pattern,source)) != 1:
        p.error('expected one original ORG $0500')
    cases = calls = cycles = 0
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-control-reloc-') as name:
        root = Path(name); assembly = root/'mpt.asx'; binary = root/'mpt.obx'; labels = root/'mpt.labels'
        modules = [envelope_fixture(12345,stop=True), envelope_fixture(12345,switch=True),
                   fixture(3,2,12,crossed=True), fixture(64,6,13,padded=True,gap=True)]
        paths = []
        for i,data in enumerate(modules):
            path = root/f'case-{i}.mpt'; path.write_bytes(data); paths.append(path)
        for phase in range(256):
            assembly.write_text(re.sub(pattern,f' org ${0x500+phase:04X}',source))
            subprocess.run([args.xasm,str(assembly),'-q','-o',str(binary),'-t',str(labels)],check=True,capture_output=True)
            for i,path in enumerate(paths):
                result = subprocess.run([str(args.probe.resolve()),str(binary),str(labels),
                                         'mpt' if i%2==0 else 'mpd',str(path),'32'],capture_output=True,text=True)
                if result.returncode:
                    raise SystemExit(f'phase={phase:02x} case={i}:\n{result.stdout}{result.stderr}')
                match = re.search(r'native MPT/MPD control prefix: (\d+) calls / (\d+) cycles',result.stdout)
                if not match:
                    raise SystemExit(f'missing native control timing check:\n{result.stdout}')
                if 'PASS: native MPT/MPD instrument clock:' not in result.stdout:
                    raise SystemExit(f'missing native instrument timing check:\n{result.stdout}')
                if 'PASS: native MPT/MPD PLAY PCM:' not in result.stdout:
                    raise SystemExit(f'missing native PLAY PCM/RANDOM check:\n{result.stdout}')
                if 'MPT_ENGINE_PCM_REFRESH' in os.environ and 'PASS: native MPT/MPD refresh clock:' not in result.stdout:
                    raise SystemExit(f'missing native refresh timing check:\n{result.stdout}')
                calls += int(match.group(1)); cycles += int(match.group(2)); cases += 1
    print(f'PASS: original MPT/MPD control relocation: {cases} cases / {calls} calls / {cycles} prefix cycles, '
          'all 256 code phases, STOP, instrument switching, order jumps and padded tracks')


if __name__ == '__main__':
    main()
