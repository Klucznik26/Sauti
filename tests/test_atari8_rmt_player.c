#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

#include "rmt_player_fixture.h"

static void control_cycle(bool stereo, bool ntsc, bool effects)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer player, original, first, second;
    Atari8RmtControlCycle cycle={77,88};
    if (effects) {
        data[6+0x1a]=37; /* volume slide */
        data[6+0x1c]=1; data[6+0x1d]=3; data[6+0x1e]=1; /* delayed vibrato and shift */
    }
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,ntsc)==ATARI8_RMT_OK);
    original=player;
    CHECK(atari8_rmt_player_control_cycle(&player,0,&cycle)==ATARI8_RMT_BAD_FORMAT &&
          cycle.intro_ticks==77 && cycle.loop_ticks==88);
    CHECK(atari8_rmt_player_control_cycle(&player,255,&cycle)==ATARI8_RMT_LIMIT &&
          cycle.intro_ticks==77 && cycle.loop_ticks==88);
    CHECK(atari8_rmt_player_control_cycle(&player,1024,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_ticks==1 && cycle.loop_ticks==256);
    CHECK(!memcmp(&player,&original,sizeof(player)));
    first=player;
    for (uint64_t i=0;i<cycle.intro_ticks;++i)
        CHECK(atari8_rmt_player_register_tick(&first)==ATARI8_RMT_OK);
    second=first;
    for (uint64_t i=0;i<cycle.loop_ticks;++i)
        CHECK(atari8_rmt_player_register_tick(&second)==ATARI8_RMT_OK);
    for (unsigned i=0;i<512u;++i) {
        CHECK(atari8_rmt_player_register_tick(&first)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_register_tick(&second)==ATARI8_RMT_OK);
        for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
            const Atari8Pokey *a=&first.core.pokey[chip], *b=&second.core.pokey[chip];
            CHECK(!memcmp(a->audf,b->audf,4) && !memcmp(a->audc,b->audc,4));
            CHECK(a->audctl==b->audctl && a->skctl==b->skctl);
        }
    }
}

static void register_ticks(bool stereo, bool ntsc)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer logical, rendered;
    int16_t frame[2]; bool ready;
    data[12]=3; /* exercise fractional tick spacing too */
    CHECK(atari8_rmt_player_open(&logical,data,n,0,48000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_open(&rendered,data,n,0,48000,ntsc)==ATARI8_RMT_OK);
    for (unsigned i=0;i<32u;++i) {
        CHECK(atari8_rmt_player_register_tick(&logical)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_cycle(&rendered,frame,&ready)==ATARI8_RMT_OK);
        for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
            const Atari8Pokey *a=&logical.core.pokey[chip], *b=&rendered.core.pokey[chip];
            CHECK(!memcmp(a->audf,b->audf,4) && !memcmp(a->audc,b->audc,4));
            CHECK(a->audctl==b->audctl && a->skctl==b->skctl);
        }
        CHECK(logical.song.sequence_offset==rendered.song.sequence_offset &&
              logical.song.pattern_row==rendered.song.pattern_row &&
              logical.remaining_ticks==rendered.remaining_ticks);
        while (rendered.remaining_cycles)
            CHECK(atari8_rmt_player_cycle(&rendered,frame,&ready)==ATARI8_RMT_OK);
    }
    CHECK(atari8_rmt_player_cycle(&logical,frame,&ready)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_player_next(&logical,frame)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_player_set_tuning(&logical,NULL)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_player_set_timed_writes(&logical,true)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_player_register_tick(&rendered)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_player_open(&rendered,data,n,0,48000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_timed_writes(&rendered,true)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&rendered)==ATARI8_RMT_BAD_FORMAT);
}

static void playback(bool stereo)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer player;
    memset(&player,0,sizeof(player));
    CHECK(atari8_rmt_player_set_fastplay(&player,112)==ATARI8_RMT_BAD_FORMAT);
    int16_t frame[2];
    unsigned nonzero[2]={0,0};
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<2100;++i) {
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        nonzero[0]+=frame[0]!=0; nonzero[1]+=frame[1]!=0;
        if (i==0) CHECK(player.core.pokey[0].audf[0]==60 &&
                        player.core.pokey[0].audc[0]==0xaf);
        if (i==1000) CHECK(player.core.pokey[0].audf[0]==100 &&
                           player.core.pokey[0].audc[0]==0xaf);
        if (i==2000) CHECK(player.core.pokey[0].audf[0]==60 &&
                           player.core.pokey[0].audc[0]==0xaf);
    }
    CHECK(player.frames==2100 && nonzero[0]>100 &&
          (stereo ? nonzero[1]>100 : nonzero[1]==0));
    data[6+0x29]=0x3f; data[6+0x2a]=0; /* speed command runs into invalid following data */
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<3800;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    Atari8RmtResult r=ATARI8_RMT_OK;
    for (unsigned i=0;i<200 && r==ATARI8_RMT_OK;++i)
        r=atari8_rmt_player_next(&player,frame);
    CHECK(r==ATARI8_RMT_BAD_FORMAT && player.frames<4000);
}

static void speed_boundary(void)
{
    for (unsigned engine=1;engine<=4;++engine) {
        for (unsigned value=0;value<=255;value+=255) {
            for (unsigned command=0;command<=1;++command) {
                uint8_t data[128];
                size_t n=fixture(data,false);
                Atari8RmtPlayer player;
                unsigned ticks=(value ? value : 256u)*engine;
                data[12]=(uint8_t)engine;
                if (command) {
                    data[6+0x12]=0x33;
                    data[n++]=0x3f; data[n++]=(uint8_t)value;
                    data[n++]=0xc0; data[n++]=3; data[n++]=0x7e;
                    data[4]=(uint8_t)(n-7u); data[5]=0x40;
                } else data[11]=(uint8_t)value;
                CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
                CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
                CHECK(player.song.pattern_row==1 && player.remaining_ticks==ticks-1u);
                for (unsigned i=1;i<ticks;++i)
                    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
                CHECK(player.song.pattern_row==1 && player.remaining_ticks==0);
                CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
                CHECK(player.song.pattern_row==2 && player.remaining_ticks==ticks-1u);
            }
        }
    }
}

static void stale_invalid_instrument_preserves_voice(void)
{
    uint8_t data[128], stale[]={0x01,0xfc};
    Atari8RmtPlayer player;
    int16_t frame[2];
    size_t n=fixture(data,false);
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.active[0] && player.track_volume[0]==15);
    player.song.need_pattern=false;
    player.song.channel[0].track.data=stale;
    player.song.channel[0].track.size=sizeof(stale);
    player.song.channel[0].offset=0;
    player.song.channel[0].pause_remaining=0;
    player.song.channel[0].ended=false;
    player.song.channel[0].stale=true;
    player.remaining_ticks=0;
    player.remaining_cycles=0;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.track_volume[0]==15 && player.voice[0].note==0);
    /* A present but unsupported stale instrument is ignored as well. */
    data[6+0x1c]=1; data[6+0x1d]=4;
    stale[1]=0;
    player.song.channel[0].offset=0;
    player.song.channel[0].ended=false;
    player.remaining_ticks=0;
    player.remaining_cycles=0;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.track_volume[0]==15 && player.voice[0].note==0);
}

