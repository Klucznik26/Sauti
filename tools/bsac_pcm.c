/* Decode raw BSAC AUs to interleaved native float32 PCM, without containers. */
#include "sauti_aac_bsac.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    FILE *f,*out;uint8_t asc[256],au[2047],header[4];float pcm[2048];size_t size;
    SautiAacBsacConfig config;SautiAacBsacState state;unsigned target=0,frames=0;int esc=getenv("BSAC_ESC")!=NULL;
    if(argc!=4)return 2;
    if(getenv("BSAC_TARGET")){char *end;unsigned long v=strtoul(getenv("BSAC_TARGET"),&end,10);if(*end||(v&&v<16)||v>79)return 2;target=(unsigned)v;}
    f=fopen(argv[1],"rb");if(!f)return 2;
    size=fread(asc,1,sizeof asc,f);if(ferror(f)||!feof(f)){fclose(f);return 1;}fclose(f);
    if((esc?sauti_aac_bsac_esc_asc_parse(asc,size,&config):sauti_aac_bsac_asc_parse(asc,size,&config))!=1||!sauti_aac_bsac_state_init(&state,&config))return 1;
    f=fopen(argv[2],"rb");if(!f)return 2;
    out=fopen(argv[3],"wb");if(!out){fclose(f);return 2;}
    for(;;){
        uint32_t length;
        size=fread(header,1,4,f);if(!size&&!ferror(f))break;
        if(size!=4)goto fail;
        length=((uint32_t)header[0]<<24)|((uint32_t)header[1]<<16)|((uint32_t)header[2]<<8)|header[3];
        if(!length||length>sizeof au||fread(au,1,length,f)!=length)goto fail;
        if(esc){
            uint8_t storage[6][2047];SautiAacBsacEsc cls[6];size_t pos=0;
            for(unsigned c=0;c<6;c++){
                size_t n=c==5?length*8u-pos:1u+2u*c;
                memset(storage[c],0xff,sizeof storage[c]);
                for(size_t b=0;b<n;b++){
                    unsigned bit=(au[(pos+b)/8u]>>(7u-(pos+b)%8u))&1u;
                    uint8_t mask=(uint8_t)(1u<<(7u-b%8u));
                    storage[c][b/8u]=(uint8_t)((storage[c][b/8u]&~mask)|(bit?mask:0));
                }
                cls[c].data=storage[c];cls[c].bytes=(n+7u)/8u;cls[c].bits=n;pos+=n;
            }
            if(sauti_aac_bsac_esc_decode(&state,cls,6,target,pcm)!=1)goto fail;
        }else if(getenv("BSAC_VERIFY_HISTORY") && frames%31u==0){
            SautiAacBsacState snapshot=state,copy=state;
            float reference[2048],untouched[2048];
            uint8_t first=au[0],second=au[1];
            for(unsigned i=0;i<2048;i++)pcm[i]=13.0f;
            memcpy(untouched,pcm,sizeof pcm);
            au[0]=0;au[1]&=31u;
            if(sauti_aac_bsac_decode(&state,au,length,target,pcm)!=0 ||
               memcmp(&snapshot,&state,sizeof state)||memcmp(pcm,untouched,sizeof pcm))goto fail;
            au[0]=first;au[1]=second;
            if(sauti_aac_bsac_decode(&copy,au,length,target,reference)!=1 ||
               sauti_aac_bsac_decode(&state,au,length,target,pcm)!=1 ||
               memcmp(&copy,&state,sizeof state)||memcmp(pcm,reference,config.channels*config.frame_samples*sizeof(float)))goto fail;
        }else if(sauti_aac_bsac_decode(&state,au,length,target,pcm)!=1){fprintf(stderr,"PCM failed at frame %u\n",frames);goto fail;}
        size=(size_t)config.channels*config.frame_samples;
        if(fwrite(pcm,sizeof(float),size,out)!=size)goto fail;
        frames++;
    }
    {int bad=fclose(f);bad|=fclose(out);return bad||!frames?1:0;}
fail:
    fclose(f);fclose(out);return 1;
}
