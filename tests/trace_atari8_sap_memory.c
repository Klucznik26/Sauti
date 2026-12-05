/* Diagnostic only: sample a bounded RAM range at SAP player boundaries. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool number(const char *s, unsigned long max, unsigned long *value)
{
    char *end;
    unsigned long v;
    errno=0;
    if (!s || !*s || *s=='-') return false;
    v=strtoul(s,&end,0);
    if (errno || *end || v>max) return false;
    *value=v;
    return true;
}

int main(int argc, char **argv)
{
    unsigned long song, start, count, intervals;
    uint8_t *data;
    long size;
    Atari8Sapb *player;
    FILE *file;
    if (argc!=6 || !number(argv[2],255,&song) ||
        !number(argv[3],65535,&start) || !number(argv[4],65536,&count) ||
        !count || start+count>65536 || !number(argv[5],100000,&intervals)) {
        fprintf(stderr,"usage: %s FILE.sap SONG ADDRESS COUNT INTERVALS\n",argv[0]);
        return 2;
    }
    file=fopen(argv[1],"rb");
    if (!file) return 2;
    if (fseek(file,0,SEEK_END) || (size=ftell(file))<=0 ||
        size>8L*1024*1024 || fseek(file,0,SEEK_SET)) {
        fclose(file); return 2;
    }
    data=malloc((size_t)size);
    player=malloc(sizeof(*player));
    if (!data || !player) { fclose(file); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,file)==(size_t)size;
    if (fclose(file)) ok=false;
    if (!ok || atari8_sapb_open(player,data,(size_t)size,(int)song,48000,NULL,NULL)
               !=ATARI8_SAPB_OK) {
        free(data); free(player); return 1;
    }
    free(data);
    for (unsigned long frame=0;frame<=intervals;++frame) {
        printf("%lu",frame);
        for (unsigned long i=0;i<count;++i)
            printf("\t%02x",player->machine.ram[start+i]);
        putchar('\n');
        if (frame!=intervals && atari8_sapb_interval(player)!=ATARI8_SAPB_OK) {
            free(player); return 1;
        }
    }
    free(player);
    return ferror(stdout) ? 1 : 0;
}
