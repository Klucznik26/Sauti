/* C equivalent of sauti_opus_celt_collapse.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <math.h>
#include <stdint.h>

#define NBANDS 21

static float fexp2(float x){return (float)exp(0.6931471805599453094*(double)x);}
static uint32_t lcg_rand(uint32_t seed){return 1664525u*seed+1013904223u;}
static int band_width(int i){return sauti_opus_eband5ms[i+1]-sauti_opus_eband5ms[i];}
void sauti_opus_celt_renorm_asm(float *X,int N,float gain);

void sauti_opus_celt_anti_collapse_asm(float *X_,const uint8_t *collapse_masks,int LM,int C,int size,int start,int end,const float *logE,const float *prev1logE,const float *prev2logE,
                          const int *pulses,uint32_t seed){
    for(int i=start;i<end;++i){
        int N0=band_width(i);
        int depth=(1+pulses[i])/N0>>LM;
        float thresh=.5f*fexp2(-.125f*(float)depth);
        float sqrt_1=1.f/sqrtf((float)(N0<<LM));
        for(int c=0;c<C;++c){
            float prev1=prev1logE[c*NBANDS+i],prev2=prev2logE[c*NBANDS+i];
            if(C==1){
                if(prev1logE[NBANDS+i]>prev1)prev1=prev1logE[NBANDS+i];
                if(prev2logE[NBANDS+i]>prev2)prev2=prev2logE[NBANDS+i];
            }
            float Ediff=logE[c*NBANDS+i]-(prev1<prev2?prev1:prev2);
            if(Ediff<0)Ediff=0;
            float r=2.f*fexp2(-Ediff);
            if(LM==3)r*=1.41421356f;
            if(thresh<r)r=thresh;
            r=r*sqrt_1;
            float *X=X_+c*size+(sauti_opus_eband5ms[i]<<LM);
            int renormalize=0;
            for(int k=0;k<1<<LM;++k){
                if(!(collapse_masks[i*C+c]&1<<k)){
                    for(int j=0;j<N0;++j){
                        seed=lcg_rand(seed);
                        X[(j<<LM)+k]=(seed&0x8000)?r:-r;
                    }
                    renormalize=1;
                }
            }
            if(renormalize)sauti_opus_celt_renorm_asm(X,N0<<LM,1.f);
        }
    }
}
