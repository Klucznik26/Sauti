/* Native complete-AU -> quantized BSAC spectrum probe (JSON vectors). */
#include "sauti_aac_bsac.h"
#include <stdio.h>
#include <stdlib.h>
static void value(int v) { printf(",%d",v); }
int main(int argc,char **argv) {
    FILE *f;uint8_t asc[256],au[2047],header[4];size_t size;unsigned target=0,frames=0;
    SautiAacBsacConfig c;SautiAacBsacSpectrum output;
    if (argc!=3) return 2;
    if (getenv("BSAC_TARGET")) {
        char *end;unsigned long v=strtoul(getenv("BSAC_TARGET"),&end,10);
        if (*end || (v && v<16) || v>79) return 2;
        target=(unsigned)v;
    }
    f=fopen(argv[1],"rb");if (!f) return 2;
    size=fread(asc,1,sizeof asc,f);if(ferror(f)||!feof(f)){fclose(f);return 1;}fclose(f);
    if (sauti_aac_bsac_asc_parse(asc,size,&c)!=1) return 1;
    f=fopen(argv[2],"rb");if(!f)return 2;
    for (;;) {
        SautiAacBsacHeader h;uint32_t length;
        size=fread(header,1,4,f);if(!size&&!ferror(f))break;
        if(size!=4){fclose(f);return 1;}
        length=((uint32_t)header[0]<<24)|((uint32_t)header[1]<<16)|((uint32_t)header[2]<<8)|header[3];
        if(!length||length>sizeof au||fread(au,1,length,f)!=length||
            sauti_aac_bsac_header_parse(&c,au,length,&h)!=1||
            sauti_aac_bsac_spectrum_decode(&c,au,length,target,&output)!=1){fprintf(stderr,"spectrum failed at frame %u\n",frames);fclose(f);return 1;}
        printf("[%u,%u",c.channels,c.frame_samples);
        for(unsigned ch=0;ch<c.channels;ch++)for(unsigned i=0;i<c.frame_samples;i++)value(output.quantized[ch][i]);
        for(unsigned ch=0;ch<c.channels;ch++)for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<h.ics.max_sfb;b++)value(output.scalefactor[ch][g][b]);
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<h.ics.max_sfb;b++)value(output.ms[g][b]);
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<h.ics.max_sfb;b++)value(output.intensity[g][b]);
        for(unsigned ch=0;ch<c.channels;ch++)for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<h.ics.max_sfb;b++)value(output.noise[ch][g][b]);
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<h.ics.max_sfb;b++)value(output.noise_mode[g][b]);
        puts("]");frames++;
    }
    if(fclose(f)||!frames||ferror(stdout))return 1;
    return 0;
}
