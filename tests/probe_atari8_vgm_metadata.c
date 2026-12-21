/* Test-only bounded metadata observation; no external implementation. */
#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    long size;
    if(fseek(f,0,SEEK_END)||(size=ftell(f))<=0||size>8L*1024*1024||fseek(f,0,SEEK_SET)){
        fclose(f);return 2;
    }
    uint8_t *data=malloc((size_t)size);if(!data){fclose(f);return 2;}
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if(fclose(f))ok=false;
    Atari8VgmInfo info;
    if(!ok||atari8_vgm_parse(data,(size_t)size,&info)!=ATARI8_VGM_OK){free(data);return 1;}
    free(data);
    printf("{\"version\":%u,\"clocks\":[%u,%u],\"volumes\":[%u,%u],\"dual\":%s,\"ticks\":%" PRIu64 ",\"loop_ticks\":%" PRIu64 "}\n",
        info.version,info.clock_hz,info.second_clock_hz,info.chip_volume[0],info.chip_volume[1],
        info.dual_pokey?"true":"false",info.ticks,info.loop_ticks);
    return fflush(stdout)==EOF?2:0;
}
