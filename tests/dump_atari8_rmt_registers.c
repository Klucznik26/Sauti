/* Bounded register trace of the experimental RMT player. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_value(char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

/* Diagnostic-only portable data container: RMTT3, flags, per-distortion
 * mask, 3x61 byte tables, 61 little-endian words, 8x61 tables, 8 dispatch
 * bytes, 8 silent bytes, silent linked mask, 8 little-endian silent words,
 * linked-table mask and 8x61 little-endian linked-table words. RMTT4 adds
 * an odd-channel table mask, 8x61 odd-channel bytes and two 8-byte AUDCTL
 * maps. RMTT5 appends an overflow mask and 8x195 portamento bytes.
 * RMTT3 and RMTT4 remain accepted.
 * Generated reference data stays outside the repository. */
static bool load_tuning(const char *path, Atari8RmtTuning *tuning)
{
    uint8_t raw[3876];
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    size_t size=fread(raw,1,sizeof(raw),file);
    bool ok=(size==1810u || size==2315u || size==sizeof(raw)) && fgetc(file)==EOF && !ferror(file);
    if (fclose(file)) ok=false;
    if (!ok || (size==1810u ? memcmp(raw,"RMTT3",5) :
                (size==2315u ? memcmp(raw,"RMTT4",5) : memcmp(raw,"RMTT5",5)))) return false;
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
    tuning->per_distortion16_mask=raw[offset++];
    if (tuning->per_distortion16_mask) tuning->present|=ATARI8_RMT_TUNING_PER_DISTORTION16;
    for (unsigned i=0;i<8;++i)
        for (unsigned note=0;note<61;++note) {
            tuning->per_distortion16[i][note]=(uint16_t)((unsigned)raw[offset]|((unsigned)raw[offset+1u]<<8));
            offset+=2;
        }
    if (size>=2315u) {
        tuning->odd_distortion_mask=raw[offset++];
        memcpy(tuning->odd_distortion,raw+offset,8u*61u); offset+=8u*61u;
        memcpy(tuning->distortion_audctl,raw+offset,16u); offset+=16u;
        if (tuning->odd_distortion_mask) tuning->present|=ATARI8_RMT_TUNING_ODD_DISTORTION;
        tuning->present|=ATARI8_RMT_TUNING_AUDCTL_DISTORTION;
    }
    if (size==sizeof(raw)) {
        tuning->overflow_mask=raw[offset++];
        memcpy(tuning->overflow,raw+offset,8u*195u); offset+=8u*195u;
        if (tuning->overflow_mask) tuning->present|=ATARI8_RMT_TUNING_OVERFLOW;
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
    unsigned long start_line=0;
    unsigned long fastplay=0;
    unsigned long fast_distortions=0;
    unsigned long low_unmodulated=0;
    unsigned long filter_odd=0;
    char *end;
    int16_t frame[2];
    Atari8RmtTuning tuning;
    Atari8RmtInfo info;
    const char *tuning_path=NULL;
    bool show_skctl=false,command7=false,hold_slide=false,mute_dac=false,linked_priority=false,debug=false,start_option=false,timed=false,logical=false,per_play=false,auto_start=false;
    bool fast_distortions_set=false;
    bool low_unmodulated_set=false;
    bool filter_odd_set=false;
    bool preserve_filter_voice=false;
    bool low_invalid_direct_set=false;
    uint8_t low_invalid_direct[9];
    if (argc<3 || !*argv[2] || *argv[2]=='-') return 2;
    errno=0; ticks=strtoul(argv[2],&end,10);
    if (errno || *end || !ticks || ticks>120000) return 2;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--tuning") && !tuning_path && i+1<argc) tuning_path=argv[++i];
        else if (!strcmp(argv[i],"--low-invalid-direct") && !low_invalid_direct_set && i+1<argc) {
            const char *value=argv[++i];
            if (strlen(value)!=18u) return 2;
            for (unsigned j=0;j<9;++j) {
                int high=hex_value(value[j*2u]),low=hex_value(value[j*2u+1u]);
                if (high<0 || low<0) return 2;
                low_invalid_direct[j]=(uint8_t)((unsigned)high*16u+(unsigned)low);
            }
            low_invalid_direct_set=true;
        }
        else if (!strcmp(argv[i],"--preserve-filter-voice") && !preserve_filter_voice) preserve_filter_voice=true;
        else if (!strcmp(argv[i],"--filter-odd") && !filter_odd_set && i+1<argc) {
            const char *value=argv[++i];
            if (!*value || *value=='-') return 2;
            errno=0; filter_odd=strtoul(value,&end,0);
            if (errno || *end || filter_odd>255u) return 2;
            filter_odd_set=true;
        }
        else if (!strcmp(argv[i],"--low-unmodulated") && !low_unmodulated_set && i+1<argc) {
            const char *value=argv[++i];
            if (!*value || *value=='-') return 2;
            errno=0; low_unmodulated=strtoul(value,&end,0);
            if (errno || *end || low_unmodulated>255u) return 2;
            low_unmodulated_set=true;
        }
        else if (!strcmp(argv[i],"--fast-distortions") && !fast_distortions_set && i+1<argc) {
            const char *value=argv[++i];
            if (!*value || *value=='-') return 2;
            errno=0; fast_distortions=strtoul(value,&end,0);
            if (errno || *end || fast_distortions>255u) return 2;
            fast_distortions_set=true;
        }
        else if (!strcmp(argv[i],"--fastplay") && !fastplay && i+1<argc) {
            const char *value=argv[++i];
            if (!*value || *value=='-') return 2;
            errno=0; fastplay=strtoul(value,&end,10);
            if (errno || *end || !fastplay || fastplay>32767u) return 2;
        }
        else if (!strcmp(argv[i],"--start-line") && !start_option && i+1<argc) {
            const char *value=argv[++i];
            if (!*value || *value=='-') return 2;
            errno=0; start_line=strtoul(value,&end,10);
            if (errno || *end || start_line>255u) return 2;
            start_option=true;
        } else if (!strcmp(argv[i],"--skctl") && !show_skctl) show_skctl=true;
        else if (!strcmp(argv[i],"--auto-start") && !auto_start) auto_start=true;
        else if (!strcmp(argv[i],"--command7-audctl") && !command7) command7=true;
        else if (!strcmp(argv[i],"--hold-linked-voice") && !hold_slide) hold_slide=true;
        else if (!strcmp(argv[i],"--mute-linked-dac") && !mute_dac) mute_dac=true;
        else if (!strcmp(argv[i],"--linked-filter-priority") && !linked_priority) linked_priority=true;
        else if (!strcmp(argv[i],"--timed-writes") && !timed) timed=true;
        else if (!strcmp(argv[i],"--per-play") && !logical) logical=per_play=true;
        else if (!strcmp(argv[i],"--logical") && !logical) logical=true;
        else if (!strcmp(argv[i],"d") && !debug) debug=true;
        else return 2;
    }
    file=fopen(argv[1],"rb");
    if (!file) return 2;
    if (fseek(file,0,SEEK_END) || (size=ftell(file))<=0 || size>8L*1024*1024 ||
        fseek(file,0,SEEK_SET)) { fclose(file); return 2; }
    data=malloc((size_t)size); player=malloc(sizeof(*player));
    if (!data || !player) { fclose(file); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,file)==(size_t)size;
    if (fclose(file)) ok=false;
    if (!ok || (auto_start && start_option) || atari8_rmt_parse(data,(size_t)size,&info)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (auto_start) start_line=atari8_rmt_default_line(&info);
    if (atari8_rmt_player_open(player,data,(size_t)size,start_line,48000,info.metadata_ntsc)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (logical && (timed || debug || info.metadata_fastplay || fastplay)) {
        free(data); free(player); return 2;
    }
    if (fastplay && atari8_rmt_player_set_fastplay(player,(uint16_t)fastplay)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (timed && atari8_rmt_player_set_timed_writes(player,true)!=ATARI8_RMT_OK) {
        free(data); free(player); return 1;
    }
    if (tuning_path || command7 || hold_slide || mute_dac || linked_priority || fast_distortions_set || low_unmodulated_set || filter_odd_set || preserve_filter_voice || low_invalid_direct_set) {
        if (tuning_path) {
            if (!load_tuning(tuning_path,&tuning)) { free(data); free(player); return 1; }
        } else memset(&tuning,0,sizeof(tuning));
        if (command7) tuning.present|=ATARI8_RMT_COMMAND7_AUDCTL;
        if (hold_slide) tuning.present|=ATARI8_RMT_HOLD_LINKED_VOICE;
        if (mute_dac) tuning.present|=ATARI8_RMT_MUTE_LINKED_DAC;
        if (linked_priority) tuning.present|=ATARI8_RMT_LINKED_FILTER_PRIORITY;
        if (fast_distortions_set) { tuning.present|=ATARI8_RMT_FAST_DISTORTIONS; tuning.fast_distortion_mask=(uint8_t)fast_distortions; }
        if (low_unmodulated_set) { tuning.present|=ATARI8_RMT_LOW_UNMODULATED; tuning.low_unmodulated_mask=(uint8_t)low_unmodulated; }
        if (filter_odd_set) { tuning.present|=ATARI8_RMT_FILTER_ODD; tuning.filter_odd_mask=(uint8_t)filter_odd; }
        if (preserve_filter_voice) tuning.present|=ATARI8_RMT_PRESERVE_FILTER_VOICE;
        if (low_invalid_direct_set) {
            tuning.present|=ATARI8_RMT_LOW_INVALID_DIRECT;
            tuning.low_invalid_direct_mask=low_invalid_direct[0];
            memcpy(tuning.low_invalid_direct,low_invalid_direct+1u,8u);
        }
        if (atari8_rmt_player_set_tuning(player,&tuning)!=ATARI8_RMT_OK) {
            free(data); free(player); return 1;
        }
    }
    uint64_t elapsed_cycles=0;
    for (unsigned long tick=0;tick<ticks;++tick) {
        if (logical)
            for (unsigned call=0;call<(per_play?1u:info.engine_speed);++call) {
                Atari8RmtResult r=atari8_rmt_player_register_tick(player);
                if (r!=ATARI8_RMT_OK) {
                    fprintf(stderr,"logical tick %lu call %u status %d sequence=%zu row=%u\n",
                        tick,call,(int)r,player->song.sequence_line,player->song.pattern_row);
                    free(data); free(player); return 1;
                }
            }
        /* ASAP dumps at a video frame boundary, after the last instrument
         * call within that frame for multi-speed modules. */
        unsigned lines=info.metadata_ntsc ? 262u : 312u;
        uint64_t cycles=(uint64_t)tick*lines*114u +
                        (uint64_t)(player->song.info.engine_speed-1u)*player->interval_cycles;
        if (player->song.info.metadata_fastplay || fastplay)
            cycles=((uint64_t)tick+1u)*lines*114u;
        uint64_t target=cycles*player->pcm.cycle_units/player->pcm.clock_units+1u;
        while (!logical && (info.metadata_fastplay || fastplay ? elapsed_cycles<cycles : player->frames<target)) {
            Atari8RmtSong before;
            if (debug) before=player->song;
            bool ready=false;
            Atari8RmtResult r=(info.metadata_fastplay || fastplay) ?
                atari8_rmt_player_cycle(player,frame,&ready) : atari8_rmt_player_next(player,frame);
            if (info.metadata_fastplay || fastplay) ++elapsed_cycles;
            if (debug && (before.pattern_row!=player->song.pattern_row ||
                          before.sequence_line!=player->song.sequence_line ||
                          before.need_pattern!=player->song.need_pattern)) {
                Atari8RmtSongRow row;
                if (atari8_rmt_song_next_row(&before,&row)==ATARI8_RMT_OK)
                    for (unsigned ch=0;ch<row.channels;++ch)
                        if (row.channel[ch].has_event)
                            fprintf(stderr,"event tick=%lu ch=%u pat=%zu row=%u type=%d note=%u inst=%u volume=%u\n",
                                    tick,ch,row.sequence_line,row.pattern_row,(int)row.channel[ch].event.type,
                                    row.channel[ch].event.note,row.channel[ch].event.instrument,row.channel[ch].event.volume);
            }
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
        if (show_skctl)
            for (unsigned chip=0;chip<atari8_core_channels(&player->core);++chip)
                printf(" %02X",player->core.pokey[chip].skctl);
        putchar('\n');
        if (debug) {
            for (unsigned ch=0;ch<player->song.info.channels;++ch) {
                const Atari8RmtVoice *voice=&player->voice[ch];
                if (!player->active[ch]) continue;
                const Atari8RmtInstrument *instrument=&voice->envelope.instrument;
                size_t last=voice->envelope.offset==instrument->envelope_loop && voice->envelope.looped ?
                            instrument->envelope_end : (uint8_t)(voice->envelope.offset-3u);
                uint8_t volume=0,control=0;
                (void)atari8_rmt_instrument_byte(instrument,last,&volume);
                (void)atari8_rmt_instrument_byte(instrument,(uint8_t)(last+1u),&control);
                fprintf(stderr,"tick=%lu ch=%u pat=%zu row=%u note=%u trackvol=%u phase=%u envnext=%zu envvol=%02X control=%02X slide=%02X min=%02X looped=%u inst=%04X\n",
                        tick,ch,player->song.sequence_line,player->song.pattern_row,voice->note,
                        player->track_volume[ch],player->volume_phase[ch],voice->envelope.offset,
                        volume,control,instrument->volume_slide,instrument->volume_minimum,
                        (unsigned)voice->envelope.looped,(unsigned)instrument->address);
            }
        }
    }
    free(data); free(player);
    return ferror(stdout) ? 1 : 0;
}