static void early_end_note_test(void)
{
    uint8_t data[128], instrument[19], *m=data+6;
    Atari8RmtPlayer player;
    int16_t frame[2];
    fixture(data,false);
    memcpy(instrument,m+0x14,sizeof(instrument));
    memset(m+0x10,0,0x31);
    data[4]=0x40; data[5]=0x40;
    m[4]=4; m[5]=1;
    m[8]=0x10; m[10]=0x12; m[12]=0x14; m[14]=0x31;
    m[0x10]=0x16; m[0x11]=0x40;
    m[0x12]=0x29; m[0x13]=0x2e; m[0x14]=m[0x15]=0x40;
    { static const uint8_t tracks[]={0xc5,3,0x14,3,0xff,0xc6,3,0xff};
      memcpy(m+0x29,tracks,sizeof(tracks)); }
    { static const uint8_t sequence[]={0,1,255,255, 255,255,255,255, 0xfe,1,0x35,0x40};
      memcpy(m+0x31,sequence,sizeof(sequence)); }
    memcpy(m+0x16,instrument,sizeof(instrument));
    CHECK(atari8_rmt_player_open(&player,data,6u+0x41u,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK && player.voice[0].note==5);
    for (unsigned i=0;i<2000 && player.song.sequence_line==0;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.song.sequence_line==1 && player.voice[0].note==20 &&
          player.voice[0].track_note==20 && player.voice[0].resolved_note==20 &&
          player.voice[0].envelope.looped &&
          player.track_volume[0]==12);
    /* Direct-frequency command with linked bass uses the resolved note.
     * A pending note must change the 16-bit divider without retriggering. */
    m[0x31]=255; m[0x32]=0; m[0x33]=1;
    m[0x16+14]=m[0x16+17]=0x16;
    CHECK(atari8_rmt_player_open(&player,data,6u+0x41u,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK && player.voice[1].note==5);
    uint16_t initial=(uint16_t)(player.core.pokey[0].audf[0] |
                                ((uint16_t)player.core.pokey[0].audf[1]<<8));
    for (unsigned i=0;i<2000 && player.song.sequence_line==0;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    uint16_t changed=(uint16_t)(player.core.pokey[0].audf[0] |
                                ((uint16_t)player.core.pokey[0].audf[1]<<8));
    CHECK(player.song.sequence_line==1 && player.voice[1].resolved_note==20 &&
          player.voice[1].envelope.looped && changed!=initial);
}

static void volume_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    /* Track volume 5 and envelope 9 -> rounded 45/15 = 3. */
    data[6+0x27]=0x40; data[6+0x28]=1;
    data[6+0x21]=0x99; data[6+0x24]=0x99;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.track_volume[0]==5 && player.core.pokey[0].audc[0]==0xa3);
    /* A later volume-only track event changes the existing voice. */
    data[6+0x29]=0xbd; data[6+0x2a]=2; /* volume 10 */
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<4000;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.track_volume[0]==10 && player.core.pokey[0].audc[0]==0xa6);
    /* The retained fractional slide phase must not round a newly selected
     * track volume upward. 7 -> 5 with envelope 9 must produce volume 3. */
    n=fixture(data,false);
    data[6+0x1a]=0x10;
    data[6+0x27]=0xc0; data[6+0x28]=1;
    data[6+0x29]=0x7d; data[6+0x2a]=1;
    data[6+0x21]=data[6+0x24]=0x99;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<4000;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.track_volume[0]==5 && player.core.pokey[0].audc[0]==0xa3);
}

static void linked_bass_test(bool stereo)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x2c]=0; /* both voices compete for the first pair */
    if (stereo) data[6+0x30]=0;
    data[6+0x27]=0xd8;
    data[6+0x22]=6; data[6+0x23]=0;
    data[6+0x25]=0x0a; data[6+0x26]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        CHECK(player.core.pokey[chip].audctl==0x50 && player.core.pokey[chip].audc[0]==0 &&
              player.core.pokey[chip].audc[1]==0xcf);
    }
    for (unsigned i=1;i<=1000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        CHECK(player.core.pokey[chip].audctl==0 && player.core.pokey[chip].audc[0]==0xaf &&
              player.core.pokey[chip].audc[1]==0xaf);
}

static void filter_test(bool stereo, unsigned channel)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer player;
    int16_t frame[2];
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b+channel]=0;
    if (stereo) data[6+0x2f+channel]=0;
    data[6+0x27]=0xd8;
    data[6+0x22]=0x8a; data[6+0x23]=0;
    data[6+0x25]=0x0a; data[6+0x26]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        CHECK(player.core.pokey[chip].audf[channel]==60 && player.core.pokey[chip].audc[channel]==0xaf);
        if (channel<2u)
            CHECK(player.core.pokey[chip].audctl==(channel==0u ? 4u : 2u) &&
                  player.core.pokey[chip].audf[channel+2u]==61 &&
                  player.core.pokey[chip].audc[channel+2u]==0);
        else CHECK(player.core.pokey[chip].audctl==0);
    }
    for (unsigned i=1;i<=1000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        CHECK(player.core.pokey[chip].audctl==0);
}

static void filter_collision_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x2d]=0;
    data[6+0x27]=0xd8;
    data[6+0x22]=0x8a; data[6+0x23]=0;
    data[6+0x25]=0x0a; data[6+0x26]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audctl==4 && player.core.pokey[0].audf[2]==61 &&
          player.core.pokey[0].audc[2]==0);
    for (unsigned i=1;i<=1000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audctl==0 && player.core.pokey[0].audf[2]==60 &&
          player.core.pokey[0].audc[2]==0xaf);
}

static void fast_distortion_test(bool stereo, unsigned channel, bool audible)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,2,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b+channel]=0;
    if (stereo) data[6+0x2f+channel]=0;
    data[6+0x27]=0xd8;
    data[6+0x21]=data[6+0x24]=audible ? 0xff : 0;
    data[6+0x22]=6; data[6+0x25]=10;
    data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_FAST_DISTORTIONS|ATARI8_RMT_TUNING_DISPATCH;
    tuning.fast_distortion_mask=1u<<3; memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        CHECK(player.core.pokey[chip].audctl==(audible && !(channel&1u) ? (channel==0u ? 0x40u : 0x20u) : 0u));
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) CHECK(player.core.pokey[chip].audctl==0);
}

static void odd_distortion_test(bool stereo, unsigned channel, bool audible)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,2,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b+channel]=0; if (stereo) data[6+0x2f+channel]=0;
    data[6+0x27]=0xd8; data[6+0x21]=data[6+0x24]=audible ? 0xff : 0;
    data[6+0x22]=data[6+0x25]=6; data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_TUNING_ODD_DISTORTION|ATARI8_RMT_TUNING_AUDCTL_DISTORTION|
                   ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    tuning.per_distortion_mask=tuning.odd_distortion_mask=1u<<3;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; tuning.distortion_audctl[1][3]=0xa8;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        CHECK(player.core.pokey[chip].audf[channel]==((channel&1u) ? 63u : 31u));
        CHECK(player.core.pokey[chip].audctl==(audible && !(channel&1u) ? (channel==0u ? 0xd0u : 0xa8u) : 0u));
    }
}

static void filter_odd_test(bool stereo, unsigned filter_channel)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,10,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b+filter_channel]=0; data[6+0x2d]=0;
    if (stereo) { data[6+0x2f+filter_channel]=0; data[6+0x31]=0; }
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x86;
    data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_FILTER_ODD|ATARI8_RMT_LOW_UNMODULATED|
        ATARI8_RMT_PRESERVE_FILTER_VOICE|ATARI8_RMT_TUNING_ODD_DISTORTION|
        ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.filter_odd_mask=tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; tuning.distortion_audctl[1][3]=0xa8;
    memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        const Atari8Pokey *p=&player.core.pokey[chip];
        CHECK(p->audctl==(filter_channel ? 2u : 4u));
        CHECK(p->audf[filter_channel]==63u && p->audf[filter_channel+2u]==64u);
        CHECK(p->audc[2]==0xafu);
        if (filter_channel==1u) CHECK(p->audf[2]==63u);
    }
}

