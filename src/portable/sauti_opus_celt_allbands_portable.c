/* C equivalent of sauti_opus_celt_allbands.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <stdint.h>
#include <string.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define MAX_LM 3
#define MAX_N (SHORT_MDCT<<MAX_LM)
#define BITRES 3
#define SPREAD_AGGRESSIVE 3

typedef struct {
    int i,intensity,spread,tf_change,disable_inv;
    SautiOpusRange *rd;
    int32_t remaining_bits;
    uint32_t seed;
} BandCtx;

static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}

unsigned sauti_opus_celt_quant_band_asm(BandCtx *ctx,float *X,int N,int b,int B,float *lowband,int LM,float *lowband_out,float gain,float *lowband_scratch,int fill);
unsigned sauti_opus_celt_quant_band_stereo_asm(BandCtx *ctx,float *X,float *Y,int N,int b,int B,float *lowband,int LM,float *lowband_out,float *lowband_scratch,int fill);

void sauti_opus_celt_quant_all_bands_asm(int start,int end,float *X_,float *Y_,uint8_t *collapse_masks,const int *pulses,int shortBlocks,int spread,int dual_stereo,int intensity,
                            const int *tf_res,int32_t total_bits,int32_t balance,SautiOpusRange *rd,int LM,int codedBands,uint32_t *seed,int disable_inv){
    const int16_t *eBands=sauti_opus_eband5ms;
    int M=1<<LM,B=shortBlocks?M:1;
    int C=Y_!=NULL?2:1;
    int norm_offset=M*eBands[start];
    float norm_store[2*MAX_N];
    float *norm=norm_store,*norm2=norm+M*eBands[NBANDS-1]-norm_offset;
    float *lowband_scratch=X_+M*eBands[NBANDS-1-0];
    int lowband_offset=0,update_lowband=1;
    BandCtx ctx;
    ctx.rd=rd;
    ctx.intensity=intensity;
    ctx.seed=*seed;
    ctx.spread=spread;
    ctx.disable_inv=disable_inv;
    (void)B;
    for(int i=start;i<end;++i){
        int32_t tell,remaining_bits;
        int b,N,effective_lowband=-1,tf_change;
        unsigned x_cm,y_cm;
        int last=i==end-1;
        ctx.i=i;
        float *X=X_+M*eBands[i],*Y=Y_?Y_+M*eBands[i]:NULL;
        N=M*eBands[i+1]-M*eBands[i];
        tell=(int32_t)sauti_opus_range_tell_frac(rd);
        if(i!=start)balance-=tell;
        remaining_bits=total_bits-tell-1;
        ctx.remaining_bits=remaining_bits;
        if(i<=codedBands-1){
            int32_t curr_balance=balance/imin(3,codedBands-i);
            b=imax(0,imin(16383,imin(remaining_bits+1,pulses[i]+curr_balance)));
        }else b=0;
        if((M*eBands[i]-N>=M*eBands[start]||i==start+1)&&(update_lowband||lowband_offset==0))lowband_offset=i;
        if(i==start+1){
            int n1=M*(eBands[start+1]-eBands[start]),n2=M*(eBands[start+2]-eBands[start+1]);
            memmove(&norm[n1],&norm[2*n1-n2],sizeof(float)*(size_t)(n2-n1));
            if(dual_stereo)memmove(&norm2[n1],&norm2[2*n1-n2],sizeof(float)*(size_t)(n2-n1));
        }
        tf_change=tf_res[i];
        ctx.tf_change=tf_change;
        float *scratch=lowband_scratch;
        if(last)scratch=NULL;
        if(lowband_offset!=0&&(spread!=SPREAD_AGGRESSIVE||B>1||tf_change<0)){
            effective_lowband=imax(0,M*eBands[lowband_offset]-norm_offset-N);
            int fold_start=lowband_offset;
            while(M*eBands[--fold_start]>effective_lowband+norm_offset);
            int fold_end=lowband_offset-1;
            while(++fold_end<i&&M*eBands[fold_end]<effective_lowband+norm_offset+N);
            x_cm=y_cm=0;
            int fold_i=fold_start;
            do{
                x_cm|=collapse_masks[fold_i*C+0];
                y_cm|=collapse_masks[fold_i*C+C-1];
            }while(++fold_i<fold_end);
        }else x_cm=y_cm=(1u<<B)-1;
        if(dual_stereo&&i==intensity){
            dual_stereo=0;
            for(int j=0;j<M*eBands[i]-norm_offset;++j)norm[j]=.5f*(norm[j]+norm2[j]);
        }
        if(dual_stereo){
            x_cm=sauti_opus_celt_quant_band_asm(&ctx,X,N,b/2,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,1.f,scratch,(int)x_cm);
            y_cm=sauti_opus_celt_quant_band_asm(&ctx,Y,N,b/2,B,effective_lowband!=-1?norm2+effective_lowband:NULL,LM,last?NULL:norm2+M*eBands[i]-norm_offset,1.f,scratch,(int)y_cm);
        }else{
            if(Y!=NULL)x_cm=sauti_opus_celt_quant_band_stereo_asm(&ctx,X,Y,N,b,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,scratch,(int)(x_cm|y_cm));
            else x_cm=sauti_opus_celt_quant_band_asm(&ctx,X,N,b,B,effective_lowband!=-1?norm+effective_lowband:NULL,LM,last?NULL:norm+M*eBands[i]-norm_offset,1.f,scratch,(int)(x_cm|y_cm));
            y_cm=x_cm;
        }
        collapse_masks[i*C+0]=(uint8_t)x_cm;
        collapse_masks[i*C+C-1]=(uint8_t)y_cm;
        balance+=pulses[i]+tell;
        update_lowband=b>(N<<BITRES);
    }
    *seed=ctx.seed;
}
