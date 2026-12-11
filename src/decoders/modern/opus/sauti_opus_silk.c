/* SILK decoder of Opus, integer arithmetic.  Written from RFC 6716 section 4.2 and the structure of the reference decoder (libopus 1.5.2, BSD-3-Clause; the constant tables come from it,
 * see sauti_opus_tables.c and docs/POCHODZENIE_DANYCH.md).  The arithmetic follows the reference operation by operation (the decoder is normative to the bit), the code is not a copy. */
#include "sauti_opus_silk.h"
#include "sauti_opus_tables.h"
#include <stddef.h>
#include <string.h>

#define MAX_FRAMES_PER_PACKET 3
#define MAX_NB_SUBFR 4
#define MAX_FS_KHZ 16
#define MAX_SUB_FRAME_LENGTH (5*MAX_FS_KHZ)
#define MAX_FRAME_LENGTH (5*MAX_NB_SUBFR*MAX_FS_KHZ)
#define LTP_ORDER 5
#define MAX_LPC_ORDER 16
#define MIN_LPC_ORDER 10
#define SHELL_FRAME 16
#define LOG2_SHELL_FRAME 4
#define MAX_NB_SHELL_BLOCKS (MAX_FRAME_LENGTH/SHELL_FRAME)
#define SILK_MAX_PULSES 16
#define N_RATE_LEVELS 10
#define N_LEVELS_QGAIN 64
#define MAX_DELTA_GAIN_QUANT 36
#define MIN_DELTA_GAIN_QUANT (-4)
#define NLSF_QUANT_MAX_AMPLITUDE 4
#define QUANT_LEVEL_ADJUST_Q10 80
#define LTP_MEM_LENGTH_MS 20
#define SUB_FRAME_LENGTH_MS 5
#define TYPE_NO_VOICE_ACTIVITY 0
#define TYPE_UNVOICED 1
#define TYPE_VOICED 2
#define CODE_INDEPENDENTLY 0
#define CODE_INDEPENDENTLY_NO_LTP_SCALING 1
#define CODE_CONDITIONALLY 2
#define STEREO_QUANT_SUB_STEPS 5
#define STEREO_INTERP_LEN_MS 8
#define BWE_AFTER_LOSS_Q16 63570
#define CNG_BUF_MASK_MAX 255
#define CNG_GAIN_SMTH_Q16 4634
#define CNG_GAIN_SMTH_THRESHOLD_Q16 46396
#define CNG_NLSF_SMTH_Q16 16348
#define MAX_LPC_STABILIZE_ITERATIONS 16
#define MAX_PREDICTION_POWER_GAIN_INV_Q30 107374    /* 1e-4 * 2^30 */
#define RESAMPLER_MAX_BATCH_SIZE_MS 10
#define RESAMPLER_ORDER_FIR_12 8
#define PE_MIN_LAG_MS 2
#define PE_MAX_LAG_MS 18
#define PE_NB_CBKS_STAGE2_EXT 11
#define PE_NB_CBKS_STAGE2_10MS 3
#define PE_NB_CBKS_STAGE3_MAX 34
#define PE_NB_CBKS_STAGE3_10MS 12

/* ---- fixed point primitives (the 64-bit variants of the reference) ---- */
typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULWT(a,b) ((i32)(((i64)(a)*((b)>>16))>>16))
#define SMULWW(a,b) ((i32)(((i64)(a)*(b))>>16))
#define SMLAWW(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(c))>>16)))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define SMLABB(a,b,c) ADD32((a),SMULBB(b,c))
#define SMULTT(a,b) (((a)>>16)*((b)>>16))
#define SMMUL(a,b) ((i32)(((i64)(a)*(b))>>32))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define SUB32(a,b) ((i32)((u32)(a)-(u32)(b)))
#define MUL32(a,b) ((i32)((u32)(a)*(u32)(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define RSHIFT_ROUND64(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define LIMIT(a,l1,l2) ((l1)>(l2)?((a)>(l1)?(l1):((a)<(l2)?(l2):(a))):((a)>(l2)?(l2):((a)<(l1)?(l1):(a))))
#define MINI(a,b) ((a)<(b)?(a):(b))
#define MAXI(a,b) ((a)>(b)?(a):(b))
#define ABS32(a) ((a)>0?(a):-(a))
#define RAND(seed) ADD32(907633515,MUL32(seed,196314165))
#define FIX_CONST(c,q) ((i32)((c)*((i64)1<<(q))+0.5))