static void preenabled_filter_odd_test(bool stereo, bool second_filter, bool both_preenabled)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,10,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b]=0;
    if (second_filter) data[6+0x2c]=0;
    if (stereo) { data[6+0x2f]=0; if (second_filter) data[6+0x30]=0; }
    data[6+0x27]=0xd8; data[6+0x19]=both_preenabled ? 0x06 : 0x04;
    data[6+0x22]=data[6+0x25]=0x86; data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_FILTER_ODD|ATARI8_RMT_LOW_UNMODULATED|
        ATARI8_RMT_PRESERVE_FILTER_VOICE|ATARI8_RMT_TUNING_ODD_DISTORTION|
        ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.filter_odd_mask=tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        const Atari8Pokey *p=&player.core.pokey[chip];
        CHECK(p->audf[0]==(second_filter && !both_preenabled ? 63u : 31u));
        CHECK(p->audf[2]==64u);
        CHECK(p->audctl==(second_filter && !both_preenabled ? 0x06u : (both_preenabled ? 0xd6u : 0xd4u)));
    }
}

static void preenabled_second_filter_odd_test(bool stereo, bool first_filter)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,10,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2c]=data[6+0x2d]=0;
    if (first_filter) data[6+0x2b]=0;
    if (stereo) { data[6+0x30]=data[6+0x31]=0; if (first_filter) data[6+0x2f]=0; }
    data[6+0x27]=0xd8; data[6+0x19]=0x02;
    data[6+0x22]=data[6+0x25]=0x86; data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_FILTER_ODD|ATARI8_RMT_LOW_UNMODULATED|
        ATARI8_RMT_PRESERVE_FILTER_VOICE|ATARI8_RMT_TUNING_ODD_DISTORTION|
        ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.filter_odd_mask=tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[1][3]=0xa8; memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        const Atari8Pokey *p=&player.core.pokey[chip];
        CHECK(p->audf[2]==(first_filter ? 64u : 31u));
        CHECK(p->audf[3]==64u);
        CHECK(p->audctl==(first_filter ? 0x06u : 0xaau));
    }
}

static void preenabled_filter_low_voice_test(bool stereo, bool both_preenabled, bool second_filter, bool preserve)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,10,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b]=data[6+0x2d]=0;
    if (second_filter) data[6+0x2c]=0;
    if (stereo) { data[6+0x2f]=data[6+0x31]=0; if (second_filter) data[6+0x30]=0; }
    data[6+0x27]=0xd8; data[6+0x19]=both_preenabled ? 0x06 : 0x04;
    data[6+0x22]=data[6+0x25]=0x86; data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_FILTER_ODD|ATARI8_RMT_LOW_UNMODULATED|
        ATARI8_RMT_TUNING_ODD_DISTORTION|
        ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    if (preserve) tuning.present|=ATARI8_RMT_PRESERVE_FILTER_VOICE;
    tuning.filter_odd_mask=tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; tuning.distortion_audctl[1][3]=0xa8;
    memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        CHECK(player.core.pokey[chip].audf[2]==(!preserve || (second_filter && !both_preenabled) ? 64u : 31u));
        CHECK((player.core.pokey[chip].audc[2]&15u)==(preserve ? 15u : 0u));
        player.track_volume[chip*4u+2u]=0;
    }
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        CHECK(player.core.pokey[chip].audf[2]==64u);
}

static void preenabled_second_filter_first_voice_test(bool stereo)
{
    uint8_t data[128], unfiltered[19]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,10,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b]=data[6+0x2c]=0;
    if (stereo) data[6+0x2f]=data[6+0x30]=0;
    data[6+0x27]=0xd8; data[6+0x19]=0x02;
    data[6+0x22]=data[6+0x25]=0x86; data[6+0x23]=data[6+0x26]=0;
    memcpy(unfiltered,data+6+0x14,sizeof(unfiltered));
    unfiltered[14]=unfiltered[17]=0x06;
    tuning.present=ATARI8_RMT_FILTER_ODD|ATARI8_RMT_LOW_UNMODULATED|
        ATARI8_RMT_TUNING_ODD_DISTORTION|ATARI8_RMT_TUNING_AUDCTL_DISTORTION|
        ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.filter_odd_mask=tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        player.voice[chip*4u].envelope.instrument.data=unfiltered;
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
        CHECK(player.core.pokey[chip].audf[0]==31u);
        CHECK(player.core.pokey[chip].audctl==0xd2u);
    }
}

static void low_unmodulated_test(bool stereo, unsigned channel, unsigned command)
{
    uint8_t data[128]; size_t n=fixture(data,stereo);
    Atari8RmtPlayer player; Atari8RmtTuning tuning={0};
    static const uint8_t dispatch[]={0,2,4,2,8,10,12,44};
    memset(data+6+0x2b,0xff,stereo ? 8u : 4u);
    data[6+0x2b+channel]=0; if (stereo) data[6+0x2f+channel]=0;
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=(uint8_t)((command<<4)|6u);
    data[6+0x23]=data[6+0x26]=17;
    tuning.present=ATARI8_RMT_LOW_UNMODULATED|ATARI8_RMT_TUNING_ODD_DISTORTION|
                   ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.low_unmodulated_mask=tuning.per_distortion_mask=tuning.odd_distortion_mask=8;
    tuning.per_distortion[3][24]=31; tuning.odd_distortion[3][24]=63;
    memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_register_tick(&player)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
        CHECK(player.core.pokey[chip].audf[channel]==(!(channel&1u) ? 31u : (command==1u ? 17u : 80u)));
}

static void filter_polyphonic_edges(void)
{
    uint8_t data[128], instrument_data[19];
    Atari8RmtInstrument extra;
    Atari8RmtPlayer player;
    int16_t frame[2];
    size_t n=fixture(data,false);
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0xea;
    data[6+0x23]=data[6+0x26]=2;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audf[0]==60 && player.core.pokey[0].audf[2]==63);
    for (unsigned i=1;i<=1000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audf[2]==65);

    n=fixture(data,false); data[6+0x27]=0xd8;
    memcpy(instrument_data,data+6+0x14,sizeof(instrument_data));
    data[6+0x21]=data[6+0x24]=0; data[6+0x22]=data[6+0x25]=0x8a;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&player.song.info,0,&extra)==ATARI8_RMT_OK);
    extra.data=instrument_data; instrument_data[14]=instrument_data[17]=0x0a;
    instrument_data[15]=instrument_data[18]=0;
    CHECK(atari8_rmt_voice_init_note(&player.voice[2],&extra,24)==ATARI8_RMT_OK);
    player.voice[2].channel=2; player.active[2]=true; player.track_volume[2]=15;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audctl==0 && player.core.pokey[0].audc[2]==0xaf &&
          player.core.pokey[0].audf[2]==60);

    n=fixture(data,false); data[6+0x27]=0xd8;
    memcpy(instrument_data,data+6+0x14,sizeof(instrument_data));
    data[6+0x22]=data[6+0x25]=0x8a; data[6+0x23]=data[6+0x26]=0;
    instrument_data[14]=instrument_data[17]=0x7a; instrument_data[15]=instrument_data[18]=0x80;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&player.song.info,0,&extra)==ATARI8_RMT_OK);
    extra.data=instrument_data;
    CHECK(atari8_rmt_voice_init_note(&player.voice[2],&extra,24)==ATARI8_RMT_OK);
    player.voice[2].channel=2; player.active[2]=true; player.track_volume[2]=15;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audctl==4 && player.core.pokey[0].audf[2]==61 &&
          player.core.pokey[0].audc[2]==0xff);

    n=fixture(data,false); data[6+0x27]=0xd8;
    memcpy(instrument_data,data+6+0x14,sizeof(instrument_data));
    data[6+0x22]=data[6+0x25]=0x7a; data[6+0x23]=data[6+0x26]=0x80;
    instrument_data[14]=instrument_data[17]=0x06; instrument_data[15]=instrument_data[18]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&player.song.info,0,&extra)==ATARI8_RMT_OK);
    extra.data=instrument_data;
    CHECK(atari8_rmt_voice_init_note(&player.voice[1],&extra,24)==ATARI8_RMT_OK);
    player.voice[1].channel=1; player.active[1]=true; player.track_volume[1]=15;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audctl==0x50 && player.core.pokey[0].audc[0]==0xff);
}

