#include "atari8_rmt_player.h"
#include "atari8_core_pcm.h"
#include <string.h>

static Atari8RmtResult load_row(Atari8RmtPlayer *next, bool had_event[8], bool had_note[8])
{
    Atari8RmtResult r;
    Atari8RmtSongRow row;
    r=atari8_rmt_song_next_row(&next->song,&row);
    if (r!=ATARI8_RMT_OK) return r;
    for (unsigned ch=0;ch<row.channels;++ch) {
        const Atari8RmtRow *event=&row.channel[ch];
        Atari8RmtVoice previous_voice;
        uint8_t previous_volume;
        if (!event->has_event) continue;
        previous_voice=next->voice[ch];
        previous_volume=next->track_volume[ch];
        had_event[ch]=true;
        had_note[ch]=event->event.type==ATARI8_RMT_NOTE;
        if (event->has_pending_note && next->active[ch]) {
            next->voice[ch].note=event->pending_note;
            next->voice[ch].track_note=event->pending_note;
            next->voice[ch].resolved_note=event->pending_note;
        }
        next->track_volume[ch]=event->event.volume;
        if (event->event.type==ATARI8_RMT_NOTE) {
            Atari8RmtInstrument instrument;
            Atari8RmtVoice previous=next->voice[ch];
            r=atari8_rmt_instrument_playback(&next->song.info,event->event.instrument,&instrument);
            if (r!=ATARI8_RMT_OK || !instrument.data) {
                /* An old index may decode unrelated bytes as an
                 * instrument reference outside the loaded module. */
                if (event->stale_event) {
                    next->voice[ch]=previous_voice;
                    next->track_volume[ch]=previous_volume;
                    had_event[ch]=had_note[ch]=false;
                    continue;
                }
                return r!=ATARI8_RMT_OK ? r : ATARI8_RMT_BAD_FORMAT;
            }
            r=atari8_rmt_voice_init_note(&next->voice[ch],&instrument,event->event.note);
            if (r!=ATARI8_RMT_OK) {
                if (event->stale_event) {
                    next->voice[ch]=previous_voice;
                    next->track_volume[ch]=previous_volume;
                    had_event[ch]=had_note[ch]=false;
                    continue;
                }
                return r;
            }
            next->volume_phase[ch]=128;
            if (next->active[ch]) {
                next->voice[ch].porta_current=previous.porta_current;
                next->voice[ch].porta_target=previous.porta_target;
                next->voice[ch].porta_speed=previous.porta_speed;
                next->voice[ch].porta_counter=previous.porta_counter;
                next->voice[ch].porta_depth=previous.porta_depth;
            }
            next->voice[ch].channel=(uint8_t)(ch%4u);
            next->voice[ch].tuning=next->tuning;
            next->active[ch]=true;
        }
    }
    next->remaining_ticks=(row.speed ? (unsigned)row.speed : 256u)*next->song.info.engine_speed;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_player_open(Atari8RmtPlayer *player,
                                        const uint8_t *data, size_t size,
                                        size_t start_line, uint32_t rate,
                                        bool ntsc)
{
    Atari8RmtInfo info;
    Atari8RmtPlayer next;
    Atari8RmtResult r;
    if (!player) return ATARI8_RMT_BAD_FORMAT;
    r=atari8_rmt_parse(data,size,&info);
    if (r!=ATARI8_RMT_OK) return r;
    if (info.engine_speed<1u || info.engine_speed>8u)
        return ATARI8_RMT_UNSUPPORTED;
    memset(&next,0,sizeof(next));
    r=atari8_rmt_song_init(&next.song,&info,start_line);
    if (r!=ATARI8_RMT_OK) return r;
    atari8_core_reset(&next.core,ntsc,info.channels==8u);
    unsigned channels=info.channels==8u ? 2u : 1u;
    if (!(ntsc ? atari8_pcm_init_ntsc_exact(&next.pcm,rate,channels,true) :
                 atari8_pcm_init(&next.pcm,next.core.pokey[0].clock_hz,rate,channels,true)))
        return ATARI8_RMT_UNSUPPORTED;
    atari8_pcm_set_band_limited(&next.pcm,true);
    if (info.metadata_fastplay) {
        next.interval_base=(uint32_t)info.metadata_fastplay*114u;
        next.interval_divisor=1u;
    } else {
        uint32_t frame_cycles=(ntsc ? 262u : 312u)*114u;
        next.interval_divisor=info.engine_speed;
        next.interval_base=frame_cycles/info.engine_speed;
        next.interval_remainder=(uint8_t)(frame_cycles%info.engine_speed);
    }
    next.interval_cycles=next.interval_base;
    /* Original v0 INIT prepares the first row without clocking its envelope. */
    if (info.version==0u) {
        bool event[8]={false},note[8]={false};
        r=load_row(&next,event,note);
        if (r!=ATARI8_RMT_OK) return r;
    }
    *player=next;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_player_set_tuning(Atari8RmtPlayer *player,
                                              const Atari8RmtTuning *tuning)
{
    if (!player || !player->interval_cycles || player->frames || player->remaining_cycles || player->register_only ||
        !atari8_rmt_tuning_valid(tuning)) return ATARI8_RMT_BAD_FORMAT;
    player->tuning=tuning;
    if (player->song.info.version==0u)
        for (unsigned ch=0;ch<player->song.info.channels;++ch)
            if (player->active[ch]) player->voice[ch].tuning=tuning;
    return ATARI8_RMT_OK;
}

static const uint8_t *write_schedule(const Atari8RmtPlayer *player,Atari8RmtWriteTiming timing,unsigned *count)
{
    /* Completed-cycle offsets observed at original ASAP register
     * dispatch, relative to playback open. CPU bus writes commit
     * after their tick; native writes precede the next core tick.
     * These reference-driver offsets do not establish chip startup
     * phase or physical timing for every driver/profile. */
    static const uint8_t mono_cycles[]={38,42,54,58,70,74,86,90,94};
    static const uint8_t stereo_cycles[]={38,42,54,58,70,74,86,90,102,106,127,131,143,147,159,163,169,173,181,185};
    /* Original v0 uses absolute loads of AUDCTL variables where
     * the v1 driver uses immediate operands. These add two cycles
     * before all writes and two more before stereo AUDCTL. */
    static const uint8_t legacy_mono_cycles[]={40,44,56,60,72,76,88,92,96};
    static const uint8_t legacy_stereo_cycles[]={40,44,56,60,72,76,88,92,104,108,129,133,145,149,161,165,173,177};
    bool stereo=player->song.info.channels==8u;
    static const uint8_t mono41_cycles[]={41,45,57,61,73,77,89,93,97};
    /* The stereo SKCTL driver shares the first 18 stores, then writes
     * the left and right control bytes in that order, even if unchanged. */
    *count=timing==RMT_WRITES_SKCTL ? 20u : stereo ? 18u : 9u;
    if (timing==RMT_WRITES_41) return mono41_cycles;
    if (timing==RMT_WRITES_40 || player->song.info.version==0u)
        return stereo ? legacy_stereo_cycles : legacy_mono_cycles;
    return stereo ? stereo_cycles : mono_cycles;
}

Atari8RmtResult atari8_rmt_player_set_timed_writes(Atari8RmtPlayer *player, bool enabled)
{
    return atari8_rmt_player_set_write_timing(player,enabled ? RMT_WRITES_STAGGERED : RMT_WRITES_SIMULTANEOUS);
}

Atari8RmtResult atari8_rmt_player_set_write_timing(Atari8RmtPlayer *player, Atari8RmtWriteTiming timing)
{
    if (!player || !player->interval_cycles || player->frames || player->remaining_cycles || player->register_only)
        return ATARI8_RMT_BAD_FORMAT;
    /* Each scheduled store must occur before the next player call replaces
     * the pending register set. */
    if ((unsigned)timing>RMT_WRITES_SKCTL) return ATARI8_RMT_BAD_FORMAT;
    if (timing==RMT_WRITES_SKCTL && (player->song.info.version!=1u || player->song.info.channels!=8u))
        return ATARI8_RMT_UNSUPPORTED;
    if (timing==RMT_WRITES_40 || timing==RMT_WRITES_41) {
        if (player->song.info.version!=1u || (timing==RMT_WRITES_41 && player->song.info.channels!=4u))
            return ATARI8_RMT_UNSUPPORTED;
    }
    if (timing) {
        unsigned count;
        const uint8_t *cycles=write_schedule(player,timing,&count);
        if (player->interval_base<=cycles[count-1u]) return ATARI8_RMT_UNSUPPORTED;
    }
    player->timed_writes=timing;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_player_set_fastplay(Atari8RmtPlayer *player, uint16_t scanlines)
{
    if (!player || !player->interval_cycles || !player->pcm.rate ||
        !scanlines || scanlines>32767u || player->frames ||
        player->remaining_cycles || player->register_only || player->timed_writes)
        return ATARI8_RMT_BAD_FORMAT;
    player->interval_base=(uint32_t)scanlines*114u;
    player->interval_cycles=player->interval_base;
    player->interval_divisor=1u;
    player->interval_remainder=player->interval_phase=0;
    return ATARI8_RMT_OK;
}

static Atari8RmtResult tick(Atari8RmtPlayer *player)
{
    Atari8RmtPlayer next=*player;
    Atari8RmtResult r;
    bool legacy=next.song.info.version==0u;
    /* v0 SetPokey precedes tempo/envelope work. Keep both generations
     * of registers: the current write and the following call's output. */
    if (legacy) {
        memcpy(next.pending_registers,next.legacy_registers,sizeof(next.pending_registers));
        if (!next.timed_writes) {
            for (unsigned chip=0;chip<atari8_core_channels(&next.core);++chip)
                for (unsigned reg=0;reg<9;++reg)
                    if (!atari8_core_write(&next.core,(uint16_t)(0xd200u+16u*chip+reg),next.pending_registers[chip*9u+reg]))
                        return ATARI8_RMT_UNSUPPORTED;
        }
        if (next.remaining_ticks) --next.remaining_ticks;
    }
    Atari8RmtVoiceOutput output[8]={{0}};
    bool produced[8]={false};
    bool filter_active[2]={false,false};
    bool second_filter[2]={false,false};
    bool first_filter[2]={false,false};
    bool inhibit_first_join[2]={false,false};
    bool self_filter_link[2]={false,false};
    uint8_t self_filter_base[2]={0,0};
    bool first_filter_base_valid[2]={false,false};
    uint8_t first_filter_base[2]={0,0};
    uint8_t manual_audctl[2]={0,0};
    uint8_t two_tone_channel[8]={0};
    bool held_voice[8]={false};
    uint8_t prior_volume[8],prior_phase[8];
    bool had_event[8]={false},had_note[8]={false};
    Atari8RmtVoice before_voice[8];
    bool hold_linked=next.tuning && (next.tuning->present&ATARI8_RMT_HOLD_LINKED_VOICE);
    bool linked_priority=next.tuning && (next.tuning->present&ATARI8_RMT_LINKED_FILTER_PRIORITY);
    if (hold_linked) {
        memcpy(prior_volume,next.track_volume,sizeof(prior_volume));
        memcpy(prior_phase,next.volume_phase,sizeof(prior_phase));
    }
    for (unsigned ch=0;ch<next.song.info.channels;++ch) {
        unsigned minimum,slide,phase;
        if (!next.active[ch] || !next.voice[ch].envelope.looped) continue;
        minimum=next.voice[ch].envelope.instrument.volume_minimum>>4;
        slide=next.voice[ch].envelope.instrument.volume_slide;
        if (next.track_volume[ch]>minimum) {
            phase=(unsigned)next.volume_phase[ch]+slide;
            next.volume_phase[ch]=(uint8_t)phase;
            if (phase>=256u) --next.track_volume[ch];
        }
    }
    if (!next.remaining_ticks) {
        r=load_row(&next,had_event,had_note);
        if (r!=ATARI8_RMT_OK) return r;
    }
    if (hold_linked) memcpy(before_voice,next.voice,sizeof(before_voice));
    for (unsigned ch=0;ch<next.song.info.channels;++ch) {
        if (!next.active[ch]) continue;
        if (next.tuning && (next.tuning->present&ATARI8_RMT_COMMAND7_AUDCTL)) {
            Atari8RmtEnvelopeCursor probe=next.voice[ch].envelope;
            Atari8RmtEnvelopeStep step;
            r=atari8_rmt_envelope_next(&probe,&step);
            if (r!=ATARI8_RMT_OK) return r;
            if (step.command==7u && step.parameter<0xfcu)
                next.voice[ch].audctl=step.parameter;
            else if (step.command==7u && (step.parameter==0xfdu || step.parameter==0xfeu))
                two_tone_channel[ch]=step.parameter==0xfeu ? 0x8bu : 0x03u;
        }
        manual_audctl[ch/4u]|=next.voice[ch].audctl;
    }
    for (unsigned ch=0;ch<next.song.info.channels;++ch) {
        Atari8RmtEnvelopeCursor probe;
        Atari8RmtEnvelopeStep step;
        Atari8RmtVoice candidate;
        Atari8RmtVoiceOutput candidate_output;
        if (!next.active[ch] || ch%4u>=2u) continue;
        probe=next.voice[ch].envelope;
        r=atari8_rmt_envelope_next(&probe,&step);
        if (r!=ATARI8_RMT_OK) return r;
        unsigned envelope=ch<4u ? step.volume_left : step.volume_right;
        unsigned effective=(envelope*next.track_volume[ch]+7u)/15u;
        if (!step.filter || !effective) continue;
        candidate=next.voice[ch];
        candidate.filter_already_enabled=false;
        candidate.inhibit_linked=false;
        r=atari8_rmt_voice_tick(&candidate,(uint8_t)effective,&candidate_output);
        if (r!=ATARI8_RMT_OK) return r;
        /* In the measured low-channel convention, an already enabled
         * filter can retain the ordinary filter divider while the audible
         * voice takes its special low-channel divider. */
        if (ch%4u==0u && (manual_audctl[ch/4u]&0x04u) && next.tuning &&
            (next.tuning->present&ATARI8_RMT_FILTER_ODD) &&
            (next.tuning->filter_odd_mask&(1u<<(step.distortion/2u)))) {
            first_filter_base_valid[ch/4u]=true;
            first_filter_base[ch/4u]=candidate_output.audf;
        }
        /* A pre-enabled channel-2 filter can coexist with that voice's
         * joined bass, unless channel 1 adds a new filter. The filter uses
         * the ordinary 8-bit frequency, not the joined high byte. */
        if (candidate_output.filter && ch%4u==1u &&
            (!filter_active[ch/4u] || (manual_audctl[ch/4u]&0x04u)) &&
            (manual_audctl[ch/4u]&0x02u)) {
            candidate=next.voice[ch];
            candidate.inhibit_linked=true;
            r=atari8_rmt_voice_tick(&candidate,(uint8_t)effective,&candidate_output);
            if (r!=ATARI8_RMT_OK) return r;
            self_filter_link[ch/4u]=true;
            self_filter_base[ch/4u]=candidate_output.audf;
        }
        filter_active[ch/4u]|=candidate_output.filter;
        if (ch%4u==0u) first_filter[ch/4u]=candidate_output.filter;
        if (ch%4u==1u) second_filter[ch/4u]=candidate_output.filter;
        if (candidate_output.filter &&
            !(manual_audctl[ch/4u]&(ch%4u==0u ? 0x04u : 0x02u)))
            inhibit_first_join[ch/4u]=true;
    }
    for (unsigned ch=0;ch<next.song.info.channels;++ch) {
        Atari8RmtEnvelopeCursor probe;
        Atari8RmtEnvelopeStep step;
        uint8_t volume, track_level;
        if (!next.active[ch]) continue;
        probe=next.voice[ch].envelope;
        r=atari8_rmt_envelope_next(&probe,&step);
        if (r!=ATARI8_RMT_OK) return r;
        volume=ch<4u ? step.volume_left : step.volume_right;
        track_level=next.track_volume[ch];
        volume=(uint8_t)(((unsigned)volume*track_level+7u)/15u);
        /* A pre-enabled first filter can coexist with joined bass on 3/4
         * provided the second voice does not itself enable filtering. */
        bool allow_last_join=ch%4u==3u && !second_filter[ch/4u] &&
            !inhibit_first_join[ch/4u];
        /* In the measured convention, a second active filter takes
         * precedence over the first low-channel divider unless both
         * filter bits were already set by instruments. */
        next.voice[ch].filter_already_enabled=
            (ch%4u==0u && (((!second_filter[ch/4u] || (manual_audctl[ch/4u]&0x02u)) &&
                             (manual_audctl[ch/4u]&0x04u)) ||
                            (!first_filter[ch/4u] && second_filter[ch/4u] &&
                             (manual_audctl[ch/4u]&0x02u)))) ||
            (ch%4u==2u && ((!first_filter[ch/4u] && (manual_audctl[ch/4u]&0x02u)) ||
                            (first_filter[ch/4u] && (manual_audctl[ch/4u]&0x04u) &&
                             (!second_filter[ch/4u] || (manual_audctl[ch/4u]&0x02u)))));
        next.voice[ch].inhibit_linked=linked_priority ? false :
            (ch%4u==1u ? inhibit_first_join[ch/4u] :
             (filter_active[ch/4u] && !allow_last_join));
        r=atari8_rmt_voice_tick(&next.voice[ch],volume,&output[ch]);
        if (r!=ATARI8_RMT_OK) return r;
        produced[ch]=true;
    }
    for (unsigned chip=0;chip<atari8_core_channels(&next.core);++chip) {
        uint8_t audf[4],audc[4],filter_source[4],audctl=0;
        uint8_t *registers=legacy ? next.legacy_registers : next.pending_registers;
        uint16_t base=(uint16_t)(0xd200u+chip*16u);
        for (unsigned ch=0;ch<4;++ch) {
            unsigned index=chip*4u+ch;
            /* v0 prepares the next bank before staggered stores have reached
             * POKEY. An idle channel must retain the outgoing bank, including
             * a divider borrowed by a filter on the preceding PLAY. */
            unsigned reg=chip*9u+ch*2u;
            audf[ch]=produced[index] ? output[index].audf :
                (legacy ? next.pending_registers[reg] : next.core.pokey[chip].audf[ch]);
            audc[ch]=produced[index] ? output[index].audc :
                (legacy ? next.pending_registers[reg+1u] : next.core.pokey[chip].audc[ch]);
            filter_source[ch]=audf[ch];
        }
        for (unsigned high=1;high<4;high+=2) {
            unsigned index=chip*4u+high;
            if (produced[index] && output[index].linked) {
                if (hold_linked) {
                    /* This player convention skips the borrowed voice's
                     * instrument tick but keeps row events and the AUDCTL
                     * selected before the joined pair takes precedence. */
                    held_voice[index-1u]=true;
                    uint8_t applied_audctl=next.voice[index-1u].audctl;
                    next.voice[index-1u]=before_voice[index-1u];
                    next.voice[index-1u].audctl=applied_audctl;
                    if (!had_event[index-1u]) next.track_volume[index-1u]=prior_volume[index-1u];
                    if (!had_note[index-1u]) next.volume_phase[index-1u]=prior_phase[index-1u];
                }
                audf[high-1u]=output[index].audf_low;
                if (!(audc[high-1u]&0x10u) ||
                    (next.tuning && (next.tuning->present&ATARI8_RMT_MUTE_LINKED_DAC)))
                    audc[high-1u]=0;
                audctl|=(uint8_t)(high==1u ? 0x50u : 0x28u);
            }
        }
        if (next.timed_writes==RMT_WRITES_SKCTL)
            next.pending_skctl[chip]=next.core.pokey[chip].skctl;
        for (unsigned ch=0;ch<4;++ch) {
            unsigned index=chip*4u+ch;
            if (two_tone_channel[index] && !held_voice[index]) {
                if (next.timed_writes==RMT_WRITES_SKCTL)
                    next.pending_skctl[chip]=two_tone_channel[index];
                else if (!atari8_core_write(&next.core,(uint16_t)(base+15u),two_tone_channel[index]))
                    return ATARI8_RMT_UNSUPPORTED;
                break;
            }
        }
        for (unsigned ch=0;ch<2;++ch) {
            unsigned index=chip*4u+ch;
            if (produced[index] && output[index].filter) {
                if (linked_priority && produced[chip*4u+ch*2u+1u] &&
                    output[chip*4u+ch*2u+1u].linked) continue;
                if (ch==0u && produced[chip*4u+3u] && output[chip*4u+3u].linked &&
                    !second_filter[chip] &&
                    (manual_audctl[chip]&0x04u)) continue;
                /* The measured preserve-voice convention lets an audible
                 * low-channel voice keep its divider with this filter. */
                if (ch==0u && (manual_audctl[chip]&0x04u) &&
                    (!second_filter[chip] || (manual_audctl[chip]&0x02u)) &&
                    next.tuning && (next.tuning->present&ATARI8_RMT_PRESERVE_FILTER_VOICE) &&
                    produced[chip*4u+2u] && output[chip*4u+2u].low_unmodulated &&
                    (audc[2]&15u)) continue;
                uint8_t filter_frequency=ch==0u && first_filter_base_valid[chip] &&
                    (!second_filter[chip] || (manual_audctl[chip]&0x02u)) ? first_filter_base[chip] :
                    (ch==1u && self_filter_link[chip] ? self_filter_base[chip] : filter_source[ch]);
                audf[ch+2u]=(uint8_t)(filter_frequency+output[index].filter_offset);
                /* Volume-only output remains audible on the borrowed
                 * filter channel; ordinary waveforms are muted. */
                if (!(audc[ch+2u]&0x10u) &&
                    !(next.tuning && (next.tuning->present&ATARI8_RMT_PRESERVE_FILTER_VOICE)))
                    audc[ch+2u]=0;
                audctl|=(uint8_t)(ch==0 ? 0x04u : 0x02u);
            }
        }
        for (unsigned ch=0;ch<4;++ch) {
            unsigned index=chip*4u+ch;
            if (produced[index]) audctl|=next.voice[index].audctl;
            if (produced[index] && output[index].fast_clock && (audc[ch]&15u))
                audctl|=(uint8_t)(ch==0u ? 0x40u : 0x20u);
            if (produced[index] && (audc[ch]&15u)) audctl|=output[index].extra_audctl;
        }
        for (unsigned ch=0;ch<4;++ch) {
            registers[chip*9u+ch*2u]=audf[ch];
            registers[chip*9u+ch*2u+1u]=audc[ch];
            if (!legacy && !next.timed_writes &&
                (!atari8_core_write(&next.core,(uint16_t)(base+ch*2u),audf[ch]) ||
                 !atari8_core_write(&next.core,(uint16_t)(base+ch*2u+1u),audc[ch])))
                return ATARI8_RMT_UNSUPPORTED;
        }
        registers[chip*9u+8u]=audctl;
        if (!legacy && !next.timed_writes && !atari8_core_write(&next.core,(uint16_t)(base+8u),audctl))
            return ATARI8_RMT_UNSUPPORTED;
    }
    next.pending_index=0;
    if (!legacy) --next.remaining_ticks;
    next.interval_cycles=next.interval_base;
    next.interval_phase=(uint8_t)(next.interval_phase+next.interval_remainder);
    if (next.interval_phase>=next.interval_divisor) {
        next.interval_phase=(uint8_t)(next.interval_phase-next.interval_divisor);
        ++next.interval_cycles;
    }
    next.remaining_cycles=next.interval_cycles;
    *player=next;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_player_register_tick(Atari8RmtPlayer *player)
{
    Atari8RmtResult r;
    if (!player || !player->interval_cycles || !player->pcm.rate || player->frames ||
        player->remaining_cycles || player->timed_writes)
        return ATARI8_RMT_BAD_FORMAT;
    r=tick(player);
    if (r!=ATARI8_RMT_OK) return r;
    player->remaining_cycles=0;
    player->register_only=true;
    return ATARI8_RMT_OK;
}

/* Compare semantic state, not structure padding or POKEY/PCM phase. */
static bool same_voice(const Atari8RmtVoice *a, const Atari8RmtVoice *b)
{
    const Atari8RmtInstrument *x=&a->envelope.instrument, *y=&b->envelope.instrument;
    if (x->data!=y->data || x->size!=y->size || x->address!=y->address ||
        x->table_end!=y->table_end || x->table_loop!=y->table_loop ||
        x->envelope_end!=y->envelope_end || x->envelope_loop!=y->envelope_loop ||
        x->table_control!=y->table_control || x->audctl!=y->audctl ||
        x->volume_slide!=y->volume_slide || x->volume_minimum!=y->volume_minimum ||
        x->delay!=y->delay || x->vibrato!=y->vibrato ||
        x->frequency_shift!=y->frequency_shift || x->legacy_v0!=y->legacy_v0 ||
        a->envelope.offset!=b->envelope.offset || a->envelope.looped!=b->envelope.looped)
        return false;
#define VOICE_EQ(field) (a->field==b->field)
    return VOICE_EQ(frequency) && VOICE_EQ(note) && VOICE_EQ(track_note) &&
        VOICE_EQ(resolved_note) && VOICE_EQ(frequency_shift) && VOICE_EQ(filter_shift) &&
        VOICE_EQ(audctl) && VOICE_EQ(table_offset) && VOICE_EQ(table_value) &&
        VOICE_EQ(table_ticks) && VOICE_EQ(effect_delay) && VOICE_EQ(vibrato_phase) &&
        VOICE_EQ(porta_current) && VOICE_EQ(porta_target) && VOICE_EQ(porta_speed) &&
        VOICE_EQ(porta_counter) && VOICE_EQ(porta_depth) && VOICE_EQ(channel) &&
        VOICE_EQ(effects_enabled) && VOICE_EQ(inhibit_linked) &&
        VOICE_EQ(filter_already_enabled) && VOICE_EQ(tuning);
#undef VOICE_EQ
}

static bool same_control(const Atari8RmtPlayer *a, const Atari8RmtPlayer *b)
{
    const Atari8RmtSong *x=&a->song, *y=&b->song;
    if (x->info.segment!=y->info.segment || x->info.segment_size!=y->info.segment_size ||
        x->info.channels!=y->info.channels || a->tuning!=b->tuning ||
        x->sequence_line!=y->sequence_line || x->sequence_offset!=y->sequence_offset ||
        x->pattern_row!=y->pattern_row || x->speed!=y->speed || x->need_pattern!=y->need_pattern ||
        a->remaining_ticks!=b->remaining_ticks || a->interval_phase!=b->interval_phase ||
        (x->info.version==0u && memcmp(a->legacy_registers,b->legacy_registers,sizeof(a->legacy_registers))))
        return false;
    for (unsigned ch=0;ch<x->info.channels;++ch) {
        const Atari8RmtTrackCursor *p=&x->channel[ch], *q=&y->channel[ch];
        if (p->track.data!=q->track.data || p->track.size!=q->track.size ||
            p->track.address!=q->track.address || p->offset!=q->offset ||
            p->pause_remaining!=q->pause_remaining || p->ended!=q->ended || p->stale!=q->stale ||
            a->active[ch]!=b->active[ch] || a->track_volume[ch]!=b->track_volume[ch] ||
            a->volume_phase[ch]!=b->volume_phase[ch] ||
            (a->active[ch] && !same_voice(&a->voice[ch],&b->voice[ch])))
            return false;
    }
    for (unsigned chip=0;chip<atari8_core_channels(&a->core);++chip) {
        const Atari8Pokey *p=&a->core.pokey[chip], *q=&b->core.pokey[chip];
        if (memcmp(p->audf,q->audf,sizeof(p->audf)) || memcmp(p->audc,q->audc,sizeof(p->audc)) ||
            p->audctl!=q->audctl || p->skctl!=q->skctl) return false;
    }
    return true;
}

Atari8RmtResult atari8_rmt_player_control_cycle(const Atari8RmtPlayer *player,
                                                  uint64_t max_ticks,
                                                  Atari8RmtControlCycle *result)
{
    Atari8RmtPlayer slow,fast;
    Atari8RmtControlCycle cycle={0};
    Atari8RmtResult r;
    bool found=false;
    if (!player || !result || !max_ticks || max_ticks>1000000u ||
        !player->interval_cycles || !player->pcm.rate || player->frames ||
        player->remaining_cycles || player->timed_writes)
        return ATARI8_RMT_BAD_FORMAT;
    slow=fast=*player;
    for (uint64_t i=0;i<max_ticks;++i) {
        if ((r=atari8_rmt_player_register_tick(&slow))!=ATARI8_RMT_OK ||
            (r=atari8_rmt_player_register_tick(&fast))!=ATARI8_RMT_OK ||
            (r=atari8_rmt_player_register_tick(&fast))!=ATARI8_RMT_OK) return r;
        if (same_control(&slow,&fast)) { found=true; break; }
    }
    if (!found) return ATARI8_RMT_LIMIT;
    slow=*player;
    while (!same_control(&slow,&fast)) {
        if (cycle.intro_ticks==max_ticks) return ATARI8_RMT_LIMIT;
        if ((r=atari8_rmt_player_register_tick(&slow))!=ATARI8_RMT_OK ||
            (r=atari8_rmt_player_register_tick(&fast))!=ATARI8_RMT_OK) return r;
        ++cycle.intro_ticks;
    }
    fast=slow;
    do {
        if (cycle.loop_ticks==max_ticks) return ATARI8_RMT_LIMIT;
        if ((r=atari8_rmt_player_register_tick(&fast))!=ATARI8_RMT_OK) return r;
        ++cycle.loop_ticks;
    } while (!same_control(&slow,&fast));
    *result=cycle;
    return ATARI8_RMT_OK;
}

/* One clock, or with `batch` all clocks up to a frame or register write. */
static Atari8RmtResult player_cycle(Atari8RmtPlayer *player, bool batch,
                                     int16_t frame[2], bool *ready_out)
{
    if (!player || !frame || !ready_out || !player->interval_cycles || !player->pcm.rate || player->register_only)
        return ATARI8_RMT_BAD_FORMAT;
    {
        uint16_t analog[2];
        bool ready;
        if (!player->remaining_cycles) {
            Atari8RmtResult r=tick(player);
            if (r!=ATARI8_RMT_OK) return r;
        }
        uint32_t run=player->remaining_cycles;
        if (player->timed_writes) {
            static const uint8_t stereo_registers[]={9,0,10,1,11,2,12,3,13,4,14,5,15,6,16,7,17,8};
            unsigned count;
            const uint8_t *cycles=write_schedule(player,player->timed_writes,&count);
            unsigned i=player->pending_index;
            uint32_t elapsed=player->interval_cycles-player->remaining_cycles;
            if (i<count && elapsed==cycles[i]) {
                uint16_t addr;
                uint8_t value;
                if (i>=18u) {
                    addr=(uint16_t)(0xd20fu+16u*(i-18u));
                    value=player->pending_skctl[i-18u];
                } else {
                    unsigned reg=player->song.info.channels==8u ? stereo_registers[i] : i;
                    addr=(uint16_t)(0xd200u+(reg/9u)*16u+reg%9u);
                    value=player->pending_registers[reg];
                }
                if (!atari8_core_write(&player->core,addr,value))
                    return ATARI8_RMT_UNSUPPORTED;
                player->pending_index=++i;
            }
            /* Commit a due store before sampling. The next store belongs
             * to the following run even if a PCM frame ends on its edge. */
            if (i<count) run=cycles[i]-elapsed;
        }
        if (batch) {
            player->remaining_cycles-=atari8_core_pcm_run(&player->core,&player->pcm,
                run,1.0,frame,&ready);
            if (ready) ++player->frames;
            *ready_out=ready;
            return ATARI8_RMT_OK;
        }
        analog[0]=atari8_pcm_pokey_dac(&player->core.pokey[0]);
        analog[1]=player->core.stereo?atari8_pcm_pokey_dac(&player->core.pokey[1]):0;
        ready=atari8_pcm_feed_u16(&player->pcm,analog,frame);
        atari8_core_step(&player->core,1);
        --player->remaining_cycles;
        if (ready) ++player->frames;
        *ready_out=ready;
        return ATARI8_RMT_OK;
    }
}

Atari8RmtResult atari8_rmt_player_cycle(Atari8RmtPlayer *player,
                                         int16_t frame[2], bool *ready)
{
    return player_cycle(player,false,frame,ready);
}

Atari8RmtResult atari8_rmt_player_next(Atari8RmtPlayer *player,
                                        int16_t frame[2])
{
    bool ready=false;
    while (!ready) {
        Atari8RmtResult r=player_cycle(player,true,frame,&ready);
        if (r!=ATARI8_RMT_OK) return r;
    }
    return ATARI8_RMT_OK;
}
