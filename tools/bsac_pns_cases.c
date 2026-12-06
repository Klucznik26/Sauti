/* PNS oracle/native comparison driver. Same input cases, independent calls.
 * REF uses external ISO code with explicit 32-bit RNG normalization in a
 * temporary build copy; native uses only the Sauti noise implementation. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef BSAC_PNS_REF
#include "allHandles.h"
#include "block.h"
#include "sam_dec.h"
#else
#include "sauti_aac_bsac.h"
#endif
int main(int argc,char **argv){
    FILE *f,*out;unsigned rate,block,ch,bands,pattern,frames,seed;
    static const unsigned rates[12]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
    if(argc!=3||!(f=fopen(argv[1],"r")))return 2;
    out=fopen(argv[2],"wb");if(!out){fclose(f);return 2;}
    for(;;){
        int read=fscanf(f,"%u%u%u%u%u%u%u",&rate,&block,&ch,&bands,&pattern,&frames,&seed);
        if(read==EOF&&!ferror(f))break;
        if(read!=7)return 1;
        unsigned grouping=0,groups=1,lengths[8]={1,0,0,0,0,0,0,0};
#ifdef BSAC_PNS_SHORT
        grouping=block;block=1024;
        if(grouping>127||bands>8)return 1;
        for(unsigned w=0;w<7;w++){if(!(grouping&(1u<<(6u-w))))groups++;lengths[groups-1u]++;}
#else
        (void)grouping;
#endif
        if(read!=7||rate>=12||(block!=1024&&block!=960)||ch<1||ch>2||bands>40||pattern>2||frames>32)return 1;
#ifdef BSAC_PNS_REF
        {int noise[2][MAX_SCFAC_BANDS]={{0}},mode[MAX_SCFAC_BANDS]={0},sf[2][MAX_SCFAC_BANDS]={{0}};
        double spectrum[2][1024];unsigned frame,c,b,i,g;
        extern void bsac_ref_pns_seed(unsigned seed);
        sam_decode_init(rates[rate],block);bsac_ref_pns_seed(seed);
        for(c=0;c<ch;c++)for(g=0;g<groups;g++)for(b=0;b<bands;b++){
            noise[c][g*bands+b]=pattern==0||((b+c+g)%3u!=0);sf[c][g*bands+b]=(int)b-16+(int)c*4+(int)g;
        }
        for(frame=0;frame<frames;frame++){
            for(c=0;c<2;c++)for(i=0;i<1024;i++)spectrum[c][i]=0.125;
#ifdef BSAC_PNS_SHORT
            {int lens[8];for(g=0;g<groups;g++)lens[g]=(int)lengths[g];
            sam_pns(bands,EIGHT_SHORT_SEQUENCE,groups,lens,noise,mode,spectrum,sf,ch);}
#else
            sam_pns(bands,noise,mode,spectrum,sf,ch);
#endif
            for(c=0;c<ch;c++)if(fwrite(spectrum[c],sizeof(double),block,out)!=block)return 1;
        }}
#else
        {SautiAacBsacConfig config={0};SautiAacBsacHeader h={0};SautiAacBsacSpectrum q={0};float spectrum[2][1024];uint32_t rng=seed;
        config.rate_index=rate;config.sample_rate=rates[rate];config.frame_samples=block;config.channels=ch;
        h.ics.window_count=1;h.ics.group_count=groups;h.ics.max_sfb=bands;
#ifdef BSAC_PNS_SHORT
        h.ics.window_sequence=2;h.ics.window_count=8;
#endif
        for(unsigned g=0;g<groups;g++)h.ics.group_length[g]=(uint8_t)lengths[g];
        q.channels=ch;q.frame_samples=block;
        for(unsigned c=0;c<ch;c++)for(unsigned g=0;g<groups;g++)for(unsigned b=0;b<bands;b++){
            q.noise[c][g][b]=(uint8_t)(pattern==0||((b+c+g)%3u!=0));q.scalefactor[c][g][b]=(int16_t)((int)b-16+(int)c*4+(int)g);
        }
        for(unsigned frame=0;frame<frames;frame++){
            for(unsigned c=0;c<2;c++)for(unsigned i=0;i<1024;i++)spectrum[c][i]=0.125f;
            if(sauti_aac_bsac_pns_apply(&config,&h,&q,&rng,spectrum)!=1)return 1;
            for(unsigned c=0;c<ch;c++)for(unsigned i=0;i<block;i++){double v=spectrum[c][i];if(fwrite(&v,sizeof v,1,out)!=1)return 1;}
        }}
#endif
    }
    {int bad=fclose(f);bad|=fclose(out);return bad?1:0;}
}
