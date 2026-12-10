/* C equivalent of sauti_opus_celt_alloc.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"

#define NBANDS 21
#define BITRES 3
#define LOG_MAX_PSEUDO 6
#define MAX_FINE_BITS 8

static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}
static const int16_t *eb(void){return sauti_opus_eband5ms;}
static int band_width(int i){return eb()[i+1]-eb()[i];}

int sauti_opus_celt_bits2pulses_asm(int band,int LM,int bits){
    LM++;
    const uint8_t *cache=sauti_opus_cache_bits+sauti_opus_cache_index[LM*NBANDS+band];
    int lo=0,hi=cache[0];
    bits--;
    for(int i=0;i<LOG_MAX_PSEUDO;++i){
        int mid=(lo+hi+1)>>1;
        if((int)cache[mid]>=bits)hi=mid;else lo=mid;
    }
    if(bits-(lo==0?-1:(int)cache[lo])<=(int)cache[hi]-bits)return lo;
    return hi;
}

int sauti_opus_celt_pulses2bits_asm(int band,int LM,int pulses){
    LM++;
    const uint8_t *cache=sauti_opus_cache_bits+sauti_opus_cache_index[LM*NBANDS+band];
    return pulses==0?0:cache[pulses]+1;
}

void sauti_opus_celt_tf_decode_asm(int start,int end,int isTransient,int *tf_res,int LM,SautiOpusRange *rd){
    int curr=0,tf_changed=0,logp=isTransient?2:4;
    uint32_t budget=rd->storage*8,tell=(uint32_t)sauti_opus_range_tell(rd);
    int tf_select_rsv=LM>0&&tell+(uint32_t)logp+1<=budget;
    budget-=(uint32_t)tf_select_rsv;
    for(int i=start;i<end;++i){
        if(tell+(uint32_t)logp<=budget){
            curr^=sauti_opus_range_bit_logp(rd,(unsigned)logp);
            tell=(uint32_t)sauti_opus_range_tell(rd);
            tf_changed|=curr;
        }
        tf_res[i]=curr;
        logp=isTransient?4:5;
    }
    int tf_select=0;
    if(tf_select_rsv&&sauti_opus_tf_select[LM][4*isTransient+0+tf_changed]!=sauti_opus_tf_select[LM][4*isTransient+2+tf_changed])tf_select=sauti_opus_range_bit_logp(rd,1);
    for(int i=start;i<end;++i)tf_res[i]=sauti_opus_tf_select[LM][4*isTransient+2*tf_select+tf_res[i]];
}

int sauti_opus_celt_compute_allocation_asm(int start,int end,const int *offsets,const int *cap,int alloc_trim,int *intensity,int *dual_stereo,int32_t total,int32_t *balance_out,
                              int *pulses,int *ebits,int *fine_priority,int C,int LM,SautiOpusRange *rd){
    int len=NBANDS;
    int skip_start=start;
    int bits1[NBANDS],bits2[NBANDS],thresh[NBANDS],trim_offset[NBANDS];
    if(total<0)total=0;
    int skip_rsv=total>=1<<BITRES?1<<BITRES:0;
    total-=skip_rsv;
    int intensity_rsv=0,dual_stereo_rsv=0;
    if(C==2){
        intensity_rsv=sauti_opus_log2_frac[end-start];
        if(intensity_rsv>total)intensity_rsv=0;
        else{
            total-=intensity_rsv;
            dual_stereo_rsv=total>=1<<BITRES?1<<BITRES:0;
            total-=dual_stereo_rsv;
        }
    }
    for(int j=start;j<end;++j){
        thresh[j]=imax(C<<BITRES,(3*band_width(j)<<LM<<BITRES)>>4);
        trim_offset[j]=C*band_width(j)*(alloc_trim-5-LM)*(end-j-1)*(1<<(LM+BITRES))>>6;
        if(band_width(j)<<LM==1)trim_offset[j]-=C<<BITRES;
    }
    int lo=1,hi=11-1;
    do{
        int done=0,psum=0,mid=(lo+hi)>>1;
        for(int j=end;j-->start;){
            int N=band_width(j);
            int bitsj=C*N*sauti_opus_band_allocation[mid*len+j]<<LM>>2;
            if(bitsj>0)bitsj=imax(0,bitsj+trim_offset[j]);
            bitsj+=offsets[j];
            if(bitsj>=thresh[j]||done){
                done=1;
                psum+=imin(bitsj,cap[j]);
            }else if(bitsj>=C<<BITRES)psum+=C<<BITRES;
        }
        if(psum>total)hi=mid-1;else lo=mid+1;
    }while(lo<=hi);
    hi=lo--;
    for(int j=start;j<end;++j){
        int N=band_width(j);
        int bits1j=C*N*sauti_opus_band_allocation[lo*len+j]<<LM>>2;
        int bits2j=hi>=11?cap[j]:C*N*sauti_opus_band_allocation[hi*len+j]<<LM>>2;
        if(bits1j>0)bits1j=imax(0,bits1j+trim_offset[j]);
        if(bits2j>0)bits2j=imax(0,bits2j+trim_offset[j]);
        if(lo>0)bits1j+=offsets[j];
        bits2j+=offsets[j];
        if(offsets[j]>0)skip_start=j;
        bits2j=imax(0,bits2j-bits1j);
        bits1[j]=bits1j;
        bits2[j]=bits2j;
    }
    int alloc_floor=C<<BITRES;
    int stereo=C>1;
    int logM=LM<<BITRES;
    int lo2=0,hi2=1<<6;
    int psum;
    for(int i=0;i<6;++i){
        int mid=(lo2+hi2)>>1;
        psum=0;
        int done=0;
        for(int j=end;j-->start;){
            int tmp=bits1[j]+(mid*bits2[j]>>6);
            if(tmp>=thresh[j]||done){
                done=1;
                psum+=imin(tmp,cap[j]);
            }else if(tmp>=alloc_floor)psum+=alloc_floor;
        }
        if(psum>total)hi2=mid;else lo2=mid;
    }
    psum=0;
    int done=0;
    for(int j=end;j-->start;){
        int tmp=bits1[j]+(lo2*bits2[j]>>6);
        if(tmp<thresh[j]&&!done){
            if(tmp>=alloc_floor)tmp=alloc_floor;else tmp=0;
        }else done=1;
        tmp=imin(tmp,cap[j]);
        pulses[j]=tmp;
        psum+=tmp;
    }
    int codedBands;
    for(codedBands=end;;codedBands--){
        int j=codedBands-1;
        if(j<=skip_start){
            total+=skip_rsv;
            break;
        }
        int left=total-psum;
        int percoeff=left/(eb()[codedBands]-eb()[start]);
        left-=(eb()[codedBands]-eb()[start])*percoeff;
        int rem=imax(left-(eb()[j]-eb()[start]),0);
        int bw=eb()[codedBands]-eb()[j];
        int band_bits=pulses[j]+percoeff*bw+rem;
        if(band_bits>=imax(thresh[j],alloc_floor+(1<<BITRES))){
            if(sauti_opus_range_bit_logp(rd,1))break;
            psum+=1<<BITRES;
            band_bits-=1<<BITRES;
        }
        psum-=pulses[j]+intensity_rsv;
        if(intensity_rsv>0)intensity_rsv=sauti_opus_log2_frac[j-start];
        psum+=intensity_rsv;
        if(band_bits>=alloc_floor){
            psum+=alloc_floor;
            pulses[j]=alloc_floor;
        }else pulses[j]=0;
    }
    if(intensity_rsv>0)*intensity=start+(int)sauti_opus_range_uint(rd,(uint32_t)(codedBands+1-start));
    else *intensity=0;
    if(*intensity<=start){
        total+=dual_stereo_rsv;
        dual_stereo_rsv=0;
    }
    if(dual_stereo_rsv>0)*dual_stereo=sauti_opus_range_bit_logp(rd,1);
    else *dual_stereo=0;
    int left=total-psum;
    int percoeff=left/(eb()[codedBands]-eb()[start]);
    left-=(eb()[codedBands]-eb()[start])*percoeff;
    for(int j=start;j<codedBands;++j)pulses[j]+=percoeff*band_width(j);
    for(int j=start;j<codedBands;++j){
        int tmp=imin(left,band_width(j));
        pulses[j]+=tmp;
        left-=tmp;
    }
    int balance=0;
    int j;
    for(j=start;j<codedBands;++j){
        int N0=band_width(j),N=N0<<LM;
        int bit=pulses[j]+balance;
        int excess;
        if(N>1){
            excess=imax(bit-cap[j],0);
            pulses[j]=bit-excess;
            int den=C*N+((C==2&&N>2&&!*dual_stereo&&j<*intensity)?1:0);
            int NClogN=den*(sauti_opus_logn400[j]+logM);
            int offset=(NClogN>>1)-den*21;
            if(N==2)offset+=den<<BITRES>>2;
            if(pulses[j]+offset<den*2<<BITRES)offset+=NClogN>>2;
            else if(pulses[j]+offset<den*3<<BITRES)offset+=NClogN>>3;
            ebits[j]=imax(0,pulses[j]+offset+(den<<(BITRES-1)));
            ebits[j]=(ebits[j]/den)>>BITRES;
            if(C*ebits[j]>(pulses[j]>>BITRES))ebits[j]=pulses[j]>>stereo>>BITRES;
            ebits[j]=imin(ebits[j],MAX_FINE_BITS);
            fine_priority[j]=ebits[j]*(den<<BITRES)>=pulses[j]+offset;
            pulses[j]-=C*ebits[j]<<BITRES;
        }else{
            excess=imax(0,bit-(C<<BITRES));
            pulses[j]=bit-excess;
            ebits[j]=0;
            fine_priority[j]=1;
        }
        if(excess>0){
            int extra_fine=imin(excess>>(stereo+BITRES),MAX_FINE_BITS-ebits[j]);
            ebits[j]+=extra_fine;
            int extra_bits=extra_fine*C<<BITRES;
            fine_priority[j]=extra_bits>=excess-balance;
            excess-=extra_bits;
        }
        balance=excess;
    }
    *balance_out=balance;
    for(;j<end;++j){
        ebits[j]=pulses[j]>>stereo>>BITRES;
        pulses[j]=0;
        fine_priority[j]=ebits[j]<1;
    }
    return codedBands;
}
