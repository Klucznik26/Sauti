/* Optional real-module digital POKEY comparison against local c012294.
 * Reference source/music are supplied locally and are not bundled. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include "c012294.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Capture the actual writes performed by the player, including scheduled
 * and SKCTL writes. The renamed implementation is exactly the production
 * core; this test wrapper is linked instead of a separate atari8_core.o. */
typedef struct { uint8_t chip, reg, value; } CapturedWrite;
static CapturedWrite captured[64];
static unsigned captured_count;
static bool capture_overflow;
#define atari8_core_write reference_probe_core_write
#include "../src/decoders/retro/atari8/atari8_core.c"
#undef atari8_core_write

bool atari8_core_write(Atari8Core *core, uint16_t address, uint8_t value)
{
    if (captured_count<sizeof(captured)/sizeof(captured[0])) {
        CapturedWrite *write=&captured[captured_count++];
        write->chip=(uint8_t)(core->stereo && (address&0x10u) ? 1u : 0u);
        write->reg=(uint8_t)(address&15u);
        write->value=value;
    } else capture_overflow=true;
    return reference_probe_core_write(core,address,value);
}

int main(int argc, char **argv)
{
    FILE *input; long size; uint8_t *data; Atari8RmtInfo info; Atari8RmtPlayer *player;
    char *end; unsigned long cycles; bool align=false, timed=false, strict=false;
    if (argc<3 || argc>6 || !*argv[2] || *argv[2]=='-') return 2;
    errno=0; cycles=strtoul(argv[2],&end,10);
    if (errno || *end || !cycles || cycles>212813640ul) return 2;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--align") && !align) align=true;
        else if (!strcmp(argv[i],"--timed-writes") && !timed) timed=true;
        else if (!strcmp(argv[i],"--strict") && !strict) strict=true;
        else return 2;
    }
    input=fopen(argv[1],"rb"); if (!input) return 2;
    if (fseek(input,0,SEEK_END) || (size=ftell(input))<=0 || size>8L*1024*1024 ||
        fseek(input,0,SEEK_SET)) { fclose(input); return 2; }
    data=malloc((size_t)size); player=calloc(1,sizeof(*player));
    if (!data || !player) { fclose(input); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,input)==(size_t)size;
    if (fclose(input)) ok=false;
    if (!ok || atari8_rmt_parse(data,(size_t)size,&info)!=ATARI8_RMT_OK ||
        atari8_rmt_player_open(player,data,(size_t)size,atari8_rmt_default_line(&info),48000,false)!=ATARI8_RMT_OK ||
        (timed && atari8_rmt_player_set_timed_writes(player,true)!=ATARI8_RMT_OK)) {
        fprintf(stderr,"cannot open RMT for PAL reference comparison\n"); free(data); free(player); return 1;
    }
    unsigned chips=player->core.stereo ? 2u : 1u;
    ad_pokey reference[2];
    for (unsigned chip=0;chip<chips;++chip) {
        ad_pokey_init(&reference[chip],1773447u,48000u);
        ad_pokey_write(&reference[chip],15,3);
        if (align) { player->core.pokey[chip].phase28=3u; player->core.pokey[chip].phase114=30u; }
    }
    uint64_t mismatches[2][6]={{0}}, first[2][6]={{0}};
    uint64_t total_writes=0; bool failed=false;
    for (unsigned long cycle=0;cycle<cycles;++cycle) {
        int16_t pcm[2]; bool ready; captured_count=0; capture_overflow=false;
        Atari8RmtResult result=atari8_rmt_player_cycle(player,pcm,&ready);
        if (result!=ATARI8_RMT_OK || capture_overflow) {
            fprintf(stderr,"player failed at cycle %lu (status %u, write overflow %u)\n",
                    cycle,(unsigned)result,(unsigned)capture_overflow); failed=true; break;
        }
        total_writes+=captured_count;
        for (unsigned i=0;i<captured_count;++i)
            ad_pokey_write(&reference[captured[i].chip],captured[i].reg,captured[i].value);
        for (unsigned chip=0;chip<chips;++chip) {
            ad_pokey_advance(&reference[chip],1);
            for (unsigned voice=0;voice<6u;++voice) {
                unsigned actual=voice<4u ? player->core.pokey[chip].output[voice] :
                    player->core.pokey[chip].filter_latch[voice-4u];
                unsigned expected=voice<4u ? reference[chip].out[voice] :
                    reference[chip].highpass_latch[voice-4u];
                if (actual!=expected) {
                    if (!mismatches[chip][voice]) first[chip][voice]=cycle;
                    ++mismatches[chip][voice];
                }
            }
        }
    }
    printf("PAL cycles=%lu chips=%u writes=%llu alignment=%s schedule=%s\n",cycles,chips,
           (unsigned long long)total_writes,align ? "manual" : "native reset",timed ? "timed" : "default");
    for (unsigned chip=0;chip<chips;++chip) for (unsigned voice=0;voice<6u;++voice) {
        printf("chip=%u %s=%u differing=%llu",chip,voice<4u ? "voice" : "filter",
               voice<4u ? voice : voice-4u,(unsigned long long)mismatches[chip][voice]);
        if (mismatches[chip][voice]) printf(" first=%llu",(unsigned long long)first[chip][voice]);
        putchar('\n');
        if (strict && mismatches[chip][voice]) failed=true;
    }
    free(data); free(player);
    return failed ? 1 : 0;
}