/* ---- structures ---- */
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

_Static_assert(sizeof(NlsfCb)==64,"NlsfCb SysV layout");
_Static_assert(offsetof(NlsfCb,order)==2,"");
_Static_assert(offsetof(NlsfCb,quant_step_q16)==4,"");
_Static_assert(offsetof(NlsfCb,cb1_nlsf_q8)==8,"");
_Static_assert(offsetof(NlsfCb,cb1_wght_q9)==16,"");
_Static_assert(offsetof(NlsfCb,pred_q8)==32,"");
_Static_assert(offsetof(NlsfCb,ec_sel)==40,"");
_Static_assert(offsetof(NlsfCb,delta_min_q15)==56,"");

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
_Static_assert(sizeof(Resampler)==156,"Resampler SysV layout");
_Static_assert(offsetof(Resampler,s_fir)==24,"");
_Static_assert(offsetof(Resampler,delay_buf)==40,"");
_Static_assert(offsetof(Resampler,batch_size)==136,"");
_Static_assert(offsetof(Resampler,inv_ratio_q16)==140,"");
_Static_assert(offsetof(Resampler,fs_in_khz)==144,"");
_Static_assert(offsetof(Resampler,fs_out_khz)==148,"");
_Static_assert(offsetof(Resampler,input_delay)==152,"");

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
_Static_assert(sizeof(Ctrl)==140,"Ctrl SysV layout");
_Static_assert(offsetof(Ctrl,gains_q16)==16,"");
_Static_assert(offsetof(Ctrl,pred_coef_q12)==32,"");
_Static_assert(offsetof(Ctrl,ltp_coef_q14)==96,"");
_Static_assert(offsetof(Ctrl,ltp_scale_q14)==136,"");
_Static_assert(sizeof(Dec)==4136,"Dec SysV layout");
_Static_assert(offsetof(Dec,exc_q14)==4,"");
_Static_assert(offsetof(Dec,slpc_q14_buf)==1284,"");
_Static_assert(offsetof(Dec,out_buf)==1348,"");
_Static_assert(offsetof(Dec,lag_prev)==2308,"");
_Static_assert(offsetof(Dec,nb_subfr)==2324,"");
_Static_assert(offsetof(Dec,frame_length)==2328,"");
_Static_assert(offsetof(Dec,subfr_length)==2332,"");
_Static_assert(offsetof(Dec,ltp_mem_length)==2336,"");
_Static_assert(offsetof(Dec,lpc_order)==2340,"");
_Static_assert(offsetof(Dec,indices)==2608,"");
_Static_assert(offsetof(Dec,loss_cnt)==4032,"");
_Static_assert(offsetof(Dec,prev_signal_type)==4036,"");
_Static_assert(offsetof(Indices,signal_type)==29,"");
_Static_assert(offsetof(Indices,quant_offset_type)==30,"");
_Static_assert(offsetof(Indices,nlsf_interp_q2)==31,"");
_Static_assert(offsetof(Indices,seed)==34,"");
_Static_assert(sizeof(Plc)==92,"Plc SysV layout");
_Static_assert(offsetof(Plc,ltp_coef_q14)==4,"");
_Static_assert(offsetof(Plc,prev_lpc_q12)==14,"");
_Static_assert(offsetof(Plc,last_frame_lost)==48,"");
_Static_assert(offsetof(Plc,rand_seed)==52,"");
_Static_assert(offsetof(Plc,rand_scale_q14)==56,"");
_Static_assert(offsetof(Plc,conc_energy)==60,"");
_Static_assert(offsetof(Plc,prev_gain_q16)==72,"");
_Static_assert(offsetof(Plc,fs_khz)==80,"");
_Static_assert(sizeof(Cng)==1388,"Cng SysV layout");
_Static_assert(offsetof(Cng,smth_nlsf_q15)==1280,"");
_Static_assert(offsetof(Cng,synth_state)==1312,"");
_Static_assert(offsetof(Cng,smth_gain_q16)==1376,"");
_Static_assert(offsetof(Cng,rand_seed)==1380,"");
_Static_assert(offsetof(Cng,fs_khz)==1384,"");
_Static_assert(offsetof(Dec,cng)==2644,"");
_Static_assert(offsetof(Dec,plc)==4040,"");

