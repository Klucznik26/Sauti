#!/usr/bin/env python3
"""Generates the constant tables of the Opus decoder (src/decoders/modern/opus/sauti_opus_tables.c) from the sources of libopus 1.5.2 (BSD-3-Clause, see licenses/OPUS-BSD-3-Clause.txt and
docs/POCHODZENIE_DANYCH.md).  Only data are taken over, never code: each table is looked up by its name in the named file.

usage: gen_opus_tables.py <libopus source dir> <output .c> <output .h>"""
import re, sys

SRC = sys.argv[1]
# (file below the source dir, name in libopus, C type, own name, number of dimensions as a tuple)
TABLES = [
    ("celt/quant_bands.c", "eMeans", "float", "sauti_opus_emeans"),
    ("celt/quant_bands.c", "e_prob_model", "uint8_t", "sauti_opus_e_prob_model"),
    ("celt/modes.c", "eband5ms", "int16_t", "sauti_opus_eband5ms"),
    ("celt/modes.c", "band_allocation", "uint8_t", "sauti_opus_band_allocation"),
    ("celt/static_modes_float.h", "logN400", "int16_t", "sauti_opus_logn400"),
    ("celt/static_modes_float.h", "cache_index50", "int16_t", "sauti_opus_cache_index"),
    ("celt/static_modes_float.h", "cache_bits50", "uint8_t", "sauti_opus_cache_bits"),
    ("celt/static_modes_float.h", "cache_caps50", "uint8_t", "sauti_opus_cache_caps"),
    ("celt/rate.c", "LOG2_FRAC_TABLE", "uint8_t", "sauti_opus_log2_frac"),
    ("celt/celt.c", "tf_select_table", "int8_t", "sauti_opus_tf_select"),
    ("celt/bands.c", "ordery_table", "int", "sauti_opus_ordery"),
    ("celt/celt.h", "trim_icdf", "uint8_t", "sauti_opus_trim_icdf"),
    ("celt/celt.h", "spread_icdf", "uint8_t", "sauti_opus_spread_icdf"),
]
SILK = "silk/"
TABLES += [
    (SILK + "tables_other.c", "silk_type_offset_VAD_iCDF", "uint8_t", "sauti_silk_type_offset_vad_icdf"),
    (SILK + "tables_other.c", "silk_type_offset_no_VAD_iCDF", "uint8_t", "sauti_silk_type_offset_no_vad_icdf"),
    (SILK + "tables_gain.c", "silk_gain_iCDF", "uint8_t", "sauti_silk_gain_icdf"),
    (SILK + "tables_gain.c", "silk_delta_gain_iCDF", "uint8_t", "sauti_silk_delta_gain_icdf"),
    (SILK + "tables_other.c", "silk_uniform3_iCDF", "uint8_t", "sauti_silk_uniform3_icdf"),
    (SILK + "tables_other.c", "silk_uniform4_iCDF", "uint8_t", "sauti_silk_uniform4_icdf"),
    (SILK + "tables_other.c", "silk_uniform5_iCDF", "uint8_t", "sauti_silk_uniform5_icdf"),
    (SILK + "tables_other.c", "silk_uniform6_iCDF", "uint8_t", "sauti_silk_uniform6_icdf"),
    (SILK + "tables_other.c", "silk_uniform8_iCDF", "uint8_t", "sauti_silk_uniform8_icdf"),
    (SILK + "tables_other.c", "silk_NLSF_EXT_iCDF", "uint8_t", "sauti_silk_nlsf_ext_icdf"),
    (SILK + "tables_other.c", "silk_NLSF_interpolation_factor_iCDF", "uint8_t", "sauti_silk_nlsf_interp_icdf"),
    (SILK + "tables_other.c", "silk_LBRR_flags_2_iCDF", "uint8_t", "sauti_silk_lbrr_flags2_icdf"),
    (SILK + "tables_other.c", "silk_LBRR_flags_3_iCDF", "uint8_t", "sauti_silk_lbrr_flags3_icdf"),
    (SILK + "tables_other.c", "silk_lsb_iCDF", "uint8_t", "sauti_silk_lsb_icdf"),
    (SILK + "tables_other.c", "silk_LTPscale_iCDF", "uint8_t", "sauti_silk_ltpscale_icdf"),
    (SILK + "tables_other.c", "silk_LTPScales_table_Q14", "int16_t", "sauti_silk_ltpscales_q14"),
    (SILK + "tables_other.c", "silk_Quantization_Offsets_Q10", "int16_t", "sauti_silk_quant_offsets_q10"),
    (SILK + "tables_other.c", "silk_stereo_pred_quant_Q13", "int16_t", "sauti_silk_stereo_pred_quant_q13"),
    (SILK + "tables_other.c", "silk_stereo_pred_joint_iCDF", "uint8_t", "sauti_silk_stereo_pred_joint_icdf"),
    (SILK + "tables_other.c", "silk_stereo_only_code_mid_iCDF", "uint8_t", "sauti_silk_stereo_only_mid_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_lag_iCDF", "uint8_t", "sauti_silk_pitch_lag_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_delta_iCDF", "uint8_t", "sauti_silk_pitch_delta_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_contour_iCDF", "uint8_t", "sauti_silk_pitch_contour_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_contour_NB_iCDF", "uint8_t", "sauti_silk_pitch_contour_nb_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_contour_10_ms_iCDF", "uint8_t", "sauti_silk_pitch_contour_10ms_icdf"),
    (SILK + "tables_pitch_lag.c", "silk_pitch_contour_10_ms_NB_iCDF", "uint8_t", "sauti_silk_pitch_contour_10ms_nb_icdf"),
    (SILK + "pitch_est_tables.c", "silk_CB_lags_stage2", "int8_t", "sauti_silk_cb_lags_stage2"),
    (SILK + "pitch_est_tables.c", "silk_CB_lags_stage3", "int8_t", "sauti_silk_cb_lags_stage3"),
    (SILK + "pitch_est_tables.c", "silk_CB_lags_stage2_10_ms", "int8_t", "sauti_silk_cb_lags_stage2_10ms"),
    (SILK + "pitch_est_tables.c", "silk_CB_lags_stage3_10_ms", "int8_t", "sauti_silk_cb_lags_stage3_10ms"),
    (SILK + "tables_LTP.c", "silk_LTP_per_index_iCDF", "uint8_t", "sauti_silk_ltp_per_index_icdf"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_iCDF_0", "uint8_t", "sauti_silk_ltp_gain_icdf_0"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_iCDF_1", "uint8_t", "sauti_silk_ltp_gain_icdf_1"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_iCDF_2", "uint8_t", "sauti_silk_ltp_gain_icdf_2"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_vq_0", "int8_t", "sauti_silk_ltp_vq_0"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_vq_1", "int8_t", "sauti_silk_ltp_vq_1"),
    (SILK + "tables_LTP.c", "silk_LTP_gain_vq_2", "int8_t", "sauti_silk_ltp_vq_2"),
    (SILK + "tables_pulses_per_block.c", "silk_pulses_per_block_iCDF", "uint8_t", "sauti_silk_pulses_per_block_icdf"),
    (SILK + "tables_pulses_per_block.c", "silk_rate_levels_iCDF", "uint8_t", "sauti_silk_rate_levels_icdf"),
    (SILK + "tables_pulses_per_block.c", "silk_shell_code_table0", "uint8_t", "sauti_silk_shell_code_table0"),
    (SILK + "tables_pulses_per_block.c", "silk_shell_code_table1", "uint8_t", "sauti_silk_shell_code_table1"),
    (SILK + "tables_pulses_per_block.c", "silk_shell_code_table2", "uint8_t", "sauti_silk_shell_code_table2"),
    (SILK + "tables_pulses_per_block.c", "silk_shell_code_table3", "uint8_t", "sauti_silk_shell_code_table3"),
    (SILK + "tables_pulses_per_block.c", "silk_shell_code_table_offsets", "uint8_t", "sauti_silk_shell_code_table_offsets"),
    (SILK + "tables_pulses_per_block.c", "silk_sign_iCDF", "uint8_t", "sauti_silk_sign_icdf"),
    (SILK + "table_LSF_cos.c", "silk_LSFCosTab_FIX_Q12", "int16_t", "sauti_silk_lsf_cos_tab_q12"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_CB1_NB_MB_Q8", "uint8_t", "sauti_silk_nlsf_cb1_nbmb_q8"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_CB1_Wght_Q9", "int16_t", "sauti_silk_nlsf_cb1_nbmb_wght_q9"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_CB1_iCDF_NB_MB", "uint8_t", "sauti_silk_nlsf_cb1_nbmb_icdf"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_CB2_SELECT_NB_MB", "uint8_t", "sauti_silk_nlsf_cb2_nbmb_select"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_CB2_iCDF_NB_MB", "uint8_t", "sauti_silk_nlsf_cb2_nbmb_icdf"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_PRED_NB_MB_Q8", "uint8_t", "sauti_silk_nlsf_pred_nbmb_q8"),
    (SILK + "tables_NLSF_CB_NB_MB.c", "silk_NLSF_DELTA_MIN_NB_MB_Q15", "int16_t", "sauti_silk_nlsf_delta_min_nbmb_q15"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_CB1_WB_Q8", "uint8_t", "sauti_silk_nlsf_cb1_wb_q8"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_CB1_WB_Wght_Q9", "int16_t", "sauti_silk_nlsf_cb1_wb_wght_q9"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_CB1_iCDF_WB", "uint8_t", "sauti_silk_nlsf_cb1_wb_icdf"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_CB2_SELECT_WB", "uint8_t", "sauti_silk_nlsf_cb2_wb_select"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_CB2_iCDF_WB", "uint8_t", "sauti_silk_nlsf_cb2_wb_icdf"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_PRED_WB_Q8", "uint8_t", "sauti_silk_nlsf_pred_wb_q8"),
    (SILK + "tables_NLSF_CB_WB.c", "silk_NLSF_DELTA_MIN_WB_Q15", "int16_t", "sauti_silk_nlsf_delta_min_wb_q15"),
    (SILK + "resampler_rom.c", "silk_resampler_frac_FIR_12", "int16_t", "sauti_silk_resampler_frac_fir12"),
    (SILK + "resampler.c", "delay_matrix_dec", "int8_t", "sauti_silk_resampler_delay_dec"),
]

# constants of silk/define.h that appear in initialisers
MACROS = {"OFFSET_VL_Q10": "32", "OFFSET_VH_Q10": "100", "OFFSET_UVL_Q10": "100", "OFFSET_UVH_Q10": "240"}

def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)

