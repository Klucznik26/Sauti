/* C equivalent of sauti_opus_silk_stereo.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define SMLABB(a,b,c) ((i32)((u32)(a)+(u32)SMULBB(b,c)))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define STEREO_QUANT_SUB_STEPS 5
#define STEREO_INTERP_LEN_MS 8
#define FIX_HALF_SUB_Q16 6554   /* FIX_CONST(0.5/STEREO_QUANT_SUB_STEPS, 16) */

void sauti_opus_silk_stereo_decode_pred_asm(SautiOpusRange *rd,i32 *pred_q13){
    int n,ix[2][3];
    n=sauti_opus_range_icdf(rd,sauti_silk_stereo_pred_joint_icdf,8);
    ix[0][2]=n/5;
    ix[1][2]=n-5*ix[0][2];
    for(n=0;n<2;n++){
        ix[n][0]=sauti_opus_range_icdf(rd,sauti_silk_uniform3_icdf,8);
        ix[n][1]=sauti_opus_range_icdf(rd,sauti_silk_uniform5_icdf,8);
    }
    for(n=0;n<2;n++){
        ix[n][0]+=3*ix[n][2];
        i32 low=sauti_silk_stereo_pred_quant_q13[ix[n][0]];
        i32 step=SMULWB(sauti_silk_stereo_pred_quant_q13[ix[n][0]+1]-low,FIX_HALF_SUB_Q16);
        pred_q13[n]=SMLABB(low,step,2*ix[n][1]+1);
    }
    pred_q13[0]-=pred_q13[1];
}

/* pred_prev_q13, s_mid, s_side are adjacent i16[2] in SautiOpusSilk. */
void sauti_opus_silk_stereo_ms_to_lr_asm(i16 *pred_prev_q13,i16 *x1,i16 *x2,const i32 *pred_q13,int fs_khz,int frame_length){
    i16 *s_mid=pred_prev_q13+2,*s_side=pred_prev_q13+4;
    i32 pred0,pred1,delta0,delta1,denom,sum,diff;
    memcpy(x1,s_mid,2*sizeof(i16));
    memcpy(x2,s_side,2*sizeof(i16));
    memcpy(s_mid,&x1[frame_length],2*sizeof(i16));
    memcpy(s_side,&x2[frame_length],2*sizeof(i16));
    pred0=pred_prev_q13[0];
    pred1=pred_prev_q13[1];
    denom=(i32)(1<<16)/(STEREO_INTERP_LEN_MS*fs_khz);
    delta0=RSHIFT_ROUND(SMULBB(pred_q13[0]-pred_prev_q13[0],denom),16);
    delta1=RSHIFT_ROUND(SMULBB(pred_q13[1]-pred_prev_q13[1],denom),16);
    int n;
    for(n=0;n<STEREO_INTERP_LEN_MS*fs_khz;n++){
        pred0+=delta0;
        pred1+=delta1;
        sum=LSHIFT32(ADD32(x1[n]+(i32)x1[n+2],LSHIFT32(x1[n+1],1)),9);
        sum=SMLAWB(LSHIFT32((i32)x2[n+1],8),sum,pred0);
        sum=SMLAWB(sum,LSHIFT32((i32)x1[n+1],11),pred1);
        {i32 v=RSHIFT_ROUND(sum,8);x2[n+1]=(i16)SAT16(v);}
    }
    pred0=pred_q13[0];
    pred1=pred_q13[1];
    for(n=STEREO_INTERP_LEN_MS*fs_khz;n<frame_length;n++){
        sum=LSHIFT32(ADD32(x1[n]+(i32)x1[n+2],LSHIFT32(x1[n+1],1)),9);
        sum=SMLAWB(LSHIFT32((i32)x2[n+1],8),sum,pred0);
        sum=SMLAWB(sum,LSHIFT32((i32)x1[n+1],11),pred1);
        {i32 v=RSHIFT_ROUND(sum,8);x2[n+1]=(i16)SAT16(v);}
    }
    pred_prev_q13[0]=(i16)pred_q13[0];
    pred_prev_q13[1]=(i16)pred_q13[1];
    for(n=0;n<frame_length;n++){
        sum=x1[n+1]+(i32)x2[n+1];
        diff=x1[n+1]-(i32)x2[n+1];
        x1[n+1]=(i16)SAT16(sum);
        x2[n+1]=(i16)SAT16(diff);
    }
}
