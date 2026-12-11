/* C equivalent of sauti_opus_silk_params.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>
#include <limits.h>

typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define MUL32(a,b) ((i32)((u32)(a)*(u32)(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define LIMIT(a,l1,l2) ((l1)>(l2)?((a)>(l1)?(l1):((a)<(l2)?(l2):(a))):((a)>(l2)?(l2):((a)<(l1)?(l1):(a))))
#define MINI(a,b) ((a)<(b)?(a):(b))
#define MAXI(a,b) ((a)>(b)?(a):(b))
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MAX_FRAMES_PER_PACKET 3
#define RESAMPLER_ORDER_FIR_12 8
#define TYPE_VOICED 2
#define CODE_INDEPENDENTLY 0
#define CODE_CONDITIONALLY 2
#define NLSF_QUANT_MAX_AMPLITUDE 4
#define N_LEVELS_QGAIN 64
#define MAX_DELTA_GAIN_QUANT 36
#define MIN_DELTA_GAIN_QUANT (-4)
#define BWE_AFTER_LOSS_Q16 63570
#define PE_MIN_LAG_MS 2
#define PE_MAX_LAG_MS 18
#define PE_NB_CBKS_STAGE2_EXT 11
#define PE_NB_CBKS_STAGE2_10MS 3
#define PE_NB_CBKS_STAGE3_MAX 34
#define PE_NB_CBKS_STAGE3_10MS 12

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

void sauti_opus_silk_nlsf_decode_asm(i16 *nlsf_q15,const int8_t *indices,const NlsfCb *cb);
void sauti_opus_silk_nlsf_unpack_asm(i16 *ec_ix,uint8_t *pred_q8,const NlsfCb *cb,int cb1_index);
void sauti_opus_silk_nlsf2a_asm(i16 *a_q12,const i16 *nlsf,int d);
void sauti_opus_silk_bwexpander_asm(i16 *ar,int d,i32 chirp_q16);

static i32 silk_log2lin(i32 in){
    i32 out,frac;
    if(in<0)return 0;
    if(in>=3967)return INT32_MAX;
    out=LSHIFT32(1,in>>7);
    frac=in&0x7F;
    if(in<2048)out=ADD32(out,MUL32(out,SMLAWB(frac,SMULBB(frac,128-frac),-174))>>7);
    else out=ADD32(out,MUL32(out>>7,SMLAWB(frac,SMULBB(frac,128-frac),-174)));
    return out;
}

static void gains_dequant(i32 *gain_q16,const int8_t *ind,int8_t *prev_ind,int conditional,int nb_subfr){
    const i32 OFFSET=(2*128)/6+16*128,INV_SCALE_Q16=(65536*(((88-2)*128)/6))/(N_LEVELS_QGAIN-1);
    for(int k=0;k<nb_subfr;k++){
        if(k==0&&!conditional)*prev_ind=(int8_t)MAXI(ind[k],*prev_ind-16);
        else{
            int ind_tmp=ind[k]+MIN_DELTA_GAIN_QUANT;
            int threshold=2*MAX_DELTA_GAIN_QUANT-N_LEVELS_QGAIN+*prev_ind;
            if(ind_tmp>threshold)*prev_ind=(int8_t)(*prev_ind+LSHIFT32(ind_tmp,1)-threshold);
            else *prev_ind=(int8_t)(*prev_ind+ind_tmp);
        }
        *prev_ind=(int8_t)LIMIT(*prev_ind,0,N_LEVELS_QGAIN-1);
        gain_q16[k]=silk_log2lin(MINI(SMULWB(INV_SCALE_Q16,*prev_ind)+OFFSET,3967));
    }
}

static void decode_pitch(i16 lag_index,int8_t contour_index,int *pitch_lags,int fs_khz,int nb_subfr){
    const int8_t *cb;
    int cbk_size;
    if(fs_khz==8){
        if(nb_subfr==MAX_NB_SUBFR){cb=&sauti_silk_cb_lags_stage2[0][0];cbk_size=PE_NB_CBKS_STAGE2_EXT;}
        else{cb=&sauti_silk_cb_lags_stage2_10ms[0][0];cbk_size=PE_NB_CBKS_STAGE2_10MS;}
    }else{
        if(nb_subfr==MAX_NB_SUBFR){cb=&sauti_silk_cb_lags_stage3[0][0];cbk_size=PE_NB_CBKS_STAGE3_MAX;}
        else{cb=&sauti_silk_cb_lags_stage3_10ms[0][0];cbk_size=PE_NB_CBKS_STAGE3_10MS;}
    }
    int min_lag=PE_MIN_LAG_MS*fs_khz,max_lag=PE_MAX_LAG_MS*fs_khz,lag=min_lag+lag_index;
    for(int k=0;k<nb_subfr;k++){
        pitch_lags[k]=lag+cb[k*cbk_size+contour_index];
        pitch_lags[k]=LIMIT(pitch_lags[k],min_lag,max_lag);
    }
}

void sauti_opus_silk_decode_indices_asm(Dec *d,SautiOpusRange *rd,int frame_index,int decode_lbrr,int cond_coding){
    int i,k,ix;
    int decode_absolute_lag,delta_lag;
    i16 ec_ix[MAX_LPC_ORDER];
    uint8_t pred_q8[MAX_LPC_ORDER];
    Indices *x=&d->indices;
    if(decode_lbrr||d->vad_flags[frame_index])ix=sauti_opus_range_icdf(rd,sauti_silk_type_offset_vad_icdf,8)+2;
    else ix=sauti_opus_range_icdf(rd,sauti_silk_type_offset_no_vad_icdf,8);
    x->signal_type=(int8_t)(ix>>1);
    x->quant_offset_type=(int8_t)(ix&1);
    if(cond_coding==CODE_CONDITIONALLY)x->gains[0]=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_delta_gain_icdf,8);
    else{
        x->gains[0]=(int8_t)(sauti_opus_range_icdf(rd,sauti_silk_gain_icdf[x->signal_type],8)<<3);
        x->gains[0]=(int8_t)(x->gains[0]+sauti_opus_range_icdf(rd,sauti_silk_uniform8_icdf,8));
    }
    for(i=1;i<d->nb_subfr;i++)x->gains[i]=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_delta_gain_icdf,8);
    x->nlsf[0]=(int8_t)sauti_opus_range_icdf(rd,&d->nlsf_cb->cb1_icdf[(x->signal_type>>1)*d->nlsf_cb->nvectors],8);
    sauti_opus_silk_nlsf_unpack_asm(ec_ix,pred_q8,d->nlsf_cb,x->nlsf[0]);
    for(i=0;i<d->nlsf_cb->order;i++){
        ix=sauti_opus_range_icdf(rd,&d->nlsf_cb->ec_icdf[ec_ix[i]],8);
        if(ix==0)ix-=sauti_opus_range_icdf(rd,sauti_silk_nlsf_ext_icdf,8);
        else if(ix==2*NLSF_QUANT_MAX_AMPLITUDE)ix+=sauti_opus_range_icdf(rd,sauti_silk_nlsf_ext_icdf,8);
        x->nlsf[i+1]=(int8_t)(ix-NLSF_QUANT_MAX_AMPLITUDE);
    }
    if(d->nb_subfr==MAX_NB_SUBFR)x->nlsf_interp_q2=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_nlsf_interp_icdf,8);
    else x->nlsf_interp_q2=4;
    if(x->signal_type==TYPE_VOICED){
        decode_absolute_lag=1;
        if(cond_coding==CODE_CONDITIONALLY&&d->ec_prev_signal_type==TYPE_VOICED){
            delta_lag=(i16)sauti_opus_range_icdf(rd,sauti_silk_pitch_delta_icdf,8);
            if(delta_lag>0){
                delta_lag-=9;
                x->lag_index=(i16)(d->ec_prev_lag_index+delta_lag);
                decode_absolute_lag=0;
            }
        }
        if(decode_absolute_lag){
            x->lag_index=(i16)((i16)sauti_opus_range_icdf(rd,sauti_silk_pitch_lag_icdf,8)*(d->fs_khz>>1));
            x->lag_index=(i16)(x->lag_index+(i16)sauti_opus_range_icdf(rd,d->pitch_lag_low_bits_icdf,8));
        }
        d->ec_prev_lag_index=x->lag_index;
        x->contour_index=(int8_t)sauti_opus_range_icdf(rd,d->pitch_contour_icdf,8);
        x->per_index=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_ltp_per_index_icdf,8);
        for(k=0;k<d->nb_subfr;k++){
            const uint8_t *tab=x->per_index==0?sauti_silk_ltp_gain_icdf_0:x->per_index==1?sauti_silk_ltp_gain_icdf_1:sauti_silk_ltp_gain_icdf_2;
            x->ltp_index[k]=(int8_t)sauti_opus_range_icdf(rd,tab,8);
        }
        if(cond_coding==CODE_INDEPENDENTLY)x->ltp_scale_index=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_ltpscale_icdf,8);
        else x->ltp_scale_index=0;
    }
    d->ec_prev_signal_type=x->signal_type;
    x->seed=(int8_t)sauti_opus_range_icdf(rd,sauti_silk_uniform4_icdf,8);
}

void sauti_opus_silk_decode_parameters_asm(Dec *d,Ctrl *c,int cond_coding){
    i16 nlsf_q15[MAX_LPC_ORDER],nlsf0_q15[MAX_LPC_ORDER];
    gains_dequant(c->gains_q16,d->indices.gains,&d->last_gain_index,cond_coding==CODE_CONDITIONALLY,d->nb_subfr);
    sauti_opus_silk_nlsf_decode_asm(nlsf_q15,d->indices.nlsf,d->nlsf_cb);
    sauti_opus_silk_nlsf2a_asm(c->pred_coef_q12[1],nlsf_q15,d->lpc_order);
    if(d->first_frame_after_reset==1)d->indices.nlsf_interp_q2=4;
    if(d->indices.nlsf_interp_q2<4){
        for(int i=0;i<d->lpc_order;i++)nlsf0_q15[i]=(i16)(d->prev_nlsf_q15[i]+((d->indices.nlsf_interp_q2*(nlsf_q15[i]-d->prev_nlsf_q15[i]))>>2));
        sauti_opus_silk_nlsf2a_asm(c->pred_coef_q12[0],nlsf0_q15,d->lpc_order);
    }else memcpy(c->pred_coef_q12[0],c->pred_coef_q12[1],(size_t)d->lpc_order*sizeof(i16));
    memcpy(d->prev_nlsf_q15,nlsf_q15,(size_t)d->lpc_order*sizeof(i16));
    if(d->loss_cnt){
        sauti_opus_silk_bwexpander_asm(c->pred_coef_q12[0],d->lpc_order,BWE_AFTER_LOSS_Q16);
        sauti_opus_silk_bwexpander_asm(c->pred_coef_q12[1],d->lpc_order,BWE_AFTER_LOSS_Q16);
    }
    if(d->indices.signal_type==TYPE_VOICED){
        decode_pitch(d->indices.lag_index,d->indices.contour_index,c->pitchl,d->fs_khz,d->nb_subfr);
        const int8_t *cbk=d->indices.per_index==0?&sauti_silk_ltp_vq_0[0][0]:d->indices.per_index==1?&sauti_silk_ltp_vq_1[0][0]:&sauti_silk_ltp_vq_2[0][0];
        for(int k=0;k<d->nb_subfr;k++){
            int ix=d->indices.ltp_index[k];
            for(int i=0;i<LTP_ORDER;i++)c->ltp_coef_q14[k*LTP_ORDER+i]=(i16)LSHIFT32(cbk[ix*LTP_ORDER+i],7);
        }
        c->ltp_scale_q14=sauti_silk_ltpscales_q14[d->indices.ltp_scale_index];
    }else{
        memset(c->pitchl,0,(size_t)d->nb_subfr*sizeof(int));
        memset(c->ltp_coef_q14,0,(size_t)(LTP_ORDER*d->nb_subfr)*sizeof(i16));
        d->indices.per_index=0;
        c->ltp_scale_q14=0;
    }
}