struct SautiOpusSilk {
    SautiOpusMem mem;
    int has_mem;
    Dec ch[2];
    i16 pred_prev_q13[2],s_mid[2],s_side[2];
    int channels_api,channels_internal,prev_decode_only_middle;
};
_Static_assert(offsetof(struct SautiOpusSilk,s_mid)==offsetof(struct SautiOpusSilk,pred_prev_q13)+4,"");
_Static_assert(offsetof(struct SautiOpusSilk,s_side)==offsetof(struct SautiOpusSilk,pred_prev_q13)+8,"");
_Static_assert(sizeof(struct SautiOpusSilk)==8328,"SautiOpusSilk SysV layout");
_Static_assert(offsetof(struct SautiOpusSilk,ch)==32,"");
_Static_assert(offsetof(struct SautiOpusSilk,pred_prev_q13)==8304,"");
_Static_assert(offsetof(struct SautiOpusSilk,channels_api)==8316,"");
_Static_assert(offsetof(struct SautiOpusSilk,prev_decode_only_middle)==8324,"");
_Static_assert(offsetof(SautiSilkControl,internal_rate_hz)==8,"");
_Static_assert(offsetof(SautiSilkControl,payload_ms)==12,"");

void sauti_opus_silk_decode_pulses_asm(SautiOpusRange *rd,i16 *pulses,int signal_type,int quant_offset_type,int frame_length);
int sauti_opus_silk_resampler_init_asm(Resampler *S,int fs_in_hz);
void sauti_opus_silk_resample_asm(Resampler *S,i16 *out,const i16 *in,i32 inLen);
void sauti_opus_silk_stereo_decode_pred_asm(SautiOpusRange *rd,i32 *pred_q13);
void sauti_opus_silk_stereo_ms_to_lr_asm(i16 *pred_prev_q13,i16 *x1,i16 *x2,const i32 *pred_q13,int fs_khz,int frame_length);
void sauti_opus_silk_decode_core_asm(Dec *d,Ctrl *c,i16 *xq,const i16 *pulses);
void sauti_opus_silk_plc_reset_asm(Dec *d);
void sauti_opus_silk_plc_asm(Dec *d,Ctrl *c,i16 *frame,int lost);
void sauti_opus_silk_plc_glue_frames_asm(Dec *d,i16 *frame,int length);
void sauti_opus_silk_cng_reset_asm(Dec *d);
void sauti_opus_silk_cng_asm(Dec *d,Ctrl *c,i16 *frame,int length);
void sauti_opus_silk_decode_indices_asm(Dec *d,SautiOpusRange *rd,int frame_index,int decode_lbrr,int cond_coding);
void sauti_opus_silk_decode_parameters_asm(Dec *d,Ctrl *c,int cond_coding);
void sauti_opus_silk_decode_frame_asm(Dec *d,SautiOpusRange *rd,i16 *out,int lost_flag,int cond_coding);
void sauti_opus_silk_dec_reset_asm(Dec *d);
int sauti_opus_silk_set_fs_asm(Dec *d,int fs_khz,i32 fs_api_hz);
void sauti_opus_silk_reset_asm(SautiOpusSilk *s);
int sauti_opus_silk_decode_asm(SautiOpusSilk *s,const SautiSilkControl *ctl,int lost_flag,int new_packet,SautiOpusRange *rd,i16 *pcm,int *samples);



/* ---- API ---- */
SautiOpusSilk *sauti_opus_silk_new(const SautiOpusMem *mem){
    SautiOpusSilk *s=sauti_opus_mem_zalloc(mem,sizeof(*s));
    if(!s)return NULL;
    if(mem){s->mem=*mem;s->has_mem=1;}
    sauti_opus_silk_reset(s);
    return s;
}
void sauti_opus_silk_free(SautiOpusSilk *s){
    if(!s)return;
    SautiOpusMem m=s->mem;
    int hm=s->has_mem;
    sauti_opus_mem_free(hm?&m:NULL,s);
}
void sauti_opus_silk_reset(SautiOpusSilk *s){
    sauti_opus_silk_reset_asm(s);
}

int sauti_opus_silk_decode(SautiOpusSilk *s,const SautiSilkControl *ctl,int lost_flag,int new_packet,SautiOpusRange *rd,i16 *pcm,int *samples){
    return sauti_opus_silk_decode_asm(s,ctl,lost_flag,new_packet,rd,pcm,samples);
}
