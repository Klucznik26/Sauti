/* C equivalent of sauti_opus_silk_decode.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

typedef int32_t i32;
typedef int16_t i16;
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MAX_FRAMES_PER_PACKET 3
#define RESAMPLER_ORDER_FIR_12 8
#define TYPE_NO_VOICE_ACTIVITY 0
#define SHELL_FRAME 16
#define CODE_INDEPENDENTLY 0
#define CODE_INDEPENDENTLY_NO_LTP_SCALING 1
#define CODE_CONDITIONALLY 2
#define SAUTI_SILK_DECODE_NORMAL 0
#define SAUTI_SILK_PACKET_LOST 1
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
    SautiOpusMem mem;
    int has_mem;
    Dec ch[2];
    i16 pred_prev_q13[2],s_mid[2],s_side[2];
    int channels_api,channels_internal,prev_decode_only_middle;
} Silk;
typedef struct {
    int channels_api,channels_internal,internal_rate_hz,payload_ms;
} SautiSilkControl;

void sauti_opus_silk_dec_reset_asm(Dec *d);
int sauti_opus_silk_set_fs_asm(Dec *d,int fs_khz,i32 fs_api_hz);
void sauti_opus_silk_decode_frame_asm(Dec *d,SautiOpusRange *rd,i16 *out,int lost_flag,int cond_coding);
void sauti_opus_silk_decode_indices_asm(Dec *d,SautiOpusRange *rd,int frame_index,int decode_lbrr,int cond_coding);
void sauti_opus_silk_decode_pulses_asm(SautiOpusRange *rd,i16 *pulses,int signal_type,int quant_offset_type,int frame_length);
void sauti_opus_silk_stereo_decode_pred_asm(SautiOpusRange *rd,i32 *pred_q13);
void sauti_opus_silk_stereo_ms_to_lr_asm(i16 *pred_prev_q13,i16 *x1,i16 *x2,const i32 *pred_q13,int fs_khz,int frame_length);
void sauti_opus_silk_resample_asm(Resampler *S,i16 *out,const i16 *in,i32 inLen);

void sauti_opus_silk_reset_asm(Silk *s){
    for(int n=0;n<2;n++)sauti_opus_silk_dec_reset_asm(&s->ch[n]);
    memset(s->pred_prev_q13,0,sizeof(s->pred_prev_q13));
    memset(s->s_mid,0,sizeof(s->s_mid));
    memset(s->s_side,0,sizeof(s->s_side));
    s->prev_decode_only_middle=0;
    s->channels_api=s->channels_internal=0;
}

Silk *sauti_opus_silk_new_asm(const SautiOpusMem *mem){
    Silk *s=sauti_opus_mem_zalloc(mem,sizeof(*s));
    if(!s)return NULL;
    if(mem){s->mem=*mem;s->has_mem=1;}
    sauti_opus_silk_reset_asm(s);
    return s;
}

void sauti_opus_silk_free_asm(Silk *s){
    if(!s)return;
    SautiOpusMem m=s->mem;
    int hm=s->has_mem;
    sauti_opus_mem_free(hm?&m:NULL,s);
}

int sauti_opus_silk_decode_asm(Silk *s,const SautiSilkControl *ctl,int lost_flag,int new_packet,SautiOpusRange *rd,i16 *pcm,int *samples){
    int n,i,decode_only_middle=0,has_side,stereo_to_mono,nch=ctl->channels_internal;
    i32 ms_pred_q13[2]={0,0},ns_dec=0;
    Dec *ch=s->ch;
    i16 tmp_store[2][MAX_FRAME_LENGTH+2];
    i16 *tmp[2]={tmp_store[0],tmp_store[1]};
    i16 out2[960];
    if(nch<1||nch>2||ctl->channels_api<1||ctl->channels_api>2)return 0;
    if(new_packet)for(n=0;n<nch;n++)ch[n].frames_decoded=0;
    if(nch>s->channels_internal)sauti_opus_silk_dec_reset_asm(&ch[1]);
    stereo_to_mono=nch==1&&s->channels_internal==2&&ctl->internal_rate_hz==1000*ch[0].fs_khz;
    if(ch[0].frames_decoded==0){
        for(n=0;n<nch;n++){
            int fs_khz_dec;
            switch(ctl->payload_ms){
            case 0:case 10:ch[n].frames_per_packet=1;ch[n].nb_subfr=2;break;
            case 20:ch[n].frames_per_packet=1;ch[n].nb_subfr=4;break;
            case 40:ch[n].frames_per_packet=2;ch[n].nb_subfr=4;break;
            case 60:ch[n].frames_per_packet=3;ch[n].nb_subfr=4;break;
            default:return 0;
            }
            fs_khz_dec=(ctl->internal_rate_hz>>10)+1;
            if(fs_khz_dec!=8&&fs_khz_dec!=12&&fs_khz_dec!=16)return 0;
            if(!sauti_opus_silk_set_fs_asm(&ch[n],fs_khz_dec,48000))return 0;
        }
    }
    if(ctl->channels_api==2&&nch==2&&(s->channels_api==1||s->channels_internal==1)){
        memset(s->pred_prev_q13,0,sizeof(s->pred_prev_q13));
        memset(s->s_side,0,sizeof(s->s_side));
        ch[1].resampler=ch[0].resampler;
    }
    s->channels_api=ctl->channels_api;
    s->channels_internal=nch;
    if(lost_flag!=SAUTI_SILK_PACKET_LOST&&ch[0].frames_decoded==0){
        for(n=0;n<nch;n++){
            for(i=0;i<ch[n].frames_per_packet;i++)ch[n].vad_flags[i]=sauti_opus_range_bit_logp(rd,1);
            ch[n].lbrr_flag=sauti_opus_range_bit_logp(rd,1);
        }
        for(n=0;n<nch;n++){
            memset(ch[n].lbrr_flags,0,sizeof(ch[n].lbrr_flags));
            if(ch[n].lbrr_flag){
                if(ch[n].frames_per_packet==1)ch[n].lbrr_flags[0]=1;
                else{
                    int sym=sauti_opus_range_icdf(rd,ch[n].frames_per_packet==2?sauti_silk_lbrr_flags2_icdf:sauti_silk_lbrr_flags3_icdf,8)+1;
                    for(i=0;i<ch[n].frames_per_packet;i++)ch[n].lbrr_flags[i]=(sym>>i)&1;
                }
            }
        }
        if(lost_flag==SAUTI_SILK_DECODE_NORMAL){
            for(i=0;i<ch[0].frames_per_packet;i++){
                for(n=0;n<nch;n++){
                    if(ch[n].lbrr_flags[i]){
                        i16 pulses[MAX_FRAME_LENGTH+SHELL_FRAME];
                        int cond;
                        if(nch==2&&n==0){
                            sauti_opus_silk_stereo_decode_pred_asm(rd,ms_pred_q13);
                            if(ch[1].lbrr_flags[i]==0)decode_only_middle=sauti_opus_range_icdf(rd,sauti_silk_stereo_only_mid_icdf,8);
                        }
                        cond=(i>0&&ch[n].lbrr_flags[i-1])?CODE_CONDITIONALLY:CODE_INDEPENDENTLY;
                        sauti_opus_silk_decode_indices_asm(&ch[n],rd,i,1,cond);
                        sauti_opus_silk_decode_pulses_asm(rd,pulses,ch[n].indices.signal_type,ch[n].indices.quant_offset_type,ch[n].frame_length);
                    }
                }
            }
        }
    }
    if(nch==2){
        if(lost_flag==SAUTI_SILK_DECODE_NORMAL||(lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[0].lbrr_flags[ch[0].frames_decoded]==1)){
            sauti_opus_silk_stereo_decode_pred_asm(rd,ms_pred_q13);
            if((lost_flag==SAUTI_SILK_DECODE_NORMAL&&ch[1].vad_flags[ch[0].frames_decoded]==0)||(lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[1].lbrr_flags[ch[0].frames_decoded]==0))
                decode_only_middle=sauti_opus_range_icdf(rd,sauti_silk_stereo_only_mid_icdf,8);
            else decode_only_middle=0;
        }else for(n=0;n<2;n++)ms_pred_q13[n]=s->pred_prev_q13[n];
    }
    if(nch==2&&decode_only_middle==0&&s->prev_decode_only_middle==1){
        memset(ch[1].out_buf,0,sizeof(ch[1].out_buf));
        memset(ch[1].slpc_q14_buf,0,sizeof(ch[1].slpc_q14_buf));
        ch[1].lag_prev=100;
        ch[1].last_gain_index=10;
        ch[1].prev_signal_type=TYPE_NO_VOICE_ACTIVITY;
        ch[1].first_frame_after_reset=1;
    }
    tmp[1]=tmp_store[1];
    if(lost_flag==SAUTI_SILK_DECODE_NORMAL)has_side=!decode_only_middle;
    else has_side=!s->prev_decode_only_middle||(nch==2&&lost_flag==SAUTI_SILK_DECODE_LBRR&&ch[1].lbrr_flags[ch[1].frames_decoded]==1);
    for(n=0;n<nch;n++){
        if(n==0||has_side){
            int frame_index=ch[0].frames_decoded-n,cond;
            if(frame_index<=0)cond=CODE_INDEPENDENTLY;
            else if(lost_flag==SAUTI_SILK_DECODE_LBRR)cond=ch[n].lbrr_flags[frame_index-1]?CODE_CONDITIONALLY:CODE_INDEPENDENTLY;
            else if(n>0&&s->prev_decode_only_middle)cond=CODE_INDEPENDENTLY_NO_LTP_SCALING;
            else cond=CODE_CONDITIONALLY;
            sauti_opus_silk_decode_frame_asm(&ch[n],rd,&tmp[n][2],lost_flag,cond);
            ns_dec=ch[n].frame_length;
        }else memset(&tmp[n][2],0,(size_t)ch[0].frame_length*sizeof(i16));
        ch[n].frames_decoded++;
    }
    if(ns_dec==0)ns_dec=ch[0].frame_length;
    if(ctl->channels_api==2&&nch==2){
        sauti_opus_silk_stereo_ms_to_lr_asm(s->pred_prev_q13,tmp[0],tmp[1],ms_pred_q13,ch[0].fs_khz,(int)ns_dec);
    }else{
        memcpy(tmp[0],s->s_mid,2*sizeof(i16));
        memcpy(s->s_mid,&tmp[0][ns_dec],2*sizeof(i16));
    }
    *samples=(int)(ns_dec*48000/(ch[0].fs_khz*1000));
    for(n=0;n<(ctl->channels_api<nch?ctl->channels_api:nch);n++){
        i16 *dst=ctl->channels_api==2?out2:pcm;
        sauti_opus_silk_resample_asm(&ch[n].resampler,dst,&tmp[n][1],(i32)ns_dec);
        if(ctl->channels_api==2)for(i=0;i<*samples;i++)pcm[n+2*i]=dst[i];
    }
    if(ctl->channels_api==2&&nch==1){
        if(stereo_to_mono){
            sauti_opus_silk_resample_asm(&ch[1].resampler,out2,&tmp[0][1],(i32)ns_dec);
            for(i=0;i<*samples;i++)pcm[1+2*i]=out2[i];
        }else for(i=0;i<*samples;i++)pcm[1+2*i]=pcm[2*i];
    }
    if(lost_flag==SAUTI_SILK_PACKET_LOST){
        for(i=0;i<nch;i++)ch[i].last_gain_index=10;
    }else s->prev_decode_only_middle=decode_only_middle;
    return 1;
}
