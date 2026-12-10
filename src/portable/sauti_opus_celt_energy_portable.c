/* C equivalent of sauti_opus_celt_energy.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"

#define NBANDS 21
#define MAX_FINE_BITS 8

static int imin(int a,int b){return a<b?a:b;}

static int laplace_decode(SautiOpusRange *rd,unsigned fs,int decay){
    int val=0;
    unsigned fl,fm=sauti_opus_range_decode_bin(rd,15);
    fl=0;
    if(fm>=fs){
        val++;
        fl=fs;
        unsigned ft=32768-32-fs;
        fs=(ft*(uint32_t)(16384-decay)>>15)+1;
        while(fs>1&&fm>=fl+2*fs){
            fs*=2;
            fl+=fs;
            fs=(((fs-2)*(uint32_t)decay)>>15);
            fs+=1;
            val++;
        }
        if(fs<=1){
            int di=(int)((fm-fl)>>1);
            val+=di;
            fl+=2*(unsigned)di;
        }
        if(fm<fl+fs)val=-val;else fl+=fs;
    }
    sauti_opus_range_update(rd,fl,fl+fs<32768?fl+fs:32768,32768);
    return val;
}

void sauti_opus_celt_unquant_coarse_asm(int start,int end,float *old,int intra,SautiOpusRange *rd,int C,int LM){
    static const uint8_t small_energy_icdf[3]={2,1,0};
    static const float pred_coef[4]={29440/32768.f,26112/32768.f,21248/32768.f,16384/32768.f};
    static const float beta_coef[4]={30147/32768.f,22282/32768.f,12124/32768.f,6554/32768.f};
    const uint8_t *prob_model=sauti_opus_e_prob_model[LM][intra];
    float prev[2]={0,0},coef,beta;
    if(intra){coef=0;beta=4915/32768.f;}
    else{beta=beta_coef[LM];coef=pred_coef[LM];}
    int32_t budget=(int32_t)rd->storage*8;
    for(int i=start;i<end;++i){
        for(int c=0;c<C;++c){
            int qi;
            int32_t tell=sauti_opus_range_tell(rd);
            if(budget-tell>=15){
                int pi=2*imin(i,20);
                qi=laplace_decode(rd,(unsigned)prob_model[pi]<<7,prob_model[pi+1]<<6);
            }else if(budget-tell>=2){
                qi=sauti_opus_range_icdf(rd,small_energy_icdf,2);
                qi=(qi>>1)^-(qi&1);
            }else if(budget-tell>=1)qi=-sauti_opus_range_bit_logp(rd,1);
            else qi=-1;
            float q=(float)qi;
            float *o=&old[i+c*NBANDS];
            if(*o<-9.f)*o=-9.f;
            float tmp=coef*(*o)+prev[c]+q;
            *o=tmp;
            prev[c]=prev[c]+q-beta*q;
        }
    }
}

void sauti_opus_celt_unquant_fine_asm(int start,int end,float *old,const int *fine_quant,SautiOpusRange *rd,int C){
    for(int i=start;i<end;++i){
        if(fine_quant[i]<=0)continue;
        for(int c=0;c<C;++c){
            int q2=(int)sauti_opus_range_bits(rd,(unsigned)fine_quant[i]);
            float offset=((float)q2+.5f)*(float)(1<<(14-fine_quant[i]))*(1.f/16384)-.5f;
            old[i+c*NBANDS]+=offset;
        }
    }
}

void sauti_opus_celt_unquant_finalise_asm(int start,int end,float *old,const int *fine_quant,const int *fine_priority,int bits_left,SautiOpusRange *rd,int C){
    for(int prio=0;prio<2;++prio){
        for(int i=start;i<end&&bits_left>=C;++i){
            if(fine_quant[i]>=MAX_FINE_BITS||fine_priority[i]!=prio)continue;
            for(int c=0;c<C;++c){
                int q2=(int)sauti_opus_range_bits(rd,1);
                float offset=((float)q2-.5f)*(float)(1<<(14-fine_quant[i]-1))*(1.f/16384);
                old[i+c*NBANDS]+=offset;
                bits_left--;
            }
        }
    }
}
