/* Check a predicted tracker-control cycle against later register output. */
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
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

static bool check_reconfigure(const uint8_t *data, size_t size, const Atari8RmtTuning *tuning)
{
    Atari8RmtStream *a=NULL, *b=NULL;
    uint64_t before=0, after=0, fresh=0, retained=0;
    int16_t actual[128][2], expected[128][2];
    size_t produced_a=0, produced_b=0;
    Atari8RmtControlCycle old={0},current={0},other={0};
    bool ok=atari8_rmt_stream_open(&a,data,size,0,8000,false)==ATARI8_RMT_OK &&
        atari8_rmt_stream_open(&b,data,size,0,8000,false)==ATARI8_RMT_OK &&
        atari8_rmt_stream_set_control_cycle_limit(a,1,1100)==ATARI8_RMT_OK &&
        atari8_rmt_stream_control_cycle(a,&old) &&
        atari8_rmt_stream_length(a,&before) &&
        atari8_rmt_stream_set_tuning(a,tuning)==ATARI8_RMT_LIMIT &&
        atari8_rmt_stream_control_cycle(a,&current) && current.intro_ticks==old.intro_ticks && current.loop_ticks==old.loop_ticks &&
        atari8_rmt_stream_length(a,&retained) && retained==before &&
        atari8_rmt_stream_read(a,actual,128,&produced_a)==ATARI8_RMT_OK && produced_a==128 &&
        atari8_rmt_stream_read(b,expected,128,&produced_b)==ATARI8_RMT_OK && produced_b==128 &&
        !memcmp(actual,expected,sizeof(actual)) &&
        atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK && atari8_rmt_stream_seek(b,0)==ATARI8_RMT_OK &&
        atari8_rmt_stream_set_control_cycle_limit(a,1,50000)==ATARI8_RMT_OK &&
        atari8_rmt_stream_set_tuning(a,tuning)==ATARI8_RMT_OK &&
        atari8_rmt_stream_control_cycle(a,&current) && current.intro_ticks!=old.intro_ticks &&
        atari8_rmt_stream_length(a,&after) && after!=before &&
        atari8_rmt_stream_set_tuning(b,tuning)==ATARI8_RMT_OK &&
        atari8_rmt_stream_set_control_cycle_limit(b,1,50000)==ATARI8_RMT_OK &&
        atari8_rmt_stream_control_cycle(b,&other) && other.intro_ticks==current.intro_ticks && other.loop_ticks==current.loop_ticks &&
        atari8_rmt_stream_length(b,&fresh) && fresh==after &&
        atari8_rmt_stream_set_tuning(a,NULL)==ATARI8_RMT_OK &&
        atari8_rmt_stream_control_cycle(a,&current) && current.intro_ticks==old.intro_ticks && current.loop_ticks==old.loop_ticks &&
        atari8_rmt_stream_length(a,&retained) && retained==before;
    atari8_rmt_stream_close(a);
    atari8_rmt_stream_close(b);
    return ok;
}

int main(int argc, char **argv)
{
    Atari8RmtPlayer a,b;
    Atari8RmtTuning tuning={0};
    Atari8RmtControlCycle cycle;
    Atari8RmtResult result;
    bool ntsc=false, custom=false, reconfigure=false;
    if (argc<2) return 2;
    for (int i=2;i<argc;++i) {
        if (!strcmp(argv[i],"--ntsc") && !ntsc) ntsc=true;
        else if (!strcmp(argv[i],"--tuning") && !custom) custom=true;
        else if (!strcmp(argv[i],"--reconfigure") && !reconfigure) reconfigure=true;
        else return 2;
    }
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    if (fseek(f,0,SEEK_END)) { fclose(f); return 2; }
    long size=ftell(f);
    if (size<=0 || size>8*1024*1024 || fseek(f,0,SEEK_SET)) { fclose(f); return 2; }
    uint8_t *data=malloc((size_t)size);
    if (!data) { fclose(f); return 2; }
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if (fclose(f)) ok=false;
    if (!ok || atari8_rmt_player_open(&a,data,(size_t)size,0,48000,ntsc)!=ATARI8_RMT_OK) {
        free(data); return 2;
    }
    if (custom || reconfigure) {
        tuning.present=ATARI8_RMT_TUNING_PURE;
        for (unsigned i=0;i<61u;++i) tuning.pure[i]=(uint8_t)(3u*i);
        if (reconfigure && !check_reconfigure(data,(size_t)size,&tuning)) { free(data); return 7; }
        if (custom && atari8_rmt_player_set_tuning(&a,&tuning)!=ATARI8_RMT_OK) { free(data); return 2; }
    }
    result=atari8_rmt_player_control_cycle(&a,50000,&cycle);
    if (result==ATARI8_RMT_LIMIT) { free(data); return 3; }
    if (result!=ATARI8_RMT_OK) { free(data); return 4; }
    for (uint64_t i=0;i<cycle.intro_ticks;++i)
        if (atari8_rmt_player_register_tick(&a)!=ATARI8_RMT_OK) { free(data); return 5; }
    b=a;
    for (uint64_t i=0;i<cycle.loop_ticks;++i)
        if (atari8_rmt_player_register_tick(&b)!=ATARI8_RMT_OK) { free(data); return 5; }
    for (unsigned i=0;i<1024u;++i) {
        if (!same_registers(&a,&b)) {
            fprintf(stderr,"control-cycle register mismatch at tick %u\n",i);
            free(data); return 6;
        }
        if (atari8_rmt_player_register_tick(&a)!=ATARI8_RMT_OK ||
            atari8_rmt_player_register_tick(&b)!=ATARI8_RMT_OK) { free(data); return 5; }
    }
    free(data);
    return 0;
}
