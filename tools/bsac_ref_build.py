#!/usr/bin/env python3
"""Build local BSAC audio and arithmetic-context oracles from an external ISO MPEG-4 Audio VM.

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


def pns_32bit_copy(text):
    old = '  *seed = (1664525L * *seed) + 1013904223L; /* Numerical recipes */\n  return(long)(*seed);'
    new = ('  unsigned int value = (unsigned int)*seed * 1664525u + 1013904223u;\n'
           '  *seed = value <= 2147483647u ? (long)value : (long)value - 4294967296L;\n'
           '  return *seed;')
    anchor = '  static long cur_noise_state;'
    if text.count(old)!=1 or text.count(anchor)!=1:
        raise RuntimeError('reference 32-bit PNS adaptation point changed')
    # VM used signed long arithmetic on a 32-bit target. Express
    # its wrap explicitly on LP64, only in the temporary copy.
    text = text.replace(old,new).replace(anchor,'')
    text = ('static long cur_noise_state;\n'
            'void bsac_ref_pns_seed(unsigned seed) { cur_noise_state = seed; }\n') + text
    return text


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
    tools_dir = Path(__file__).resolve().parent
    sources += [tools_dir / name for name in ('bsac_ref_arith_trace.c', 'bsac_ref_layer_trace.c', 'bsac_ref_spectrum_trace.c')]
    drivers = {'bsac_ref': tools_dir / 'bsac_ref_driver.c',
               'bsac_arith_ref': tools_dir / 'bsac_arith_ref_synthetic.c',
               'bsac_layer_ref': tools_dir / 'bsac_ref_layer_cases.c',
               'bsac_pns_ref': tools_dir / 'bsac_pns_cases.c'}
    for source in sources + list(drivers.values()):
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
            if source.name == 'sam_decode_bsac.c':
                # Preserve the external source. Only this generated build copy
                # gets an observation call, after the reference calculations.
                text = source.read_text(encoding='latin1')
                anchor = '  avail_bit_len = sam_BsNumByte() * 8;'
                if text.count(anchor) != 1:
                    raise RuntimeError('reference layer observation point changed')
                hook = ('  bsac_layer_trace(slayer_size, enc_top_layer+slayer_size, '
                        'target+slayer_size, used_bits, frameLength, flen, layer_reg, '
                        'layer_max_freq, layer_max_cband, layer_max_qband, layer_bit_flush, '
                        'layer_si_maxlen, layer_buf_offset);\n  if (bsac_layer_trace_only()) return;\n')
                declaration = ('extern int bsac_layer_trace_only(void);\nextern void bsac_layer_trace(int,int,int,int,int,int,'
                               'const int*,const int*,const int*,const int*,const int*,const int*,const int*);\n')
                generated = Path(temp) / 'observed_sam_decode_bsac.c'
                generated.write_text(declaration + text.replace(anchor, hook + anchor), encoding='latin1')
                source = generated
            if source.name == 'sam_decoder.c':
                text = source.read_text(encoding='latin1')
                text = pns_32bit_copy(text)
                generated = Path(temp) / 'observed_sam_decoder.c'
                generated.write_text(text,encoding='latin1')
                source = generated
            if source.name == 'sam_decode_frame.c':
                text = source.read_text(encoding='latin1')
                anchor = '    sam_dequantization(target_br,'
                if text.count(anchor) != 1:
                    raise RuntimeError('reference spectrum observation point changed')
                declaration = 'extern void bsac_spectrum_trace(int,int,int,const int*,const int*,const int*,const int*,const int*,const int*,int);\n'
                hook = ('    if (ch==0) bsac_spectrum_trace(nch,maxSfb,num_window_groups,'
                        '&samples[0][0],&scalefactors[0][0],ms_mask,is_info,'
                        '&pns_sfb_flag[0][0],pns_sfb_mode,MAX_SCFAC_BANDS);\n')
                generated = Path(temp) / 'observed_sam_decode_frame.c'
                generated.write_text(declaration + text.replace(anchor, hook + anchor), encoding='latin1')
                source = generated
            subprocess.run(cc + flags + ['-c', str(source), '-o', str(obj)], check=True)
            objects.append(str(obj))
        binaries = []
        wrappers = '-Wl,--gc-sections,--wrap=sam_GetBits,--wrap=sam_getUsedBits,--wrap=sam_initArDecode,--wrap=sam_setArDecode,--wrap=sam_storeArDecode,--wrap=sam_decode_symbol,--wrap=sam_decode_symbol2,--wrap=sam_getbitsfrombuf'
        for name, source in drivers.items():
            obj = Path(temp) / (name + '.o')
            subprocess.run(cc + flags + (['-DBSAC_PNS_REF'] if name == 'bsac_pns_ref' else []) + ['-c', str(source), '-o', str(obj)], check=True)
            binary = Path(temp) / name
            subprocess.run(cc + [wrappers, '-o', str(binary), str(obj)] + objects + ['-lm'], check=True)
            binaries.append((binary, output / name))
        for binary, destination in binaries:
            os.replace(binary, destination)
    print('built ' + ', '.join(str(output / name) for name in drivers))


if __name__ == '__main__':
    main()
