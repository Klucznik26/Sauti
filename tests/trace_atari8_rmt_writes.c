/* Exact native RMT POKEY writes for local replay diagnostics.
 * Clock N means N master clocks have elapsed; the write precedes clock N+1.
 * Playback only: the player's normal reset/open is not serialized here. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool capturing, output_failed;
static uint64_t elapsed, events;
#define atari8_core_write trace_core_write
#include "../src/decoders/retro/atari8/atari8_core.c"
#undef atari8_core_write

bool atari8_core_write(Atari8Core *core, uint16_t address, uint8_t value)
{
    bool ok=trace_core_write(core,address,value);
    if(ok && capturing){
        if(++events>300000u || printf("%" PRIu64 " %04X %02X\n",elapsed,(unsigned)address,(unsigned)value)<0)
            output_failed=true;
    }
    return ok;
}

int main(int argc,char **argv)
{
    if(argc<3 || argc>5 || !*argv[2] || *argv[2]=='-')return 2;
    char *end;errno=0;unsigned long count=strtoul(argv[2],&end,10);
    if(errno || *end || !count || count>15000u)return 2;
    bool timed=false,ntsc=false;
    for(int i=3;i<argc;++i){
        if(!strcmp(argv[i],"--timed-writes")&&!timed)timed=true;
        else if(!strcmp(argv[i],"--ntsc")&&!ntsc)ntsc=true;
        else return 2;
    }
    FILE *file=fopen(argv[1],"rb");if(!file)return 2;
    long size;
    if(fseek(file,0,SEEK_END) || (size=ftell(file))<=0 || size>8L*1024*1024 || fseek(file,0,SEEK_SET)){
        fclose(file);return 2;
    }
    uint8_t *data=malloc((size_t)size);Atari8RmtPlayer *player=calloc(1,sizeof *player);
    if(!data || !player){free(data);free(player);fclose(file);return 2;}
    bool ok=fread(data,1,(size_t)size,file)==(size_t)size;
    if(fclose(file))ok=false;
    if(!ok || atari8_rmt_player_open(player,data,(size_t)size,0,48000,ntsc)!=ATARI8_RMT_OK ||
       (timed && atari8_rmt_player_set_timed_writes(player,true)!=ATARI8_RMT_OK)){
        free(data);free(player);return 1;
    }
    uint64_t cycles=(uint64_t)count*player->interval_cycles;
    if(cycles>(uint64_t)player->core.pokey[0].clock_hz*120u){free(data);free(player);return 2;}
    capturing=true;
    for(elapsed=0;elapsed<cycles;elapsed++){
        int16_t pcm[2];bool ready;
        if(atari8_rmt_player_cycle(player,pcm,&ready)!=ATARI8_RMT_OK || output_failed){ok=false;break;}
    }
    if(fflush(stdout)==EOF)ok=false;
    fprintf(stderr,"RMT playback writes=%" PRIu64 " clocks=%" PRIu64 " interval=%u clock=%u schedule=%s reset=player-default\n",
        events,elapsed,(unsigned)player->interval_cycles,(unsigned)player->core.pokey[0].clock_hz,
        timed?"staggered":"simultaneous");
    free(data);free(player);return ok?0:1;
}