static void portamento_retrigger_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x27]=0xd8; data[6+0x29]=0xe3; data[6+0x2a]=3;
    data[6+0x22]=0x5b; data[6+0x23]=0x12;
    data[6+0x25]=0x0b; data[6+0x26]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned tick=0;tick<8;++tick) {
        uint64_t target=(uint64_t)tick*player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
        while (player.frames<target) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK(player.core.pokey[0].audf[0]==2u*(tick+1u));
    }
}

static void manual_audctl_test(bool stereo)
{
    uint8_t data[128];
    Atari8RmtPlayer player;
    int16_t frame[2];
    for (unsigned mask=1;mask<=255;mask<<=1) {
        size_t n=fixture(data,stereo);
        data[6+0x19]=(uint8_t)mask;
        data[6+0x22]=data[6+0x25]=0x0a;
        data[6+0x23]=data[6+0x26]=0;
        data[6+0x27]=0xd8;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK(player.core.pokey[0].audctl==mask);
        if (stereo) CHECK(player.core.pokey[1].audctl==mask);
    }
    size_t n=fixture(data,false);
    data[6+0x19]=1;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    Atari8RmtInstrument second;
    CHECK(atari8_rmt_instrument(&player.song.info,0,&second)==ATARI8_RMT_OK);
    second.audctl=0x80;
    CHECK(atari8_rmt_voice_init_note(&player.voice[1],&second,24)==ATARI8_RMT_OK);
    player.voice[1].channel=1; player.active[1]=true;
    player.track_volume[1]=15; player.volume_phase[1]=128;
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK && player.core.pokey[0].audctl==0x81);
}

static void command7_audctl_test(bool stereo)
{
    uint8_t data[128]; int16_t frame[2];
    Atari8RmtPlayer player;
    Atari8RmtTuning tuning={0};
    size_t n=fixture(data,stereo);
    data[6+0x22]=0x7a; data[6+0x23]=0x80;
    data[6+0x25]=0x0a; data[6+0x26]=0;
    data[6+0x27]=0xd8;
    tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    for (unsigned i=0;i<1100;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audctl==0x80 && player.voice[0].note==24);
    if (stereo) CHECK(player.core.pokey[1].audctl==0x80 && player.voice[4].note==24);
}

static void command7_two_tone_test(bool stereo)
{
    uint8_t data[128]; int16_t frame[2];
    Atari8RmtPlayer player;
    Atari8RmtTuning tuning={0};
    size_t n=fixture(data,stereo);
    data[6+0x22]=data[6+0x25]=0x7a;
    data[6+0x23]=0xfe; data[6+0x26]=0xfd;
    data[6+0x27]=0xd8;
    tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].skctl==0x8b);
    if (stereo) CHECK(player.core.pokey[1].skctl==0x8b);
    for (unsigned i=1;i<1100;++i) {
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
            CHECK((player.core.pokey[chip].skctl&3u)!=0 && player.core.pokey[chip].init_hold_clocks==0);
    }
    CHECK(player.core.pokey[0].skctl==3);
    if (stereo) CHECK(player.core.pokey[1].skctl==3);
    for (unsigned i=1100;i<2050;++i) {
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip)
            CHECK((player.core.pokey[chip].skctl&3u)!=0 && player.core.pokey[chip].init_hold_clocks==0);
    }
    CHECK(player.core.pokey[0].skctl==0x8b);
    if (stereo) CHECK(player.core.pokey[1].skctl==0x8b);
}

static void command7_two_tone_priority_test(void)
{
    uint8_t data[128],other[19]; int16_t frame[2];
    Atari8RmtPlayer player; Atari8RmtInstrument ins;
    Atari8RmtTuning tuning={0};
    for (unsigned reverse=0;reverse<2;++reverse) {
        size_t n=fixture(data,false);
        data[6+0x22]=data[6+0x25]=0x7a;
        data[6+0x23]=data[6+0x26]=(uint8_t)(reverse ? 0xfd : 0xfe);
        memcpy(other,data+6+0x14,sizeof(other));
        other[15]=other[18]=(uint8_t)(reverse ? 0xfe : 0xfd);
        tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_instrument_playback(&player.song.info,0,&ins)==ATARI8_RMT_OK);
        ins.data=other; ins.size=sizeof(other);
        CHECK(atari8_rmt_voice_init_note(&player.voice[1],&ins,24)==ATARI8_RMT_OK);
        player.voice[1].channel=1; player.voice[1].tuning=&tuning; player.active[1]=true;
        player.track_volume[1]=15;
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK(player.core.pokey[0].skctl==(reverse ? 0x03 : 0x8b));
    }
}

static void command7_two_tone_pcm_test(void)
{
    uint8_t data[128],other[19];
    int16_t samples[2][2000];
    Atari8RmtTuning tuning={0};
    tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
    for (unsigned enabled=0;enabled<2;++enabled) {
        Atari8RmtPlayer player; Atari8RmtInstrument ins;
        size_t n=fixture(data,false);
        data[6+0x22]=data[6+0x25]=0x7a;
        data[6+0x23]=data[6+0x26]=(uint8_t)(enabled ? 0xfe : 0xfd);
        data[6+0x27]=0xdc; /* note 28 */
        memcpy(other,data+6+0x14,sizeof(other));
        other[14]=other[17]=0x0a; other[15]=other[18]=0;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_instrument_playback(&player.song.info,0,&ins)==ATARI8_RMT_OK);
        ins.data=other; ins.size=sizeof(other);
        CHECK(atari8_rmt_voice_init_note(&player.voice[1],&ins,26)==ATARI8_RMT_OK);
        player.voice[1].channel=1; player.voice[1].tuning=&tuning; player.active[1]=true;
        player.track_volume[1]=0; /* timer 2 still runs silently */
        for (unsigned i=0;i<2000;++i) {
            int16_t frame[2];
            CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
            samples[enabled][i]=frame[0];
        }
    }
    CHECK(memcmp(samples[0],samples[1],sizeof(samples[0]))!=0);
}