def find(path, name):
    text = strip_comments(open(f"{SRC}/{path}").read())
    ms = list(re.finditer(r"\b" + re.escape(name) + r"\s*((?:\[[^\]]*\]\s*)+)=\s*\{", text))
    m = ms[-1] if ms else None   # the float variant follows the fixed point one where both exist
    if not m:
        raise SystemExit(f"table {name} not found in {path}")
    i = m.end() - 1
    depth = 0
    for j in range(i, len(text)):
        if text[j] == "{": depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0: break
    body = text[i:j + 1]
    values = re.findall(r"-?\d+\.\d*(?:[eE][-+]?\d+)?f?|-?\d+", body)
    dims = []
    # dimensions from the nesting of the initialiser
    def shape(b):
        b = b.strip()
        assert b[0] == "{"
        inner = b[1:-1].strip()
        parts, d, cur = [], 0, ""
        for ch in inner:
            if ch == "{": d += 1
            if ch == "}": d -= 1
            if ch == "," and d == 0:
                parts.append(cur); cur = ""
            else: cur += ch
        if cur.strip(): parts.append(cur)
        if parts and parts[0].strip().startswith("{"):
            return [len(parts)] + shape(parts[0])
        return [len(parts)]
    for k, v in MACROS.items():
        body = re.sub(r"\b" + k + r"\b", v, body)
    return shape(body), values, re.sub(r"\s+", " ", body)

