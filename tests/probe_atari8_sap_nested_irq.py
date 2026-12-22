#!/usr/bin/env python3
"""Check authored nested timer handlers; optional unchanged original ASAP CPU."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
from sap_nested_irq_fixture import fixture

PINS = {'asap.c': '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72',
        'asap.h': '5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f'}
EXPECTED = [1, 1, 1, 249, 243, 160, 165, 105, 150, 176, 32, 0, 0, 0, 0, 0]

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('native', type=Path)
    parser.add_argument('output', type=Path, help='fresh retained result directory')
    parser.add_argument('--asap', type=Path, help='optional pinned asap.c/asap.h directory')
    parser.add_argument('--irq-reference', type=Path, help='optional C012294 SAP IRQ witness binary')
    args = parser.parse_args()
    native, out = args.native.resolve(strict=True), args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    report = {'finished': False, 'native_sha256': sha(native), 'commands': [], 'rows': [],
              'generator_sha256': sha(Path(__file__).with_name('sap_nested_irq_fixture.py')),
              'checker_sha256': sha(Path(__file__)),
              'scope': '100ms SAP-D two nested timer IRQs, functional RAM/stack/RTI/registers; native PCM/chunks/seek/reset/explicit EOF. No cross-engine PCM or IRQ timing acceptance.'}
    def save():
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    def run(name, command):
        p = subprocess.run(list(map(str, command)), env=env, capture_output=True)
        (out/(name+'.stdout')).write_bytes(p.stdout)
        (out/(name+'.stderr')).write_bytes(p.stderr)
        report['commands'].append({'name': name, 'command': list(map(str, command)), 'exit': p.returncode,
            'stdout_sha256': sha(out/(name+'.stdout')), 'stderr_sha256': sha(out/(name+'.stderr'))})
        save()
        if p.returncode or p.stderr:
            raise RuntimeError(f'{name} failed; see retained output')
        return p.stdout
    save()
    reference = None
    irq_reference = args.irq_reference.resolve(strict=True) if args.irq_reference else None
    if irq_reference:
        report['irq_reference_binary_sha256'] = sha(irq_reference)
    if args.asap:
        external = args.asap.resolve(strict=True)
        for name, digest in PINS.items():
            if sha(external/name) != digest:
                raise ValueError('unreviewed ASAP source: '+name)
        bridge = Path(__file__).with_name('probe_atari8_sap_handler_asap.inc').read_bytes()
        if bridge.count(b'i<8;') != 1:
            raise ValueError('ambiguous RAM observation anchor')
        bridge = bridge.replace(b'i<8;', b'i<16;')
        source = (external/'asap.c').read_bytes()+b'\n'+bridge
        (out/'reference.c').write_bytes(source)
        reference = out/'reference'
        run('reference-build', [os.environ.get('CC', 'cc'), '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-O1', '-g',
            '-fsanitize=address,undefined', '-fno-sanitize=shift-base', '-fno-sanitize-recover=undefined', '-no-pie',
            '-I'+str(external), out/'reference.c', '-lm', '-o', reference])
        report.update(reference_binary_sha256=sha(reference), reference_source_sha256=sha(out/'reference.c'),
                      reference_source_pins=PINS, external_path=str(external))
    for ntsc in (False, True):
        for stereo in (False, True):
            for outer in (0, 1, 3):
                for inner in (0, 1, 3):
                    if outer == inner:
                        continue
                    for divisor in (0, 1):
                        name = f'{int(ntsc)}-{int(stereo)}-{outer}-{inner}-{divisor}'
                        data, loop = fixture(ntsc, stereo, outer, inner, divisor)
                        program = out/(name+'.sap')
                        program.write_bytes(data)
                        n = json.loads(run(name+'-native', [native, program]))
                        values = {'native': n}
                        if reference:
                            values['reference'] = json.loads(run(name+'-reference', [reference, program]))
                        for result in values.values():
                            if result['ram'] != EXPECTED or result['pc'] != loop or [result[k] for k in ('a','x','y','p','sp')] != [90,51,204,32,255]:
                                raise ValueError(name+': nested IRQ state differs')
                        if [n[k] for k in ('outer','inner','rti','outer_sp','inner_sp')] != [1,1,2,252,246] or n['frames'] != 4800 or not n['nonzero'] or not n['observer_PCM_equal']:
                            raise ValueError(name+': nested IRQ witness differs')
                        if reference:
                            r = values['reference']
                            if r['frames'] != 4410 or r['channels'] != (2 if stereo else 1) or r['ntsc'] != ntsc or not r['nonzero']:
                                raise ValueError(name+': incomplete original ASAP execution')
                        if irq_reference:
                            irq = json.loads(run(name+'-irq-reference', [irq_reference, program, '1', 'physical']))
                            if any(irq[k] for k in ('status_bad', 'pad_bad', 'cpu_bad')) or not irq['reference_irq_observed'] or not irq['native_irq_observed'] or not irq['checks'] or not irq['cpu_checks']:
                                raise ValueError(name+': independent IRQ witness differs')
                            values['irq_reference'] = irq
                        report['rows'].append(dict(name=name, ntsc=ntsc, stereo=stereo, outer=outer, inner=inner,
                            divisor=divisor, loop=loop, program_sha256=sha(program), results=values))
                        save()
    if sha(native) != report['native_sha256']:
        raise ValueError('native binary changed')
    if reference and (sha(reference) != report['reference_binary_sha256'] or any(sha(external/n) != h for n,h in PINS.items())):
        raise ValueError('reference changed')
    if irq_reference and sha(irq_reference) != report['irq_reference_binary_sha256']:
        raise ValueError('IRQ reference changed')
    report['finished'] = True
    save()
    print('PASS: 48 nested timer IRQ guests: PAL/NTSC mono/stereo, both divisors, all ordered distinct timer pairs; two IRQs/RTIs and native PCM/seek/reset/EOF'+('; original ASAP final state agrees' if reference else '')+('; independent IRQST/pins agree' if irq_reference else ''))

if __name__ == '__main__':
    main()