static void linked_slide_profile_test(void)
{
    uint8_t data[128],other[19];
    Atari8RmtTuning tuning={0};
    for (unsigned hold=0;hold<2;++hold) {
        Atari8RmtPlayer player; Atari8RmtInstrument ins; int16_t frame[2];
        size_t n=fixture(data,false);
        data[6+0x1a]=0x80;
        data[6+0x22]=data[6+0x25]=0x0a;
        data[6+0x23]=data[6+0x26]=0;
        data[6+0x27]=0xd8;
        memcpy(other,data+6+0x14,sizeof(other));
        other[6]=0; other[14]=other[17]=0x06;
        tuning.present=hold ? ATARI8_RMT_HOLD_LINKED_VOICE : 0;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_instrument_playback(&player.song.info,0,&ins)==ATARI8_RMT_OK);
        ins.data=other; ins.size=sizeof(other);
        CHECK(atari8_rmt_voice_init_note(&player.voice[1],&ins,12)==ATARI8_RMT_OK);
        player.voice[1].channel=1; player.voice[1].tuning=&tuning; player.active[1]=true;
        player.track_volume[1]=15;
        for (unsigned i=0;i<11000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK((player.core.pokey[0].audctl&0x50u)==0x50u);
        CHECK(hold ? player.track_volume[0]==15 : player.track_volume[0]<15);
        CHECK(hold ? !player.voice[0].envelope.looped : player.voice[0].envelope.looped);
        player.track_volume[1]=0;
        for (unsigned i=0;i<4000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK((player.core.pokey[0].audctl&0x50u)==0 && player.track_volume[0]<(hold ? 15 : 10) &&
              player.voice[0].envelope.looped);
    }
}

static void linked_filter_profile_test(void)
{
    uint8_t data[128],other[19];
    Atari8RmtTuning tuning={0};
    for (unsigned priority=0;priority<2;++priority) {
        Atari8RmtPlayer player; Atari8RmtInstrument ins; int16_t frame[2];
        size_t n=fixture(data,false);
        data[6+0x22]=data[6+0x25]=0x8a;
        data[6+0x23]=data[6+0x26]=0;
        data[6+0x27]=0xd8;
        memcpy(other,data+6+0x14,sizeof(other));
        other[14]=other[17]=0x06;
        tuning.present=priority ? ATARI8_RMT_LINKED_FILTER_PRIORITY : 0;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_set_tuning(&player,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_instrument_playback(&player.song.info,0,&ins)==ATARI8_RMT_OK);
        ins.data=other; ins.size=sizeof(other);
        CHECK(atari8_rmt_voice_init_note(&player.voice[1],&ins,12)==ATARI8_RMT_OK);
        player.voice[1].channel=1; player.voice[1].tuning=&tuning; player.active[1]=true;
        player.track_volume[1]=15;
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK(player.core.pokey[0].audctl==(priority ? 0x50 : 0x04));
        CHECK(priority ? player.core.pokey[0].audc[0]==0 : player.core.pokey[0].audc[0]==0xaf);
    }
}

static void manual_filter_self_link_test(void)
{
    static const uint8_t instrument[]={
        0x0c,0x0c,0x10,0x0d,0x36,0x02,0x0f,0x10,0x01,0x01,
        0x66,0x00,0x38,0xa0,0xe7,0x6e,0x5f,0x96,0x1b
    };
    uint8_t data[128]; size_t n=fixture(data,true);
    Atari8RmtPlayer player; int16_t frame[2];
    memcpy(data+6+0x14,instrument,sizeof(instrument));
    data[6+0x27]=0xd8;
    data[6+0x2b]=data[6+0x2f]=0xff;
    data[6+0x2c]=data[6+0x30]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    uint64_t target=(uint64_t)player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
    while (player.frames<target) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned chip=0;chip<2;++chip) {
        CHECK(player.core.pokey[chip].audctl==0x52);
        CHECK(player.core.pokey[chip].audf[1]==0 && player.core.pokey[chip].audf[3]==138);
    }
}

static void manual_filter_multivoice_test(unsigned which)
{
    static const uint8_t instruments[7][2][19]={
        {{0x0c,0x0c,0x10,0x0d,0x85,0xf2,0x51,0x90,0x04,0x01,0x9d,0x00,0x3a,0x91,0xa7,0xbc,0xdc,0xb2,0xf5},
         {0x0c,0x0c,0x10,0x0d,0x27,0xe2,0xcd,0x40,0x10,0x00,0x81,0x00,0x0b,0x33,0xc8,0xa1,0x5d,0x97,0xd3}},
        {{0x0c,0x0c,0x10,0x0d,0x56,0x5b,0xc1,0xd0,0x10,0x00,0xe2,0x00,0x42,0x66,0xb1,0x64,0xcc,0xd5,0xf8},
         {0x0c,0x0c,0x10,0x0d,0xd5,0xc6,0x0a,0x10,0x00,0x00,0xf0,0x00,0x7b,0xba,0x67,0x50,0xb0,0x1e,0xbe}},
        {{0x0c,0x0c,0x10,0x0d,0x7b,0xbd,0xe7,0x10,0x04,0x03,0xf2,0x00,0xc2,0x98,0x88,0x61,0xd1,0x39,0x67},
         {0x0c,0x0c,0x10,0x0d,0xdd,0x99,0x74,0x40,0x01,0x03,0x55,0x00,0x31,0xd3,0xbe,0x3a,0x1d,0xd6,0x24}},
        {{0x0c,0x0c,0x10,0x0d,0x2c,0x5f,0x15,0xc0,0x10,0x01,0xb3,0x00,0x9e,0x82,0xbf,0x22,0x1b,0x4b,0x6c},
         {0x0c,0x0c,0x10,0x0d,0x1e,0x40,0x4c,0x90,0x00,0x00,0x75,0x00,0x97,0x1a,0xb7,0x95,0x1b,0xae,0xd2}},
        {{0x0c,0x0c,0x10,0x0d,0x28,0xf1,0x4c,0x40,0x00,0x00,0x2c,0x00,0x8a,0xc9,0xf6,0x40,0x1d,0x23,0x47},
         {0x0c,0x0c,0x10,0x0d,0xa7,0xce,0xc4,0xa0,0x02,0x03,0x83,0x00,0x18,0x95,0x02,0xac,0x6f,0xa6,0x7d}},
        {{0x0c,0x0c,0x10,0x0d,0xa7,0x1f,0xb1,0xf0,0x04,0x03,0x22,0x00,0x07,0x8c,0xbc,0x74,0x55,0x86,0x40},
         {0x0c,0x0c,0x10,0x0d,0x31,0x92,0x14,0xc0,0xff,0x01,0x6c,0x00,0x04,0x05,0x6c,0x02,0x15,0x3b,0x54}},
        {{0x0c,0x0c,0x10,0x0d,0xfa,0xe4,0xa4,0x70,0xff,0x03,0x67,0x00,0x55,0x0e,0x65,0x2b,0x13,0xa8,0x30},
         {0x0c,0x0c,0x10,0x0d,0x01,0x27,0x70,0xb0,0x10,0x00,0x57,0x00,0xc3,0x11,0x96,0x49,0xbc,0x7e,0xa5}}
    };
    static const uint8_t tracks[]={0xd8,3,0x7d,1,0xde,7,0x3e,61,
                                   0xd8,7,0xbd,2,0xd2,3,0x3e,61};
    static const uint8_t sequences[7][8]={{0,1,255,255,255,255,255,255},
        {1,0,0,255,1,1,0,1},{1,1,255,255,0,255,1,0},
        {1,255,1,0,255,1,255,0},{1,1,1,1,0,1,1,0},{1,255,1,0,0,1,1,0},
        {0,1,255,0,255,1,255,1}};
    static const uint8_t expected[7][5]={{216,1,59,228,242},{122,2,1,243,223},
        {96,0,122,2,189},{106,0,200,2,127},{100,0,122,2,255},{208,0,132,3,191},{73,0,0,0,239}};
    static const unsigned speeds[7]={2,3,2,3,4,4,3}, ticks[7]={2,8,11,14,8,2,8}, chips[7]={0,0,1,0,1,1,0};
    uint8_t data[128]={0},*m=data+6;
    Atari8RmtPlayer player; int16_t frame[2];
    unsigned speed=speeds[which], tick=ticks[which], chip=chips[which];
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x59;
    memcpy(m,"RMT8",4); m[4]=64; m[5]=4; m[6]=(uint8_t)speed; m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x14; m[11]=0x40;
    m[12]=0x16; m[13]=0x40; m[14]=0x4e; m[15]=0x40;
    { static const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x46,0x40,0x40};
      memcpy(m+0x10,pointers,sizeof(pointers)); }
    memcpy(m+0x18,instruments[which][0],19); memcpy(m+0x2b,instruments[which][1],19);
    memcpy(m+0x3e,tracks,sizeof(tracks)); memcpy(m+0x4e,sequences[which],8);
    m[0x56]=0xfe; m[0x58]=0x4e; m[0x59]=0x40;
    CHECK(atari8_rmt_player_open(&player,data,6+0x5a,0,48000,false)==ATARI8_RMT_OK);
    uint64_t cycles=(uint64_t)tick*312u*114u+(speed-1u)*player.interval_cycles;
    uint64_t target=cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
    while (player.frames<target) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    for (unsigned ch=0;ch<4;++ch) CHECK(player.core.pokey[chip].audf[ch]==expected[which][ch]);
    CHECK(player.core.pokey[chip].audctl==expected[which][4]);
}

