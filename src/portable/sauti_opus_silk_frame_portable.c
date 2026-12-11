/* C equivalent of sauti_opus_silk_frame.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

typedef int32_t i32;
typedef int16_t i16;
typedef uint32_t u32;
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MIN_LPC_ORDER 10
#define MAX_FRAMES_PER_PACKET 3
#define RESAMPLER_ORDER_FIR_12 8
#define TYPE_NO_VOICE_ACTIVITY 0
#define SHELL_FRAME 16
#define SUB_FRAME_LENGTH_MS 5
#define LTP_MEM_LENGTH_MS 20
#define SAUTI_SILK_DECODE_NORMAL 0
#define SAUTI_SILK_DECODE_LBRR 2

typedef struct {
    i16 nvectors,order,quant_step_q16,inv_quant_step_q6;
    const uint8_t *cb1_nlsf_q8;
    const i16 *cb1_wght_q9;
    const uint8_t *cb1_icdf;
    const uint8_t *pred_q8;
    const uint8_t *ec_sel;
    const uint8_t *ec_icdf;
    const i16 *delta_min_q15;
} NlsfCb;
typedef struct {
    int8_t gains[MAX_NB_SUBFR];
    int8_t ltp_index[MAX_NB_SUBFR];
    int8_t nlsf[MAX_LPC_ORDER+1];
    i16 lag_index;
    int8_t contour_index,signal_type,quant_offset_type,nlsf_interp_q2,per_index,ltp_scale_index,seed;
} Indices;
typedef struct {
    i32 pitchl_q8;
    i16 ltp_coef_q14[LTP_ORDER];
    i16 prev_lpc_q12[MAX_LPC_ORDER];
    int last_frame_lost;
    i32 rand_seed;
    i16 rand_scale_q14;
    i32 conc_energy;
    int conc_energy_shift;
    i16 prev_ltp_scale_q14;
    i32 prev_gain_q16[2];
    int fs_khz,nb_subfr,subfr_length;
} Plc;
typedef struct {
    i32 exc_buf_q14[MAX_FRAME_LENGTH];
    i16 smth_nlsf_q15[MAX_LPC_ORDER];
    i32 synth_state[MAX_LPC_ORDER];
    i32 smth_gain_q16;
    i32 rand_seed;
    int fs_khz;
} Cng;
typedef struct {
    i32 s_iir[6];
    i16 s_fir[RESAMPLER_ORDER_FIR_12];
    i16 delay_buf[48];
    i32 batch_size;
    i32 inv_ratio_q16;
    int fs_in_khz,fs_out_khz,input_delay;
} Resampler;
typedef struct {
    i32 prev_gain_q16;
    i32 exc_q14[MAX_FRAME_LENGTH];
    i32 slpc_q14_buf[MAX_LPC_ORDER];
    i16 out_buf[MAX_FRAME_LENGTH+2*MAX_SUB_FRAME_LENGTH];
    int lag_prev;
    int8_t last_gain_index;
    int fs_khz;
    i32 fs_api_hz;
    int nb_subfr,frame_length,subfr_length,ltp_mem_length,lpc_order;
    i16 prev_nlsf_q15[MAX_LPC_ORDER];
    int first_frame_after_reset;
    const uint8_t *pitch_lag_low_bits_icdf,*pitch_contour_icdf;
    int frames_decoded,frames_per_packet;
    int ec_prev_signal_type;
    i16 ec_prev_lag_index;
    int vad_flags[MAX_FRAMES_PER_PACKET];
    int lbrr_flag;
    int lbrr_flags[MAX_FRAMES_PER_PACKET];
    Resampler resampler;
    const NlsfCb *nlsf_cb;
    Indices indices;
    Cng cng;
    int loss_cnt,prev_signal_type;
    Plc plc;
} Dec;
typedef struct {
    int pitchl[MAX_NB_SUBFR];
    i32 gains_q16[MAX_NB_SUBFR];
    i16 pred_coef_q12[2][MAX_LPC_ORDER];
    i16 ltp_coef_q14[LTP_ORDER*MAX_NB_SUBFR];
    int ltp_scale_q14;
} Ctrl;

void sauti_opus_silk_decode_indices_asm(Dec *d,SautiOpusRange *rd,int frame_index,int decode_lbrr,int cond_coding);
void sauti_opus_silk_decode_pulses_asm(SautiOpusRange *rd,i16 *pulses,int signal_type,int quant_offset_type,int frame_length);
void sauti_opus_silk_decode_parameters_asm(Dec *d,Ctrl *c,int cond_coding);
void sauti_opus_silk_decode_core_asm(Dec *d,Ctrl *c,i16 *xq,const i16 *pulses);
void sauti_opus_silk_plc_asm(Dec *d,Ctrl *c,i16 *frame,int lost);
void sauti_opus_silk_plc_reset_asm(Dec *d);
void sauti_opus_silk_plc_glue_frames_asm(Dec *d,i16 *frame,int length);
void sauti_opus_silk_cng_asm(Dec *d,Ctrl *c,i16 *frame,int length);
void sauti_opus_silk_cng_reset_asm(Dec *d);
int sauti_opus_silk_resampler_init_asm(Resampler *S,int fs_in_hz);

static const NlsfCb CB_NB_MB={32,10,11796,356,sauti_silk_nlsf_cb1_nbmb_q8,sauti_silk_nlsf_cb1_nbmb_wght_q9,sauti_silk_nlsf_cb1_nbmb_icdf,sauti_silk_nlsf_pred_nbmb_q8,
                              sauti_silk_nlsf_cb2_nbmb_select,sauti_silk_nlsf_cb2_nbmb_icdf,sauti_silk_nlsf_delta_min_nbmb_q15};
static const NlsfCb CB_WB={32,16,9830,427,sauti_silk_nlsf_cb1_wb_q8,sauti_silk_nlsf_cb1_wb_wght_q9,sauti_silk_nlsf_cb1_wb_icdf,sauti_silk_nlsf_pred_wb_q8,
                           sauti_silk_nlsf_cb2_wb_select,sauti_silk_nlsf_cb2_wb_icdf,sauti_silk_nlsf_delta_min_wb_q15};

void sauti_opus_silk_dec_reset_asm(Dec *d){
    memset(d,0,sizeof(*d));
    d->first_frame_after_reset=1;
    d->prev_gain_q16=65536;
    sauti_opus_silk_cng_reset_asm(d);
    sauti_opus_silk_plc_reset_asm(d);
}

int sauti_opus_silk_set_fs_asm(Dec *d,int fs_khz,i32 fs_api_hz){
    int frame_length;
    d->subfr_length=SUB_FRAME_LENGTH_MS*fs_khz;
    frame_length=d->nb_subfr*d->subfr_length;
    if(d->fs_khz!=fs_khz||d->fs_api_hz!=fs_api_hz){
        if(!sauti_opus_silk_resampler_init_asm(&d->resampler,fs_khz*1000))return 0;
        d->fs_api_hz=fs_api_hz;
    }
    if(d->fs_khz!=fs_khz||frame_length!=d->frame_length){
        if(fs_khz==8)d->pitch_contour_icdf=d->nb_subfr==MAX_NB_SUBFR?sauti_silk_pitch_contour_nb_icdf:sauti_silk_pitch_contour_10ms_nb_icdf;
        else d->pitch_contour_icdf=d->nb_subfr==MAX_NB_SUBFR?sauti_silk_pitch_contour_icdf:sauti_silk_pitch_contour_10ms_icdf;
        if(d->fs_khz!=fs_khz){
            d->ltp_mem_length=LTP_MEM_LENGTH_MS*fs_khz;
            if(fs_khz==8||fs_khz==12){d->lpc_order=MIN_LPC_ORDER;d->nlsf_cb=&CB_NB_MB;}
            else{d->lpc_order=MAX_LPC_ORDER;d->nlsf_cb=&CB_WB;}
            d->pitch_lag_low_bits_icdf=fs_khz==16?sauti_silk_uniform8_icdf:fs_khz==12?sauti_silk_uniform6_icdf:sauti_silk_uniform4_icdf;
            d->first_frame_after_reset=1;
            d->lag_prev=100;
            d->last_gain_index=10;
            d->prev_signal_type=TYPE_NO_VOICE_ACTIVITY;
            memset(d->out_buf,0,sizeof(d->out_buf));
            memset(d->slpc_q14_buf,0,sizeof(d->slpc_q14_buf));
        }
        d->fs_khz=fs_khz;
        d->frame_length=frame_length;
    }
    return 1;
}

void sauti_opus_silk_decode_frame_asm(Dec *d,SautiOpusRange *rd,i16 *out,int lost_flag,int cond_coding){
    Ctrl c;
    int L=d->frame_length,mv_len;
    memset(&c,0,sizeof(c));
    if(lost_flag==SAUTI_SILK_DECODE_NORMAL||(lost_flag==SAUTI_SILK_DECODE_LBRR&&d->lbrr_flags[d->frames_decoded]==1)){
        i16 pulses[(MAX_FRAME_LENGTH+SHELL_FRAME-1)&~(SHELL_FRAME-1)];
        sauti_opus_silk_decode_indices_asm(d,rd,d->frames_decoded,lost_flag,cond_coding);
        sauti_opus_silk_decode_pulses_asm(rd,pulses,d->indices.signal_type,d->indices.quant_offset_type,d->frame_length);
        sauti_opus_silk_decode_parameters_asm(d,&c,cond_coding);
        sauti_opus_silk_decode_core_asm(d,&c,out,pulses);
        mv_len=d->ltp_mem_length-d->frame_length;
        memmove(d->out_buf,&d->out_buf[d->frame_length],(size_t)mv_len*sizeof(i16));
        memcpy(&d->out_buf[mv_len],out,(size_t)d->frame_length*sizeof(i16));
        sauti_opus_silk_plc_asm(d,&c,out,0);
        d->loss_cnt=0;
        d->prev_signal_type=d->indices.signal_type;
        d->first_frame_after_reset=0;
    }else{
        sauti_opus_silk_plc_asm(d,&c,out,1);
        mv_len=d->ltp_mem_length-d->frame_length;
        memmove(d->out_buf,&d->out_buf[d->frame_length],(size_t)mv_len*sizeof(i16));
        memcpy(&d->out_buf[mv_len],out,(size_t)d->frame_length*sizeof(i16));
    }
    sauti_opus_silk_cng_asm(d,&c,out,L);
    sauti_opus_silk_plc_glue_frames_asm(d,out,L);
    d->lag_prev=c.pitchl[d->nb_subfr-1];
}
