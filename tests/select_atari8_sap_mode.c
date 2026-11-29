/* Offline compatibility diagnostic; does not create PCM files. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

int main(int argc,char **argv)
{
    if (argc!=3) {
        fprintf(stderr,"Usage: %s INPUT.sap SONG\n",argv[0]);
        return 2;
    }
    char *end;
    errno=0;
    long song=strtol(argv[2],&end,10);
    if (errno || end==argv[2] || *end || song<0 || song>255) return 2;
    FILE *in=fopen(argv[1],"rb");
    if (!in) { perror(argv[1]); return 2; }
    if (fseek(in,0,SEEK_END)) { fclose(in); return 2; }
    long n=ftell(in);
    if (n<=0 || n>8L*1024*1024 || fseek(in,0,SEEK_SET)) {
        fclose(in); return 2;
    }
    uint8_t *data=malloc((size_t)n);
    if (!data) { fclose(in); return 2; }
    bool ok=fread(data,1,(size_t)n,in)==(size_t)n;
    if (fclose(in)) ok=false;
    if (!ok) { free(data); return 2; }
    bool restart=false;
    Atari8SapbResult r=atari8_sapb_select_mode(data,(size_t)n,(int)song,
        48000,5999999u,&restart);
    free(data);
    if (r!=ATARI8_SAPB_OK) {
        fprintf(stderr,"Selection failed: status %d\n",(int)r);
        return 1;
    }
    puts(restart?"frame-restart":"standard");
    return 0;
}