static void manual_filter_last_join_test(void)
{
    static const uint8_t instrument[]={
        0x0c,0x0c,0x10,0x0d,0x91,0x7c,0x24,0xa0,0xff,0x00,
        0x0e,0x00,0x28,0xd4,0xc7,0x72,0xa4,0x8f,0x61
    };
    uint8_t data[128]; size_t n=fixture(data,true);
    Atari8RmtPlayer player; int16_t frame[2];
    memcpy(data+6+0x14,instrument,sizeof(instrument));
    data[12]=1; data[6+0x27]=0xd8;
    memset(data+6+0x2b,0xff,8);
    data[6+0x2f]=data[6+0x32]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[1].audctl==0x7c && player.core.pokey[1].audf[0]==114 &&
          player.core.pokey[1].audf[2]==132 && player.core.pokey[1].audf[3]==3);
    data[12]=2;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    uint64_t target=(uint64_t)player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
    while (player.frames<target) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[1].audctl==0x7c &&
          player.core.pokey[1].audf[0]==114 && player.core.pokey[1].audf[2]==132 &&
          player.core.pokey[1].audf[3]==114);
}

static void filter_linked_test(unsigned source, unsigned bass)
{
    uint8_t original[128], data[128]={0}, *m=data+6;
    Atari8RmtPlayer player;
    int16_t frame[2];
    uint8_t expected;
    fixture(original,false);
    memcpy(m,original+6,16);
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x4d;
    m[8]=0x10; m[10]=0x14; m[12]=0x16; m[14]=0x46;
    const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40};
    memcpy(m+0x10,pointers,sizeof(pointers));
    memcpy(m+0x18,original+6+0x14,19); memcpy(m+0x2b,m+0x18,19);
    m[0x26]=m[0x29]=0x8a; m[0x27]=m[0x2a]=0;
    m[0x39]=m[0x3c]=6; m[0x3a]=m[0x3d]=0;
    const uint8_t track0[]={0xd8,3,0x3e,63}, track1[]={0xd8,7,0x3e,63};
    memcpy(m+0x3e,track0,4); memcpy(m+0x42,track1,4);
    memset(m+0x46,0xff,4); m[0x46+source]=0; m[0x46+bass]=1;
    m[0x4a]=0xfe; m[0x4c]=0x46; m[0x4d]=0x40;
    CHECK(atari8_rmt_player_open(&player,data,6+0x4e,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audctl==(source==0 ? 4 : 2));
    CHECK(player.core.pokey[0].audf[source]==60 && player.core.pokey[0].audc[source]==0xaf);
    CHECK(player.core.pokey[0].audf[source+2]==61 && player.core.pokey[0].audc[source+2]==0);
    if (bass!=source+2) {
        expected=95; /* standard-driver C-bass tuning at note 24 */
        CHECK(player.core.pokey[0].audf[bass]==expected && player.core.pokey[0].audc[bass]==0xcf);
    }
}

static void filter_and_bass_same_voice_test(void)
{
    uint8_t data[128], expected;
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x2b]=0xff; data[6+0x2c]=0; data[6+0x27]=0xd8;
    data[6+0x22]=data[6+0x25]=0x86;
    data[6+0x23]=data[6+0x26]=0;
    expected=95; /* standard-driver C-bass tuning at note 24 */
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audctl==2 && player.core.pokey[0].audf[1]==expected &&
          player.core.pokey[0].audc[1]==0xcf && player.core.pokey[0].audf[3]==(uint8_t)(expected+1u) &&
          player.core.pokey[0].audc[3]==0);
}

static void note_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x27]=0xd8; /* note 24, volume 15 */
    data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audf[0]==60 && player.core.pokey[0].audc[0]==0xaf);
    data[6+0x1c]=2; data[6+0x1e]=1;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<1000;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audf[0]==61 && player.core.pokey[0].audc[0]==0xaf);
    data[6+0x1d]=1;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<1000;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.core.pokey[0].audf[0]==62 && player.core.pokey[0].audc[0]==0xaf);
}

static void slide_test(void)
{
    static const uint8_t expected[]={7,7,6,6,5,5,4,4,4,4,4,4};
    static const uint8_t changed[]={15,15,14,14,10,10,9,9};
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    data[6+0x1a]=0x80; data[6+0x1b]=0x40;
    data[6+0x27]=0xc0; data[6+0x28]=1; /* volume 7 */
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned tick=0;tick<sizeof(expected);++tick) {
        uint64_t target=(uint64_t)tick*player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
        while (player.frames<target)
            CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        CHECK((player.core.pokey[0].audc[0]&15u)==expected[tick]);
    }
    /* A volume-only row resets the slide accumulator to the new volume. */
    n=fixture(data,false);
    data[6+0x1a]=0x80;
    data[6+0x29]=0xbd; data[6+0x2a]=2;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned tick=0;tick<sizeof(changed);++tick) {
        uint64_t target=(uint64_t)tick*player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
        while (player.frames<target)
            CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
        if ((player.core.pokey[0].audc[0]&15u)!=changed[tick])
            fprintf(stderr,"slide change tick %u got %u expected %u\n",tick,
                    player.core.pokey[0].audc[0]&15u,changed[tick]);
        CHECK((player.core.pokey[0].audc[0]&15u)==changed[tick]);
    }
    n=fixture(data,false);
    data[6+0x1a]=0xff; data[6+0x1b]=0xc0;
    data[6+0x27]=0xc0; data[6+0x28]=1;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<7000;++i) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK((player.core.pokey[0].audc[0]&15u)==7);
}

static void slide_rebase_test(void)
{
    static const struct {
        uint8_t initial, changed, slide, expected[10];
    } cases[]={
        {10,4,24,{10,9,9,9,3,3,3,2,2,1}},
        {1,1,16,{1,1,0,0,1,1,1,1,0,0}},
        {7,10,128,{6,4,2,0,9,7,5,3,1,0}}
    };
    for (unsigned k=0;k<sizeof(cases)/sizeof(cases[0]);++k) {
        uint8_t data[128];
        size_t n=fixture(data,false);
        Atari8RmtPlayer player;
        int16_t frame[2];
        memmove(data+6+0x2d,data+6+0x2b,8);
        n+=2; data[4]+=2; data[6+14]=0x2d; data[6+0x33]=0x2d;
        data[6+6]=4; data[6+0x1a]=cases[k].slide;
        data[6+0x27]=(uint8_t)(((cases[k].initial&3u)<<6)|24u);
        data[6+0x28]=(uint8_t)(cases[k].initial>>2);
        data[6+0x29]=(uint8_t)(((cases[k].changed&3u)<<6)|0x3du);
        data[6+0x2a]=(uint8_t)(cases[k].changed>>2);
        data[6+0x2b]=0x3e; data[6+0x2c]=62;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        for (unsigned tick=0;tick<10;++tick) {
            uint64_t cycles=(uint64_t)tick*312u*114u+3u*player.interval_cycles;
            uint64_t target=cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
            while (player.frames<target) CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
            CHECK((player.core.pokey[0].audc[0]&15u)==cases[k].expected[tick]);
        }
    }
}

