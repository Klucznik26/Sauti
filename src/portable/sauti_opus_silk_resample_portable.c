/* C equivalent of sauti_opus_silk_resample.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

typedef int32_t i32;
typedef int16_t i16;
typedef int64_t i64;
typedef uint32_t u32;
#define SMULWB(a,b) ((i32)(((i64)(a)*(i16)(b))>>16))
#define SMLAWB(a,b,c) ((i32)((i64)(a)+(((i64)(b)*(i16)(c))>>16)))
#define SMULWW(a,b) ((i32)(((i64)(a)*(b))>>16))
#define SMULBB(a,b) ((i32)(i16)(a)*(i32)(i16)(b))
#define SMLABB(a,b,c) ((i32)((u32)(a)+(u32)SMULBB(b,c)))
#define ADD32(a,b) ((i32)((u32)(a)+(u32)(b)))
#define SUB32(a,b) ((i32)((u32)(a)-(u32)(b)))
#define LSHIFT32(a,s) ((i32)((u32)(a)<<(s)))
#define RSHIFT_ROUND(a,s) ((s)==1?((a)>>1)+((a)&1):(((a)>>((s)-1))+1)>>1)
#define SAT16(a) ((a)>32767?32767:(a)<-32768?-32768:(a))
#define MINI(a,b) ((a)<(b)?(a):(b))
#define MAX_FS_KHZ 16
#define RESAMPLER_MAX_BATCH_SIZE_MS 10
#define RESAMPLER_ORDER_FIR_12 8

typedef struct {
    i32 s_iir[6];
    i16 s_fir[RESAMPLER_ORDER_FIR_12];
    i16 delay_buf[48];
    i32 batch_size;
    i32 inv_ratio_q16;
    int fs_in_khz,fs_out_khz,input_delay;
} Resampler;

static const i16 UP2_HQ_0[3]={1746,14986,-26453},UP2_HQ_1[3]={6854,25769,-9994};

static void up2_hq(i32 *S,i16 *out,const i16 *in,i32 len){
    for(i32 k=0;k<len;k++){
        i32 in32=LSHIFT32((i32)in[k],10),Y,X,o1,o2;
        Y=SUB32(in32,S[0]);X=SMULWB(Y,UP2_HQ_0[0]);o1=ADD32(S[0],X);S[0]=ADD32(in32,X);
        Y=SUB32(o1,S[1]);X=SMULWB(Y,UP2_HQ_0[1]);o2=ADD32(S[1],X);S[1]=ADD32(o1,X);
        Y=SUB32(o2,S[2]);X=SMLAWB(Y,Y,UP2_HQ_0[2]);o1=ADD32(S[2],X);S[2]=ADD32(o2,X);
        {i32 v=RSHIFT_ROUND(o1,10);out[2*k]=(i16)SAT16(v);}
        Y=SUB32(in32,S[3]);X=SMULWB(Y,UP2_HQ_1[0]);o1=ADD32(S[3],X);S[3]=ADD32(in32,X);
        Y=SUB32(o1,S[4]);X=SMULWB(Y,UP2_HQ_1[1]);o2=ADD32(S[4],X);S[4]=ADD32(o1,X);
        Y=SUB32(o2,S[5]);X=SMLAWB(Y,Y,UP2_HQ_1[2]);o1=ADD32(S[5],X);S[5]=ADD32(o2,X);
        {i32 v=RSHIFT_ROUND(o1,10);out[2*k+1]=(i16)SAT16(v);}
    }
}

static i16 *iir_fir_interpol(i16 *out,const i16 *buf,i32 max_index_q16,i32 index_increment_q16){
    for(i32 index=0;index<max_index_q16;index+=index_increment_q16){
        i32 table_index=SMULWB(index&0xFFFF,12);
        const i16 *bp=&buf[index>>16];
        i32 r=SMULBB(bp[0],sauti_silk_resampler_frac_fir12[table_index][0]);
        r=SMLABB(r,bp[1],sauti_silk_resampler_frac_fir12[table_index][1]);
        r=SMLABB(r,bp[2],sauti_silk_resampler_frac_fir12[table_index][2]);
        r=SMLABB(r,bp[3],sauti_silk_resampler_frac_fir12[table_index][3]);
        r=SMLABB(r,bp[4],sauti_silk_resampler_frac_fir12[11-table_index][3]);
        r=SMLABB(r,bp[5],sauti_silk_resampler_frac_fir12[11-table_index][2]);
        r=SMLABB(r,bp[6],sauti_silk_resampler_frac_fir12[11-table_index][1]);
        r=SMLABB(r,bp[7],sauti_silk_resampler_frac_fir12[11-table_index][0]);
        {i32 v=RSHIFT_ROUND(r,15);*out++=(i16)SAT16(v);}
    }
    return out;
}

static void iir_fir(Resampler *S,i16 *out,const i16 *in,i32 inLen){
    i16 buf[2*MAX_FS_KHZ*RESAMPLER_MAX_BATCH_SIZE_MS+RESAMPLER_ORDER_FIR_12];
    i32 n_in;
    memcpy(buf,S->s_fir,RESAMPLER_ORDER_FIR_12*sizeof(i16));
    for(;;){
        n_in=MINI(inLen,S->batch_size);
        up2_hq(S->s_iir,&buf[RESAMPLER_ORDER_FIR_12],in,n_in);
        out=iir_fir_interpol(out,buf,LSHIFT32(n_in,16+1),S->inv_ratio_q16);
        in+=n_in;
        inLen-=n_in;
        if(inLen>0)memcpy(buf,&buf[n_in<<1],RESAMPLER_ORDER_FIR_12*sizeof(i16));
        else break;
    }
    memcpy(S->s_fir,&buf[n_in<<1],RESAMPLER_ORDER_FIR_12*sizeof(i16));
}

int sauti_opus_silk_resampler_init_asm(Resampler *S,int fs_in_hz){
    int rate_id;
    memset(S,0,sizeof(*S));
    if(fs_in_hz!=8000&&fs_in_hz!=12000&&fs_in_hz!=16000)return 0;
    rate_id=((fs_in_hz>>12)-(fs_in_hz>16000))-1;
    S->input_delay=sauti_silk_resampler_delay_dec[rate_id][4];
    S->fs_in_khz=fs_in_hz/1000;
    S->fs_out_khz=48;
    S->batch_size=S->fs_in_khz*RESAMPLER_MAX_BATCH_SIZE_MS;
    S->inv_ratio_q16=LSHIFT32((LSHIFT32(fs_in_hz,14+1))/48000,2);
    while(SMULWW(S->inv_ratio_q16,48000)<LSHIFT32(fs_in_hz,1))S->inv_ratio_q16++;
    return 1;
}

void sauti_opus_silk_resample_asm(Resampler *S,i16 *out,const i16 *in,i32 inLen){
    i32 n=S->fs_in_khz-S->input_delay;
    memcpy(&S->delay_buf[S->input_delay],in,(size_t)n*sizeof(i16));
    iir_fir(S,out,S->delay_buf,S->fs_in_khz);
    iir_fir(S,&out[S->fs_out_khz],&in[n],inLen-S->fs_in_khz);
    memcpy(S->delay_buf,&in[inLen-S->input_delay],(size_t)S->input_delay*sizeof(i16));
}
