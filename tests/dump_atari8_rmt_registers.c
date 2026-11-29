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
    bool debug=argc==4 && argv[3][0]=='d' && !argv[3][1];
    if ((argc!=3 && !debug) || !*argv[2] || *argv[2]=='-') return 2;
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
        /* ASAP dumps at a video frame boundary, after the last instrument
         * call within that frame for multi-speed modules. */
        uint64_t cycles=(uint64_t)tick*312u*114u +
                        (uint64_t)(player->song.info.engine_speed-1u)*player->interval_cycles;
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
        if (debug) {
            const Atari8RmtVoice *voice=&player->voice[0];
            fprintf(stderr,"tick=%lu pat=%zu row=%u trackvol=%u fp=%u active=%u envnext=%zu looped=%u inst=%04X\n",
                    tick,player->song.sequence_line,player->song.pattern_row,
                    player->track_volume[0],player->volume_fp[0],(unsigned)player->active[0],
                    voice->envelope.offset,(unsigned)voice->envelope.looped,
                    (unsigned)voice->envelope.instrument.address);
        }
    }
    free(data); free(player);
    return ferror(stdout) ? 1 : 0;
}