static void instrument_speed_test(bool ntsc, unsigned speed)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    uint32_t expected=(ntsc ? 262u : 312u)*114u/speed;
    data[12]=(uint8_t)speed;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,ntsc)==ATARI8_RMT_OK &&
          player.interval_cycles==expected);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audf[0]==60 && player.remaining_ticks==4u*speed-1u);
    unsigned long initial=(unsigned long)expected*player.pcm.cycle_units/player.pcm.clock_units;
    for (unsigned long i=1;i<initial;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK &&
          player.core.pokey[0].audf[0]==100 && player.remaining_ticks==4u*speed-2u);
    for (unsigned i=0;i<5000 && player.song.pattern_row==1;++i)
        CHECK(atari8_rmt_player_next(&player,frame)==ATARI8_RMT_OK);
    CHECK(player.song.pattern_row==2 && player.remaining_ticks==4u*speed-1u);
}

static int dump_slide(unsigned slide, unsigned minimum, unsigned track, unsigned envelope)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    int16_t frame[2];
    if (slide>255u || minimum>15u || track>15u || envelope>15u) return 2;
    data[6+0x1a]=(uint8_t)slide; data[6+0x1b]=(uint8_t)(minimum<<4);
    data[6+0x27]=(uint8_t)((track&3u)<<6); data[6+0x28]=(uint8_t)(track>>2);
    data[6+0x21]=data[6+0x24]=(uint8_t)(envelope*17u);
    if (atari8_rmt_player_open(&player,data,n,0,48000,false)!=ATARI8_RMT_OK) return 1;
    for (unsigned tick=0;tick<40;++tick) {
        uint64_t target=(uint64_t)tick*player.interval_cycles*player.pcm.cycle_units/player.pcm.clock_units+1u;
        while (player.frames<target)
            if (atari8_rmt_player_next(&player,frame)!=ATARI8_RMT_OK) return 1;
        printf("%u\n",player.core.pokey[0].audc[0]&15u);
    }
    return ferror(stdout) ? 1 : 0;
}

static void stereo_skctl_timing(void)
{
    uint8_t bytes[128];
    Atari8RmtPlayer p;
    Atari8RmtTuning tuning={0};
    tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
    size_t n=fixture(bytes,false);
    CHECK(atari8_rmt_player_open(&p,bytes,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_write_timing(&p,RMT_WRITES_SKCTL)==ATARI8_RMT_UNSUPPORTED);
    n=named_fixture(bytes,true,true);
    CHECK(atari8_rmt_player_open(&p,bytes,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_write_timing(&p,RMT_WRITES_SKCTL)==ATARI8_RMT_UNSUPPORTED);
    n=fixture(bytes,true);
    bytes[6+0x22]=bytes[6+0x25]=0x7a;
    bytes[6+0x23]=0xfe; bytes[6+0x26]=0xfd;
    CHECK(atari8_rmt_player_open(&p,bytes,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_fastplay(&p,1)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_write_timing(&p,RMT_WRITES_SKCTL)==ATARI8_RMT_UNSUPPORTED);
    CHECK(atari8_rmt_player_set_fastplay(&p,2)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_write_timing(&p,RMT_WRITES_SKCTL)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_tuning(&p,&tuning)==ATARI8_RMT_OK);
    for (unsigned tick=0;tick<4;tick++) {
        unsigned old=tick%2?0x8b:3, value=tick%2?3:0x8b;
        for (unsigned cycle=0;cycle<228;cycle++) {
            bool ready;
            int16_t pcm[2];
            CHECK(atari8_rmt_player_cycle(&p,pcm,&ready)==ATARI8_RMT_OK);
            CHECK(p.core.pokey[0].skctl==(cycle<181?old:value));
            CHECK(p.core.pokey[1].skctl==(cycle<185?old:value));
            if (cycle>=173) CHECK(p.pending_index==18u+(cycle>=181)+(cycle>=185));
        }
    }
}

static void timed_write_test(bool stereo)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo);
    Atari8RmtPlayer player, snapshot, immediate;
    int16_t left[2],right[2],baseline[2];
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_open(&immediate,data,n,0,48000,false)==ATARI8_RMT_OK);
    { uint32_t saved=immediate.interval_base;
      immediate.interval_base=stereo ? 173u : 94u;
      CHECK(atari8_rmt_player_set_timed_writes(&immediate,true)==ATARI8_RMT_UNSUPPORTED && !immediate.timed_writes);
      ++immediate.interval_base;
      CHECK(atari8_rmt_player_set_timed_writes(&immediate,true)==ATARI8_RMT_OK && immediate.timed_writes);
      CHECK(atari8_rmt_player_set_timed_writes(&immediate,false)==ATARI8_RMT_OK && !immediate.timed_writes);
      immediate.interval_base=saved; }
    CHECK(atari8_rmt_player_set_timed_writes(&player,true)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,left)==ATARI8_RMT_OK &&
          player.pending_index==0 && player.core.pokey[0].audf[0]==0);
    CHECK(atari8_rmt_player_next(&immediate,baseline)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_set_timed_writes(&player,false)==ATARI8_RMT_BAD_FORMAT);
    snapshot=player;
    for (unsigned i=0;i<4000;++i) {
        CHECK(atari8_rmt_player_next(&player,left)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_next(&snapshot,right)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_next(&immediate,baseline)==ATARI8_RMT_OK);
        CHECK(left[0]==right[0] && left[1]==right[1] &&
              player.pending_index==snapshot.pending_index);
        if (player.pending_index==(stereo ? 18u : 9u))
            for (unsigned chip=0;chip<(stereo ? 2u : 1u);++chip) {
                CHECK(!memcmp(player.core.pokey[chip].audf,immediate.core.pokey[chip].audf,4));
                CHECK(!memcmp(player.core.pokey[chip].audc,immediate.core.pokey[chip].audc,4));
                CHECK(player.core.pokey[chip].audctl==immediate.core.pokey[chip].audctl);
            }
        if (i==4) {
            CHECK(player.pending_index==(stereo ? 18u : 9u));
            CHECK(player.core.pokey[0].audf[0]==60 && player.core.pokey[0].audc[0]==0xaf);
            if (stereo) CHECK(player.core.pokey[1].audf[0]==60 && player.core.pokey[1].audc[0]==0xaf);
        }
    }
}

