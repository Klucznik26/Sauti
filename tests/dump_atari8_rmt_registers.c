/* Bounded register trace of the experimental RMT player. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    FILE *file;
    uint8_t *data;
    Atari8RmtPlayer *player;
    long size;
    unsigned long ticks;
    char *end;
    int16_t frame[2];
    if (argc!=3 || !*argv[2] || *argv[2]=='-') return 2;
    errno=0; ticks=strtoul(argv[2],&end,10);
    if (errno || *end || !ticks || ticks>15000) return 2;
    file=fopen(argv[1],"rb");
    if (!file) return 2;
    if (fseek(file,0,SEEK_END) || (size=ftell(file))<=0 || size>8L*1024*1024 ||
        fseek(file,0,SEEK_SET)) { fclose(file); return 2; }
    data=malloc((size_t)size); player=malloc(sizeof(*player));
    if (!data || !player) { fclose(file); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,file)==(size_t)size;
    if (fclose(file)) ok=false;
    if (!ok || atari8_rmt_player_open(player,data,(size_t)size,0,48000,false)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    for (unsigned long tick=0;tick<ticks;++tick) {
        uint64_t cycles=(uint64_t)tick*312u*114u;
        uint64_t target=cycles*48000u/player->pcm.clock_hz+1u;
        while (player->frames<target) {
            Atari8RmtResult r=atari8_rmt_player_next(player,frame);
            if (r!=ATARI8_RMT_OK) {
                fprintf(stderr,"tick %lu status %d\n",tick,(int)r);
                free(data); free(player); return 1;
            }
        }
        printf("%lu",tick);
        for (unsigned chip=0;chip<atari8_core_channels(&player->core);++chip) {
            for (unsigned ch=0;ch<4;++ch)
                printf(" %02X %02X",player->core.pokey[chip].audf[ch],player->core.pokey[chip].audc[ch]);
            printf(" %02X",player->core.pokey[chip].audctl);
        }
        putchar('\n');
    }
    free(data); free(player);
    return ferror(stdout) ? 1 : 0;
}
