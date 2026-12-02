/* Compare register output across the shorter sequencer cycle. */
#include "../src/decoders/retro/atari8/atari8_rmt_cycle.h"
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool same_registers(const Atari8RmtPlayer *a, const Atari8RmtPlayer *b)
{
    for (unsigned i=0;i<atari8_core_channels(&a->core);++i) {
        const Atari8Pokey *x=&a->core.pokey[i], *y=&b->core.pokey[i];
        if (memcmp(x->audf,y->audf,4) || memcmp(x->audc,y->audc,4) ||
            x->audctl!=y->audctl || x->skctl!=y->skctl) return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    if (argc!=2) return 2;
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    if (fseek(f,0,SEEK_END)) { fclose(f); return 2; }
    long size=ftell(f);
    if (size<=0 || size>8*1024*1024 || fseek(f,0,SEEK_SET)) { fclose(f); return 2; }
    uint8_t *data=malloc((size_t)size);
    if (!data) { fclose(f); return 2; }
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if (fclose(f)) ok=false;
    Atari8RmtInfo info;
    Atari8RmtCycle sequence;
    Atari8RmtControlCycle control;
    Atari8RmtPlayer a,b;
    if (!ok || atari8_rmt_parse(data,(size_t)size,&info)!=ATARI8_RMT_OK) { free(data); return 2; }
    size_t start=atari8_rmt_default_line(&info);
    if (atari8_rmt_player_open(&a,data,(size_t)size,start,48000,info.metadata_ntsc)!=ATARI8_RMT_OK ||
        atari8_rmt_analyze_cycle(&info,start,100000,&sequence)!=ATARI8_RMT_OK ||
        atari8_rmt_player_control_cycle(&a,1000000,&control)!=ATARI8_RMT_OK) { free(data); return 3; }
    for (uint64_t i=0;i<control.intro_ticks;++i)
        if (atari8_rmt_player_register_tick(&a)!=ATARI8_RMT_OK) { free(data); return 4; }
    b=a;
    for (uint64_t i=0;i<sequence.loop_ticks;++i)
        if (atari8_rmt_player_register_tick(&b)!=ATARI8_RMT_OK) { free(data); return 4; }
    uint64_t different=0, first=0;
    for (uint64_t i=0;i<control.loop_ticks;++i) {
        if (!same_registers(&a,&b)) { if (!different) first=i; ++different; }
        if (atari8_rmt_player_register_tick(&a)!=ATARI8_RMT_OK ||
            atari8_rmt_player_register_tick(&b)!=ATARI8_RMT_OK) { free(data); return 4; }
    }
    printf("sequence loop=%" PRIu64 ", control intro=%" PRIu64 ", control loop=%" PRIu64
           ", differing register ticks=%" PRIu64,sequence.loop_ticks,control.intro_ticks,control.loop_ticks,different);
    if (different) printf(", first=%" PRIu64,first);
    putchar('\n');
    free(data);
    return 0;
}
