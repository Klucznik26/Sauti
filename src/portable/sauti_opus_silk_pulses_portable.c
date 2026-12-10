/* C equivalent of sauti_opus_silk_pulses.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include "../decoders/modern/opus/sauti_opus_tables.h"
#include <string.h>
#include <stdint.h>

typedef int16_t i16;
#define SHELL_FRAME 16
#define LOG2_SHELL_FRAME 4
#define SILK_MAX_PULSES 16
#define N_RATE_LEVELS 10
#define MAX_FRAME_LENGTH (5*4*16)
#define MAX_NB_SHELL_BLOCKS (MAX_FRAME_LENGTH/SHELL_FRAME)
#define MINI(a,b) ((a)<(b)?(a):(b))

static void shell_decode_split(i16 *c1,i16 *c2,SautiOpusRange *rd,int p,const uint8_t *table){
    if(p>0){
        c1[0]=(i16)sauti_opus_range_icdf(rd,&table[sauti_silk_shell_code_table_offsets[p]],8);
        c2[0]=(i16)(p-c1[0]);
    }else{c1[0]=0;c2[0]=0;}
}

static void shell_decoder(i16 *p0,SautiOpusRange *rd,int p4){
    i16 p3[2],p2[4],p1[8];
    shell_decode_split(&p3[0],&p3[1],rd,p4,sauti_silk_shell_code_table3);
    shell_decode_split(&p2[0],&p2[1],rd,p3[0],sauti_silk_shell_code_table2);
    shell_decode_split(&p1[0],&p1[1],rd,p2[0],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[0],&p0[1],rd,p1[0],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[2],&p0[3],rd,p1[1],sauti_silk_shell_code_table0);
    shell_decode_split(&p1[2],&p1[3],rd,p2[1],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[4],&p0[5],rd,p1[2],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[6],&p0[7],rd,p1[3],sauti_silk_shell_code_table0);
    shell_decode_split(&p2[2],&p2[3],rd,p3[1],sauti_silk_shell_code_table2);
    shell_decode_split(&p1[4],&p1[5],rd,p2[2],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[8],&p0[9],rd,p1[4],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[10],&p0[11],rd,p1[5],sauti_silk_shell_code_table0);
    shell_decode_split(&p1[6],&p1[7],rd,p2[3],sauti_silk_shell_code_table1);
    shell_decode_split(&p0[12],&p0[13],rd,p1[6],sauti_silk_shell_code_table0);
    shell_decode_split(&p0[14],&p0[15],rd,p1[7],sauti_silk_shell_code_table0);
}

static void decode_signs(SautiOpusRange *rd,i16 *pulses,int length,int signal_type,int quant_offset_type,const int *sum_pulses){
    uint8_t icdf[2]={0,0};
    i16 *q=pulses;
    const uint8_t *icdf_ptr=&sauti_silk_sign_icdf[7*(quant_offset_type+(signal_type<<1))];
    length=(length+SHELL_FRAME/2)>>LOG2_SHELL_FRAME;
    for(int i=0;i<length;i++){
        int p=sum_pulses[i];
        if(p>0){
            icdf[0]=icdf_ptr[MINI(p&0x1F,6)];
            for(int j=0;j<SHELL_FRAME;j++)if(q[j]>0)q[j]=(i16)(q[j]*(sauti_opus_range_icdf(rd,icdf,8)*2-1));
        }
        q+=SHELL_FRAME;
    }
}

void sauti_opus_silk_decode_pulses_asm(SautiOpusRange *rd,i16 *pulses,int signal_type,int quant_offset_type,int frame_length){
    int sum_pulses[MAX_NB_SHELL_BLOCKS],nlshifts[MAX_NB_SHELL_BLOCKS];
    int rate_level=sauti_opus_range_icdf(rd,sauti_silk_rate_levels_icdf[signal_type>>1],8);
    int iter=frame_length>>LOG2_SHELL_FRAME;
    if(iter*SHELL_FRAME<frame_length)iter++;
    const uint8_t *cdf=sauti_silk_pulses_per_block_icdf[rate_level];
    for(int i=0;i<iter;i++){
        nlshifts[i]=0;
        sum_pulses[i]=sauti_opus_range_icdf(rd,cdf,8);
        while(sum_pulses[i]==SILK_MAX_PULSES+1){
            nlshifts[i]++;
            sum_pulses[i]=sauti_opus_range_icdf(rd,sauti_silk_pulses_per_block_icdf[N_RATE_LEVELS-1]+(nlshifts[i]==10),8);
        }
    }
    for(int i=0;i<iter;i++){
        if(sum_pulses[i]>0)shell_decoder(&pulses[i*SHELL_FRAME],rd,sum_pulses[i]);
        else memset(&pulses[i*SHELL_FRAME],0,SHELL_FRAME*sizeof(i16));
    }
    for(int i=0;i<iter;i++){
        if(nlshifts[i]>0){
            int nls=nlshifts[i];
            i16 *ptr=&pulses[i*SHELL_FRAME];
            for(int k=0;k<SHELL_FRAME;k++){
                int abs_q=ptr[k];
                for(int j=0;j<nls;j++){
                    abs_q=(int)((unsigned)abs_q<<1);
                    abs_q+=sauti_opus_range_icdf(rd,sauti_silk_lsb_icdf,8);
                }
                ptr[k]=(i16)abs_q;
            }
            sum_pulses[i]|=nls<<5;
        }
    }
    decode_signs(rd,pulses,frame_length,signal_type,quant_offset_type,sum_pulses);
}