out_c = ["/* Generated by tools/gen_opus_tables.py from libopus 1.5.2 (Copyright (c) 2001-2011 Xiph.Org, Skype Limited, Octasic, Jean-Marc Valin, Timothy B. Terriberry, CSIRO,",
         " * Gregory Maxwell, Mark Borgerding, Erik de Castro Lopo; Copyright (c) 2006-2011 Skype Limited; BSD-3-Clause, see licenses/OPUS-BSD-3-Clause.txt).  Data only.  Do not edit. */",
         '#include "sauti_opus_tables.h"', ""]
out_h = ["#ifndef SAUTI_OPUS_TABLES_H", "#define SAUTI_OPUS_TABLES_H",
         "/* Generated by tools/gen_opus_tables.py: constant tables of the Opus decoder taken from libopus 1.5.2 (BSD-3-Clause, see licenses/OPUS-BSD-3-Clause.txt). */",
         "#include <stdint.h>", ""]
for path, name, ctype, own in TABLES:
    dims, vals, body = find(path, name)
    dstr = "".join(f"[{d}]" for d in dims)
    isf = ctype == "float"
    vs = [v if (isf or "." not in v) else v for v in vals]
    flat = ", ".join(vs)
    words = body.replace(",", ", ").replace("  ", " ").split(" ")
    lines, cur = [], "  "
    for w in words:
        if not w: continue
        if len(cur) + len(w) > 150:
            lines.append(cur.rstrip()); cur = "  "
        cur += w + " "
    lines.append(cur.rstrip())
    lines = [l.replace("{ ", "{").replace(" }", "}") for l in lines]
    out_h.append(f"extern const {ctype} {own}{dstr};")
    out_c.append(f"/* {name} ({path}) */")
    out_c.append(f"const {ctype} {own}{dstr}=")
    out_c.extend(lines)
    out_c[-0:] = out_c[-0:]
    out_c.append(";")
    out_c.append("")
out_h += ["", "#endif", ""]
open(sys.argv[2], "w").write("\n".join(out_c))
open(sys.argv[3], "w").write("\n".join(out_h))
