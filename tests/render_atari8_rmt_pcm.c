/* Bounded raw PCM diagnostic for local RMT comparison. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include "atari8_startup_events.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    FILE *input, *output;
    uint8_t *data;
    Atari8RmtPlayer *player;
    long size;
    unsigned long seconds, diagnostic_clock=0, preroll=0, subsong=0;
    char *end;
    int16_t frame[2];
    bool timed=false, command7=false, explicit_preroll=false, init_trace=false, explicit_subsong=false;
    const char *init_events=NULL;
    Atari8RmtTuning tuning={0};
    if (argc<4 || argc>9 || !*argv[3] || *argv[3]=='-') return 2;
    errno=0; seconds=strtoul(argv[3],&end,10);
    if (errno || *end || !seconds || seconds>120) return 2;
    for (int i=4;i<argc;++i) {
        if (!strncmp(argv[i],"--init-events=",14)) {
            if (init_events || !argv[i][14]) return 2;
            init_events=argv[i]+14; continue;
        }
        if (!strncmp(argv[i],"--subsong=",10)) {
            const char *value=argv[i]+10;
            if (explicit_subsong || !*value || *value=='-') return 2;
            errno=0; subsong=strtoul(value,&end,10);
            if (errno || *end || subsong>255u) return 2;
            explicit_subsong=true; continue;
        }
        if (!strncmp(argv[i],"--preroll=",10)) {
            const char *value=argv[i]+10;
            if (explicit_preroll || !*value || *value=='-') return 2;
            errno=0; preroll=strtoul(value,&end,10);
            if (errno || *end || preroll>1000000u) return 2;
            explicit_preroll=true; continue;
        }
        if (!strcmp(argv[i],"--timed-writes")) { if (timed) return 2; timed=true; continue; }
        if (!strcmp(argv[i],"--init-trace")) { if (init_trace) return 2; init_trace=true; continue; }
        if (!strcmp(argv[i],"--command7-audctl")) { if (command7) return 2; command7=true; continue; }
        if (diagnostic_clock || !*argv[i] || *argv[i]=='-') return 2;
        errno=0; diagnostic_clock=strtoul(argv[i],&end,10);
        if (errno || *end || diagnostic_clock<1700000u || diagnostic_clock>1850000u) return 2;
    }
    if ((init_trace && explicit_preroll) || (init_events && (init_trace || explicit_preroll))) return 2;
    input=fopen(argv[1],"rb");
    if (!input) return 2;
    if (fseek(input,0,SEEK_END) || (size=ftell(input))<=0 || size>8L*1024*1024 ||
        fseek(input,0,SEEK_SET)) { fclose(input); return 2; }
    data=malloc((size_t)size); player=malloc(sizeof(*player));
    if (!data || !player) { fclose(input); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,input)==(size_t)size;
    if (fclose(input)) ok=false;
    size_t start_line=0;
    if (ok && explicit_subsong) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs songs;
        ok=atari8_rmt_parse(data,(size_t)size,&info)==ATARI8_RMT_OK &&
            atari8_rmt_subsongs_recover(&info,&songs)==ATARI8_RMT_OK && subsong<songs.count;
        if (ok) start_line=songs.start_lines[subsong];
    }
    if (!ok || atari8_rmt_player_open(player,data,(size_t)size,start_line,48000,false)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (explicit_subsong) fprintf(stderr,"RMT selection: subsong=%lu start_line=%zu\n",subsong,start_line);
    if (init_events) {
        FILE *events=fopen(init_events,"r");
        unsigned count=0;
        uint32_t clocks=0;
        bool replayed=events && atari8_startup_events(&player->core,events,&count,&clocks);
        if (events && fclose(events)) replayed=false;
        if (!replayed) { free(data); free(player); return 2; }
        fprintf(stderr,"Observed INIT replay: %u writes, %u clocks (diagnostic only)\n",count,clocks);
    }
    /* Approximation of one observed ASAP mono initialization. These are
     * instruction-entry estimates, not verified bus-cycle timestamps; this
     * diagnostic does not run the original player or establish hardware state. */
    if (init_trace) {
        atari8_core_step(&player->core,3230);
        atari8_core_write(&player->core,8,0);
        atari8_core_step(&player->core,6);
        atari8_core_write(&player->core,15,3);
        atari8_core_step(&player->core,7);
        for (int reg=8;reg>=0;--reg) {
            atari8_core_write(&player->core,(uint16_t)reg,0);
            if (reg) atari8_core_step(&player->core,10);
        }
        atari8_core_step(&player->core,35568-3323);
    }
    /* Advance silent initial POKEY state without advancing the PCM timeline.
     * This is a startup-phase diagnostic, not a playback default. */
    if (explicit_preroll) atari8_core_step(&player->core,(uint32_t)preroll);
    /* Diagnostic-only timebase experiment; no production player change. */
    if (diagnostic_clock) {
        player->pcm.clock_hz=(uint32_t)diagnostic_clock;
        player->pcm.clock_units=(uint32_t)diagnostic_clock;
        player->pcm.cycle_units=player->pcm.rate;
    }
    if (timed && atari8_rmt_player_set_timed_writes(player,true)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (command7) {
        tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
        if (atari8_rmt_player_set_tuning(player,&tuning)!=ATARI8_RMT_OK) {
            free(data); free(player); return 1;
        }
    }
    output=fopen(argv[2],"wb");
    if (!output) { free(data); free(player); return 2; }
    unsigned channels=player->song.info.channels==8u ? 2u : 1u;
    for (unsigned long n=0;n<seconds*48000u;++n) {
        if (atari8_rmt_player_next(player,frame)!=ATARI8_RMT_OK) { ok=false; break; }
        for (unsigned ch=0;ch<channels;++ch) {
            uint16_t sample=(uint16_t)frame[ch];
            uint8_t bytes[2]={(uint8_t)sample,(uint8_t)(sample>>8)};
            if (fwrite(bytes,1,2,output)!=2) { ok=false; break; }
        }
        if (!ok) break;
    }
    if (fclose(output)) ok=false;
    free(data); free(player);
    return ok ? 0 : 1;
}
