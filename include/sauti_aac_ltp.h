#ifndef SAUTI_AAC_LTP_H
#define SAUTI_AAC_LTP_H
#include "sauti_aac_syntax.h"
#include "sauti_aac_tns.h"

/* AAC LTP (object type 4, ISO/IEC 14496-3 4.6.6): long-term prediction in the time domain.  The decoder keeps, per channel, its last two frames of output and the windowed second half of
 * the last IMDCT frame (the aliased part not yet complete); a frame with ltp_data takes the signal `lag` samples back, scales it by a gain from the standard's table, windows it like the
 * current frame, transforms it (forward MDCT), runs it through the analysis TNS filter when the frame uses TNS, and adds the result to the dequantised spectrum in the bands flagged in
 * ltp_long_used.  Long windows only; EIGHT_SHORT frames carry no ltp_data.  Time-domain units are those of the decoder (the IMDCT output before the final PCM scaling). */
typedef struct {
    float buf[3072];   /* [0,1024) output two frames ago, [1024,2048) previous output, [2048,3072) previous overlap */
} SautiAacLtpState;

void sauti_aac_ltp_reset(SautiAacLtpState *state);
/* `ics` carries ltp_present / lag / coef / used; `previous_shape` is the window shape of the previous frame (the current one is ics->window_shape).  No-op for frames without ltp_data and
 * for EIGHT_SHORT.  1 = done, 0 = invalid arguments (spectrum unchanged). */
int sauti_aac_ltp_apply(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]);
/* 2001 scalable short-window LTP (4.6.7.3). Object type 4 does not call this: its ltp_data has no short fields.
 * `used[w]` is ltp_short_used. `rel[w]` is the relative lag, from -8 to 7, and 0 when that 4-bit field is absent.
 * The field is an unsigned value minus 8. Each used window is a 256-point MDCT. The first eight scalefactor bands
 * of that window are added. 1 = done, 0 = invalid arguments (spectrum unchanged). */
int sauti_aac_ltp_apply_short(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,const uint8_t used[8],const int8_t rel[8],unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]);
/* 960-line short-window LTP. Each used window is a 240-point MDCT. The read ends
 * `lag` samples before the newest sample of the 960 history in `buf`. The first
 * eight scalefactor bands of that window are added. 1 = done, 0 = invalid
 * arguments (spectrum unchanged). */
int sauti_aac_ltp_apply_short_960(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,const uint8_t used[8],const int8_t rel[8],unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]);
/* 960-line long-window LTP. The 1024 helpers above stay unchanged. The same 3072-sample
 * buffer holds 2112 reconstructed samples and then the 960-sample overlap, so an 11-bit
 * lag still reaches x_rec(-2047). Short windows are not this function. 1 = done, 0 = invalid
 * arguments (spectrum unchanged). */
int sauti_aac_ltp_apply_960(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]);
/* After a 960-line frame: `pcm` is its output, `overlap` the new 960-sample overlap. */
void sauti_aac_ltp_update_960(SautiAacLtpState *state,const float pcm[960],const float overlap[960]);
/* After the frame's synthesis: `pcm` is its output, `overlap` the new overlap (second half of the windowed IMDCT frame). */
void sauti_aac_ltp_update(SautiAacLtpState *state,const float pcm[1024],const float overlap[1024]);
/* The forward MDCT of 2048 windowed samples into 1024 coefficients (decoder units); exposed for tests. */
int sauti_aac_ltp_mdct(const float in[2048],float out[1024]);
#endif
