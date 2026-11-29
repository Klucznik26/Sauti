/* Bounded register trace of the experimental RMT player. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Diagnostic-only portable data container: RMTT2, flags, per-distortion
 * mask, 3x61 byte tables, 61 little-endian words, 8x61 tables, 8 dispatch
 * bytes, 8 silent bytes, silent linked mask and 8 little-endian silent words.
 * Generated reference data stays outside the repository. */
static bool load_tuning(const char *path, Atari8RmtTuning *tuning)
{
    uint8_t raw[833];
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    bool ok=fread(raw,1,sizeof(raw),file)==sizeof(raw) && fgetc(file)==EOF && !ferror(file);
    if (fclose(file)) ok=false;
    if (!ok || memcmp(raw,"RMTT2",5)) return false;
    memset(tuning,0,sizeof(*tuning));
    tuning->present=raw[5]; tuning->per_distortion_mask=raw[6];
    size_t offset=7;
    memcpy(tuning->pure,raw+offset,61); offset+=61;
    memcpy(tuning->bass_c,raw+offset,61); offset+=61;
    memcpy(tuning->bass_e,raw+offset,61); offset+=61;
    for (unsigned i=0;i<61;++i) {
        tuning->bass16[i]=(uint16_t)((unsigned)raw[offset]|((unsigned)raw[offset+1u]<<8)); offset+=2;
    }
    memcpy(tuning->per_distortion,raw+offset,8u*61u); offset+=8u*61u;
    memcpy(tuning->dispatch,raw+offset,8); offset+=8;
    memcpy(tuning->silent8,raw+offset,8); offset+=8;
    tuning->silent16_mask=raw[offset++];
    for (unsigned i=0;i<8;++i) {
        tuning->silent16[i]=(uint16_t)((unsigned)raw[offset]|((unsigned)raw[offset+1u]<<8)); offset+=2;
    }
    return atari8_rmt_tuning_valid(tuning);
}

int main(int argc, char **argv)
{
    FILE *file;
    uint8_t *data;
    Atari8RmtPlayer *player;
    long size;
    unsigned long ticks;
    char *end;
    int16_t frame[2];
    Atari8RmtTuning tuning;
    bool custom=(argc==5 || argc==6) && !strcmp(argv[3],"--tuning");
    bool debug=(argc==4 && !strcmp(argv[3],"d")) ||
               (custom && argc==6 && !strcmp(argv[5],"d"));
    if (argc==6 && !debug) return 2;
    if ((argc!=3 && !debug && !custom) || !*argv[2] || *argv[2]=='-') return 2;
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
    if (custom && (!load_tuning(argv[4],&tuning) || atari8_rmt_player_set_tuning(player,&tuning)!=ATARI8_RMT_OK)) {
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
            for (unsigned ch=0;ch<player->song.info.channels;++ch) {
                const Atari8RmtVoice *voice=&player->voice[ch];
                if (!player->active[ch]) continue;
                fprintf(stderr,"tick=%lu ch=%u pat=%zu row=%u note=%u trackvol=%u fp=%u envnext=%zu looped=%u inst=%04X\n",
                        tick,ch,player->song.sequence_line,player->song.pattern_row,voice->note,
                        player->track_volume[ch],player->volume_fp[ch],voice->envelope.offset,
                        (unsigned)voice->envelope.looped,(unsigned)voice->envelope.instrument.address);
            }
        }
    }
    free(data); free(player);
    return ferror(stdout) ? 1 : 0;
}
