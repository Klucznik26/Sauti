/* Diagnostic entry-point enumeration for an external RMT corpus. */
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc,char **argv)
{
    FILE *f; long size; uint8_t *data; Atari8RmtInfo info; Atari8RmtSubsongs songs;
    if ((argc!=2 && !(argc==3 && !strcmp(argv[2],"--recover"))) || !(f=fopen(argv[1],"rb"))) return 2;
    if (fseek(f,0,SEEK_END) || (size=ftell(f))<=0 || size>8L*1024L*1024L || fseek(f,0,SEEK_SET)) {
        fclose(f); return 2;
    }
    data=malloc((size_t)size);
    if (!data) { fclose(f); return 2; }
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if (fclose(f)) ok=false;
    if (!ok) { free(data); return 2; }
    Atari8RmtResult r=atari8_rmt_parse(data,(size_t)size,&info);
    if (r==ATARI8_RMT_OK) r=argc==3 ? atari8_rmt_subsongs_recover(&info,&songs) : atari8_rmt_subsongs(&info,&songs);
    if (r!=ATARI8_RMT_OK) { fprintf(stderr,"RMT enumeration status=%d\n",(int)r); free(data); return 1; }
    printf("%zu",songs.count);
    for (size_t i=0;i<songs.count;++i) printf(" %u",songs.start_lines[i]);
    putchar('\n'); free(data); return 0;
}