static void stripped_v2_test(bool stereo)
{
    uint8_t v1[128],v2[128];
    size_t n=fixture(v1,stereo);
    Atari8RmtPlayer a,b;
    int16_t first[2],second[2];
    memcpy(v2,v1,n); v2[13]=2;
    CHECK(atari8_rmt_player_open(&a,v1,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_open(&b,v2,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(a.song.info.version==1 && b.song.info.version==2);
    for (unsigned i=0;i<5000;++i) {
        CHECK(atari8_rmt_player_next(&a,first)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_player_next(&b,second)==ATARI8_RMT_OK);
        CHECK(first[0]==second[0] && first[1]==second[1]);
    }
}

static void fractional_timing(bool ntsc, unsigned speed)
{
    uint8_t data[128]; size_t size=fixture(data,false);
    Atari8RmtPlayer player; int16_t pcm[2];
    unsigned frame_cycles=(ntsc ? 262u : 312u)*114u;
    unsigned base=frame_cycles/speed, remainder=frame_cycles%speed;
    data[12]=(uint8_t)speed;
    CHECK(atari8_rmt_player_open(&player,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_player_next(&player,pcm)==ATARI8_RMT_OK);
    for (unsigned tick=1;tick<=2u*speed;++tick) {
        CHECK(player.interval_phase==(tick*remainder)%speed);
        CHECK(player.interval_cycles==base+(tick*remainder/speed-(tick-1u)*remainder/speed));
        if (tick<2u*speed) {
            unsigned before=player.remaining_ticks;
            do { CHECK(atari8_rmt_player_next(&player,pcm)==ATARI8_RMT_OK); }
            while (player.remaining_ticks==before);
        }
    }
}

static void single_cycle_playback(bool ntsc, bool timed, bool stereo, bool legacy, uint32_t rate, bool fast)
{
    uint8_t data[128];
    size_t size=fixture(data,stereo);
    if (legacy) {
        uint8_t *m=data+6;
        memmove(m+0x24,m+0x21,size-6u-0x21u);
        memset(m+0x14,0,16);
        m[0x1c]=8; m[7]=0; m[14]=0x2e; m[0x12]=0x2a;
        m[stereo ? 0x38 : 0x34]=0x2e;
        data[4]+=3; size+=3;
    }
    if (!fast && (legacy || !stereo)) data[12]=7; /* fractional clock remainders */
    Atari8RmtPlayer a,b;
    int16_t expected[2],actual[2];
    bool ready=false;
    CHECK(atari8_rmt_player_open(&a,data,size,0,rate,ntsc)==ATARI8_RMT_OK);
    if (fast) CHECK(atari8_rmt_player_set_fastplay(&a,stereo ? 2 : 1)==ATARI8_RMT_OK);
    if (timed) {
        uint32_t saved=a.interval_base;
        a.interval_base=legacy ? (stereo ? 177u : 96u) : (stereo ? 173u : 94u);
        CHECK(atari8_rmt_player_set_timed_writes(&a,true)==ATARI8_RMT_UNSUPPORTED);
        ++a.interval_base;
        CHECK(atari8_rmt_player_set_timed_writes(&a,true)==ATARI8_RMT_OK);
        a.interval_base=saved;
    }
    b=a;
    CHECK(atari8_rmt_player_cycle(&b,actual,&ready)==ATARI8_RMT_OK && !ready);
    CHECK(atari8_rmt_player_set_tuning(&b,NULL)==ATARI8_RMT_BAD_FORMAT);
    b=a;
    for (unsigned i=0;i<(fast ? 128u : 2000u);++i) {
        CHECK(atari8_rmt_player_next(&a,expected)==ATARI8_RMT_OK);
        ready=false;
        while (!ready) CHECK(atari8_rmt_player_cycle(&b,actual,&ready)==ATARI8_RMT_OK);
        CHECK(!memcmp(expected,actual,sizeof(expected)) && !memcmp(&a,&b,sizeof(a)));
    }
}

int main(int argc, char **argv)
{
    uint8_t data[128];
    size_t n=fixture(data,false);
    Atari8RmtPlayer player;
    if (argc==6 && !strcmp(argv[1],"--slide"))
        return dump_slide((unsigned)strtoul(argv[2],NULL,0),
                          (unsigned)strtoul(argv[3],NULL,0),
                          (unsigned)strtoul(argv[4],NULL,0),
                          (unsigned)strtoul(argv[5],NULL,0));
    CHECK(argc<=3 && (argc<3 || !strcmp(argv[2],"--stereo")));
    if (argc>=2) {
        if (argc==3) n=fixture(data,true);
        FILE *f=fopen(argv[1],"wb");
        CHECK(f && fwrite(data,1,n,f)==n && fclose(f)==0);
        n=fixture(data,false);
    }
    data[12]=9;
    CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_UNSUPPORTED);
    for (unsigned speed=5;speed<=8;++speed) {
        data[12]=(uint8_t)speed;
        CHECK(atari8_rmt_player_open(&player,data,n,0,48000,false)==ATARI8_RMT_OK);
        CHECK(player.interval_cycles==312u*114u/speed);
        fractional_timing(false,speed); fractional_timing(true,speed);
    }
    playback(false); playback(true); speed_boundary();
    register_ticks(false,false); register_ticks(true,false);
    register_ticks(false,true); register_ticks(true,true);
    control_cycle(false,false,false); control_cycle(true,false,false);
    control_cycle(false,true,false); control_cycle(true,true,false);
    control_cycle(false,false,true); control_cycle(true,true,true);
    for (unsigned mode=0;mode<8;++mode) {
        bool ntsc=(mode&1)!=0,stereo=(mode&2)!=0,legacy=(mode&4)!=0;
        single_cycle_playback(ntsc,false,stereo,legacy,48000,false);
        single_cycle_playback(ntsc,true,stereo,legacy,48000,false);
        single_cycle_playback(ntsc,true,stereo,legacy,8000,true);
        single_cycle_playback(ntsc,true,stereo,legacy,192000,true);
    }
    stale_invalid_instrument_preserves_voice();
    early_end_note_test();
    stripped_v2_test(false); stripped_v2_test(true);
    stereo_skctl_timing();
    timed_write_test(false); timed_write_test(true);
    linked_bass_test(false); linked_bass_test(true);
    for (unsigned ch=0;ch<4;++ch) { filter_test(false,ch); filter_test(true,ch); }
    filter_collision_test();
    filter_odd_test(false,0); filter_odd_test(false,1);
    filter_odd_test(true,0); filter_odd_test(true,1);
    preenabled_filter_odd_test(false,false,false); preenabled_filter_odd_test(false,true,false);
    preenabled_filter_odd_test(true,false,false); preenabled_filter_odd_test(true,true,false);
    preenabled_filter_odd_test(false,true,true); preenabled_filter_odd_test(true,true,true);
    preenabled_second_filter_odd_test(false,false); preenabled_second_filter_odd_test(false,true);
    preenabled_second_filter_odd_test(true,false); preenabled_second_filter_odd_test(true,true);
    preenabled_filter_low_voice_test(false,false,false,true); preenabled_filter_low_voice_test(true,false,false,true);
    preenabled_filter_low_voice_test(false,true,false,true); preenabled_filter_low_voice_test(true,true,false,true);
    preenabled_filter_low_voice_test(false,false,true,true); preenabled_filter_low_voice_test(true,false,true,true);
    preenabled_filter_low_voice_test(false,true,false,false); preenabled_filter_low_voice_test(true,true,false,false);
    preenabled_second_filter_first_voice_test(false); preenabled_second_filter_first_voice_test(true);
    for (unsigned ch=0;ch<4;++ch) {
        fast_distortion_test(false,ch,true); fast_distortion_test(true,ch,true);
        fast_distortion_test(false,ch,false); fast_distortion_test(true,ch,false);
        odd_distortion_test(false,ch,true); odd_distortion_test(true,ch,true);
        odd_distortion_test(false,ch,false); odd_distortion_test(true,ch,false);
        for (unsigned cmd=1;cmd<=4;++cmd) if (cmd!=3u) {
            low_unmodulated_test(false,ch,cmd); low_unmodulated_test(true,ch,cmd);
        }
    }
    filter_polyphonic_edges();
    portamento_retrigger_test();
    manual_audctl_test(false); manual_audctl_test(true);
    command7_audctl_test(false); command7_audctl_test(true);
    command7_two_tone_test(false); command7_two_tone_test(true);
    command7_two_tone_priority_test();
    command7_two_tone_pcm_test();
    linked_slide_profile_test();
    linked_filter_profile_test();
    manual_filter_self_link_test();
    manual_filter_multivoice_test(0); manual_filter_multivoice_test(1);
    manual_filter_multivoice_test(2); manual_filter_multivoice_test(3); manual_filter_multivoice_test(4);
    manual_filter_multivoice_test(5);
    manual_filter_multivoice_test(6);
    manual_filter_last_join_test();
    filter_linked_test(0,1); filter_linked_test(0,3); filter_linked_test(1,3);
    filter_and_bass_same_voice_test();
    volume_test();
    note_test();
    slide_test();
    slide_rebase_test();
    for (unsigned speed=2;speed<=4;++speed) {
        instrument_speed_test(false,speed);
        instrument_speed_test(true,speed);
    }
    puts("PASS: experimental RMT PCM player subset");
    return 0;
}
