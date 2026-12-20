#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void row_commands(void)
{
    const uint8_t p0[]={0x40,0xc3,0x82,0xd1,12,0xfe};
    const uint8_t p1[]={0xc0,0x40,5,0xfe,0xfe};
    const uint8_t p2[]={0x7f,0xcd,0,0xfe,0xfe};
    const uint8_t p3[]={0xd5,0x41,7,0xfe,0xfe};
    const uint8_t *patterns[]={p0,p1,p2,p3}; const size_t sizes[]={sizeof p0,sizeof p1,sizeof p2,sizeof p3};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,254,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    uint8_t data[4096]; size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,3,2);
    for (unsigned variant=0;variant<4;++variant) {
        Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&s,&m,0,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.pattern_started && !f.row_decoded);
        CHECK(s.calls==1 && s.next_position==1);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded && f.row==0);
        CHECK(s.tempo==1 && s.timer==1); /* Channel 0 overrides channel 3's D5. */
        CHECK(f.channels[0].note==12 && f.channels[0].attenuation==12 && f.channels[0].spacing==2);
        CHECK(f.channels[1].pitch==3 && f.channels[1].attenuation==0); /* instrument resets attenuation */
        CHECK(f.channels[2].instrument==31 && f.channels[2].instrument_selected && f.channels[2].note==0);
        CHECK(f.channels[3].instrument==1 && f.channels[3].instrument_selected);
        CHECK((f.flags[0]&(ATARI8_MPT_EVENT_NOTE|ATARI8_MPT_EVENT_TEMPO|ATARI8_MPT_EVENT_SPACING))==
              (ATARI8_MPT_EVENT_NOTE|ATARI8_MPT_EVENT_TEMPO|ATARI8_MPT_EVENT_SPACING));
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && !f.row_decoded);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded && f.row==1);
        CHECK(!f.flags[0] && f.channels[0].offset==5 && f.channels[0].skip==1);
        CHECK(f.flags[1]==ATARI8_MPT_EVENT_NO_NOTE && !f.channels[1].attenuation);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && !f.row_decoded);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded && f.row==2);
        CHECK(!f.flags[0] && f.channels[0].skip==0);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.stopped && !s.playing);
        Atari8MptSequence before=s; Atari8MptSequenceFrame saved=f;
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_EOF);
        CHECK(!memcmp(&s,&before,sizeof s) && !memcmp(&f,&saved,sizeof f));
    }
}
static void jumps_and_limits(void)
{
    const uint8_t pattern[]={0xfe},*patterns[]={pattern,pattern,pattern,pattern};
    const size_t sizes[]={1,1,1,1};
    uint8_t tracks[4][8]={{0,0,0xfe,0,0,0,0xfe,0},{0xff,2,0xfe,0,1,0,0xfe,0},
        {0,0,0xfe,0,2,0,0xfe,0},{0,0,0xfe,0,3,0,0xfe,0}};
    uint8_t data[4096]; Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    size_t size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,3)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.pattern_started);
    CHECK(f.channels[0].order_position==0 && f.channels[1].order_position==2 && s.next_position==3);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.stopped);
    tracks[0][0]=0xff; tracks[0][1]=0;
    size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    Atari8MptSequence before=s; memset(&f,0xa5,sizeof f); Atari8MptSequenceFrame saved=f;
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&s,&before,sizeof s) && !memcmp(&f,&saved,sizeof f));
    tracks[0][1]=128;
    size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.stopped);
    CHECK(atari8_mpt_sequence_open(&s,&m,128,10)==ATARI8_MPT_OUT_OF_RANGE);
}
static void prefixes(void)
{
    uint8_t p[256]; memset(p,0xc0,sizeof p);
    const uint8_t *patterns[]={p,NULL,NULL,NULL}; size_t sizes[]={256,0,0,0};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{1,0,0xfe,0},{1,0,0xfe,0}};
    uint8_t data[4096]; Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,2,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    Atari8MptSequence before=s; Atari8MptSequenceFrame saved=f;
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&before,&s,sizeof s) && !memcmp(&saved,&f,sizeof f));
    p[255]=0xfe;
    size=mpt_sequence_fixture(data,patterns,sizes,tracks,2,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.channels[0].offset==0);
    sizes[0]=1;
    size=mpt_sequence_fixture(data,patterns,sizes,tracks,2,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_BAD_FORMAT);
    p[0]=0xe0; p[1]=0xfe; sizes[0]=2;
    size=mpt_sequence_fixture(data,patterns,sizes,tracks,64,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,2)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && s.row==65 && (f.flags[0]&ATARI8_MPT_EVENT_BREAK));
    before=s; saved=f;
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_LIMIT);
    CHECK(!memcmp(&before,&s,sizeof s) && !memcmp(&saved,&f,sizeof f));
}
static void raw_timers(void)
{
    const uint8_t p[]={0xfe,0xfe},*patterns[]={p,p,p,p}; size_t sizes[]={2,2,2,2};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    uint8_t data[4096]; Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,0,6);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,300)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.pattern_started);
    for (unsigned i=0;i<255;++i) CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && !f.row_decoded && !f.stopped);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.stopped && s.calls==257);
    size=mpt_sequence_fixture(data,patterns,sizes,tracks,2,0);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,300)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded && s.tempo==255);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded);
}
static void shared_tail(void)
{
    const uint8_t p[]={0x40,5,0xfe},*patterns[]={p,NULL,NULL,NULL}; const size_t sizes[]={3,0,0,0};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{1,0,0xfe,0},{1,0,0xfe,0}};
    uint8_t data[4096]; size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,2,2);
    unsigned address=data[0x46]|(unsigned)data[0x47]<<8;
    mpt_put16(data+0x48,address+1);
    Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(m.patterns[0].size==1);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded);
    CHECK(f.channels[0].instrument_selected && f.channels[0].note==5 && f.channels[1].note==5);
    CHECK(f.channels[0].offset==2 && f.channels[1].offset==1);
}
static void padded_gap(void)
{
    const uint8_t p[]={0xfe},*patterns[]={p,p,p,p}; const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,0xff,4},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    uint8_t data[4096]; size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,64,6);
    for (unsigned i=0;i<96;++i) {
        unsigned value=data[6+i*2]|(unsigned)data[7+i*2]<<8;
        if (value) mpt_put16(data+6+i*2,value-6);
    }
    mpt_put16(data+4,(data[4]|(unsigned)data[5]<<8)-6);
    unsigned address=0x4000+0x1ca; const unsigned lengths[]={8,10,4,4};
    for (unsigned ch=0;ch<4;++ch) {
        data[0x1c6+ch]=(uint8_t)address; data[0x1ca+ch]=(uint8_t)(address>>8); address+=lengths[ch];
    }
    Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK && m.padded_tracks);
    CHECK(m.track_length[1]==10 && m.tracks[1].size==8);
    CHECK(atari8_mpt_sequence_open(&s,&m,3,10)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.stopped);
}
static void finite_track_end(void)
{
    uint8_t bytes[256]; memset(bytes,0xfe,sizeof bytes);
    const uint8_t *patterns[]={bytes,bytes,bytes,bytes}; const size_t sizes[]={256,256,256,256};
    uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    uint8_t data[4096]; Atari8Mpt m; Atari8MptSequence strict,finite; Atari8MptSequenceFrame a,b;
    const unsigned row_counts[]={1,0,255},limits[]={8,1024,2040};
    for (unsigned test=0;test<3;++test) {
        size_t size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,(uint8_t)row_counts[test],2);
        CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MD2,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&strict,&m,0,limits[test]+1)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&finite,&m,0,limits[test])==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        for (unsigned call=0;call<limits[test];++call) {
            CHECK(atari8_mpt_sequence_step(&strict,&a)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_OK);
            CHECK(!memcmp(&a,&b,sizeof a));
        }
        Atari8MptSequence before=finite,expected=finite,old_strict=strict;
        Atari8MptSequenceFrame saved=b;
        CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_EOF);
        expected.playing=false; expected.end_reason=ATARI8_MPT_ENDED_TRACK0;
        CHECK(!memcmp(&finite,&expected,sizeof finite) && !memcmp(&saved,&b,sizeof b));
        CHECK(finite.calls==limits[test] && finite.timer==before.timer);
        CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_EOF);
        CHECK(atari8_mpt_sequence_step(&strict,&a)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&strict,&old_strict,sizeof strict));
    }
    size_t size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&finite,&m,0,7)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned i=0;i<7;++i) CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_LIMIT); /* still owes a valid row */
    Atari8MptSequence before=finite;
    CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_STRICT)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&before,&finite,sizeof finite));
    /* A jump to a nonexistent entry is corruption, even when it equals the
     * sequential endpoint. A time-progressing jump back is a genuine loop. */
    tracks[0][0]=0xff; tracks[0][1]=4;
    size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&finite,&m,0,32)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    before=finite;
    CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&before,&finite,sizeof finite));
    tracks[0][0]=0; tracks[0][1]=0; tracks[0][6]=0xff; tracks[0][7]=0;
    size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&finite,&m,0,32)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned i=0;i<32;++i) CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_LIMIT && finite.playing);
    tracks[0][0]=0xfe;
    size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&finite,&m,0,32)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_OK && b.stopped);
    CHECK(finite.end_reason==ATARI8_MPT_ENDED_STOP);
}
static void finite_index_wrap(void)
{
    uint8_t data[4096];
    for (unsigned entries=128;entries<=129;++entries) {
        memset(data,0,sizeof data); data[0]=data[1]=255; mpt_put16(data+2,0x4000);
        unsigned first=0x1ca+entries*8; size_t size=6+first+1;
        mpt_put16(data+4,0x4000+first); mpt_put16(data+0x46,0x4000+first);
        data[6+first]=0xfe; data[0x1ce]=1; data[0x1cf]=2;
        for (unsigned ch=0;ch<4;++ch) {
            unsigned address=0x4000+0x1ca+ch*entries*2;
            data[0x1c6+ch]=(uint8_t)address; data[0x1ca+ch]=(uint8_t)(address>>8);
        }
        Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
        CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&s,&m,127,10)==ATARI8_MPT_OK);
        Atari8MptSequence before=s;
        Atari8MptResult expected=entries==128 ? ATARI8_MPT_OK : ATARI8_MPT_UNSUPPORTED;
        CHECK(atari8_mpt_sequence_set_end_policy(&s,ATARI8_MPT_END_TRACK0)==expected);
        if (entries==129) { CHECK(!memcmp(&before,&s,sizeof s)); continue; }
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && s.next_position==0 && s.track_end_pending);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK && f.row_decoded);
        CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_EOF && s.calls==2);
    }
}
static void finite_short_side_track(void)
{
    const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes}; const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    uint8_t data[4096]; size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,1,2);
    /* A valid padded-save layout whose channel 1 lacks the final order.
     * That control error must not be hidden by finite-end policy. */
    for (unsigned i=0;i<96;++i) {
        unsigned value=data[6+i*2]|(unsigned)data[7+i*2]<<8;
        if (value) mpt_put16(data+6+i*2,value-6);
    }
    mpt_put16(data+4,(data[4]|(unsigned)data[5]<<8)-6);
    unsigned address=0x4000+0x1ca; const unsigned lengths[]={8,6,6,6};
    for (unsigned ch=0;ch<4;++ch) {
        data[0x1c6+ch]=(uint8_t)address; data[0x1ca+ch]=(uint8_t)(address>>8); address+=lengths[ch];
    }
    Atari8Mpt m; Atari8MptSequence s; Atari8MptSequenceFrame f;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_open(&s,&m,0,32)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&s,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned i=0;i<6;++i) CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_OK);
    Atari8MptSequence before=s; Atari8MptSequenceFrame saved=f;
    CHECK(atari8_mpt_sequence_step(&s,&f)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&s,&before,sizeof s) && !memcmp(&f,&saved,sizeof f));
    CHECK(s.playing && s.end_reason==ATARI8_MPT_ENDED_NONE);
}
static void stop_origin(void)
{
    const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes};
    const size_t sizes[]={1,1,1,1};
    for(unsigned variant=0;variant<4;++variant)for(unsigned ch=0;ch<4;++ch)
    for(unsigned indirect=0;indirect<2;++indirect){
        uint8_t tracks[4][8]={{0}};tracks[ch][0]=indirect?0xff:0xfe;tracks[ch][1]=indirect?0x80:0;
        uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
        Atari8Mpt module;Atari8MptSequence state;Atari8MptSequenceFrame frame;
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&state,&module,0,8)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_OK&&frame.stopped&&frame.stop_channel==ch);
        CHECK(!state.playing&&state.end_reason==ATARI8_MPT_ENDED_STOP);
        Atari8MptSequenceFrame saved=frame;
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_EOF&&!memcmp(&saved,&frame,sizeof frame));
    }
}
static void finite_jump_only_end(void)
{
    const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes};
    const size_t sizes[]={1,1,1,1};
    for(unsigned variant=0;variant<4;++variant)
    for(unsigned chain=0;chain<2;++chain)for(unsigned at_budget=0;at_budget<2;++at_budget){
        uint8_t tracks[4][8]={{0,0,0xff,1,0xfe,0,0xfe,0},
            {0,0,0,0,0,0,0,0},{0,0,0,0,0,0,0,0},{0,0,0,0,0,0,0,0}};
        if(chain){tracks[0][3]=2;tracks[0][4]=0xff;tracks[0][5]=1;}
        uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,
            (const uint8_t (*)[8])tracks,1,2);
        Atari8Mpt m;Atari8MptSequence strict,finite;Atari8MptSequenceFrame a,b;
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&strict,&m,0,8)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&finite,&m,0,at_budget?2:8)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        for(unsigned call=0;call<2;++call){
            CHECK(atari8_mpt_sequence_step(&strict,&a)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_OK);
            CHECK(!memcmp(&a,&b,sizeof a));
        }
        Atari8MptSequence old_strict=strict,expected=finite;
        Atari8MptSequenceFrame saved=b;
        expected.playing=false;expected.end_reason=ATARI8_MPT_ENDED_TRACK0;
        CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_EOF);
        CHECK(!memcmp(&finite,&expected,sizeof finite)&&!memcmp(&b,&saved,sizeof b));
        CHECK(finite.calls==2);
        CHECK(atari8_mpt_sequence_step(&finite,&b)==ATARI8_MPT_EOF);
        CHECK(!memcmp(&finite,&expected,sizeof finite)&&!memcmp(&b,&saved,sizeof b));
        CHECK(atari8_mpt_sequence_step(&strict,&a)==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&strict,&old_strict,sizeof strict));
    }
}
static void side_track_jump_cycle_is_error(void)
{
    const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes};
    const size_t sizes[]={1,1,1,1};
    for(unsigned variant=0;variant<4;++variant)for(unsigned ch=1;ch<4;++ch){
        uint8_t tracks[4][8]={{0}};
        tracks[ch][2]=0xff;tracks[ch][3]=1;
        uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,
            (const uint8_t (*)[8])tracks,1,2);
        Atari8Mpt m;Atari8MptSequence state;Atari8MptSequenceFrame frame;
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_open(&state,&m,0,8)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&state,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_OK);
        Atari8MptSequence before=state;Atari8MptSequenceFrame saved=frame;
        CHECK(atari8_mpt_sequence_step(&state,&frame)==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&state,&before,sizeof state)&&!memcmp(&frame,&saved,sizeof frame));
        CHECK(state.playing&&state.end_reason==ATARI8_MPT_ENDED_NONE);
    }
}
#include "atari8_mpt_finite_reference.h"
static void reserved_reference_bounds(void)
{
    const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes};
    const size_t sizes[]={1,1,1,1};
    uint8_t tracks[4][8]={{64,0,0xff,0,0,0,0,0}};
    uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,
        (const uint8_t (*)[8])tracks,1,2);
    unsigned load=data[2]|(unsigned)data[3]<<8;
    unsigned first=data[0x1c6]|(unsigned)data[0x1ca]<<8;
    size_t offset=6u+first-load;
    CHECK(atari8_mpt_reference_reserved_track0(data,size,0));
    CHECK(atari8_mpt_reference_reserved_track0(data,size,2));
    CHECK(!atari8_mpt_reference_reserved_track0(NULL,size,0));
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,1));
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,256));
    for(size_t end=0;end<offset+2u;++end)
        CHECK(!atari8_mpt_reference_reserved_track0(data,end,0));
    for(unsigned token=0;token<256;++token){
        data[offset]=(uint8_t)token;data[offset+1]=0;
        CHECK(atari8_mpt_reference_reserved_track0(data,size,0)==(token>=64&&token<254));
    }
    data[offset]=255;data[offset+1]=1; /* jump to second pair */
    data[offset+2]=64;data[offset+3]=0;
    CHECK(atari8_mpt_reference_reserved_track0(data,size,0));
    data[offset+2]=255;data[offset+3]=0; /* two-entry cycle */
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
    data[offset+1]=128;
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
    data[offset+1]=4; /* outside the declared track */
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
    data[0x1c7]=(uint8_t)(first+1);data[0x1cb]=(uint8_t)((first+1)>>8);
    data[offset]=64; /* incomplete pair */
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
    data[0x1c7]=(uint8_t)(first-1);data[0x1cb]=(uint8_t)((first-1)>>8);
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
    data[0x1c6]=data[0x1ca]=0; /* pointer below load */
    CHECK(!atari8_mpt_reference_reserved_track0(data,size,0));
}
static void reserved_policy_matrix(void)
{
 const uint8_t bytes[]={0xfe},*patterns[]={bytes,bytes,bytes,bytes};
 const size_t sizes[]={1,1,1,1};
 for(unsigned variant=0;variant<4;++variant)for(unsigned token=64;token<254;++token)
 for(unsigned route=0;route<8;++route){
  uint8_t tracks[4][8]={{0}};
  if(route<4){
   if(route&1u){tracks[0][2]=255;tracks[0][3]=2;tracks[0][4]=(uint8_t)token;tracks[0][5]=254;}
   else{tracks[0][2]=(uint8_t)token;tracks[0][3]=13;}
  }else if(route==4){tracks[0][0]=(uint8_t)token;tracks[0][1]=129;}
  else{tracks[route-4][2]=(uint8_t)token;tracks[route-4][3]=13;}
  uint8_t data[4096];size_t size=mpt_sequence_fixture(data,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
  Atari8Mpt module;Atari8MptSequence strict,finite;Atari8MptSequenceFrame first,second;
  CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_sequence_open(&strict,&module,0,8)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_sequence_open(&finite,&module,0,route<4&&(route&2u)?2:8)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_sequence_set_end_policy(&finite,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
  memset(&first,0xa5,sizeof first);second=first;
  if(route!=4)for(unsigned call=0;call<2;++call){
   CHECK(atari8_mpt_sequence_step(&strict,&first)==ATARI8_MPT_OK);
   CHECK(atari8_mpt_sequence_step(&finite,&second)==ATARI8_MPT_OK);
   CHECK(!memcmp(&first,&second,sizeof first));
  }
  Atari8MptSequence before_strict=strict,before_finite=finite;
  Atari8MptSequenceFrame saved_first=first,saved_second=second;
  CHECK(atari8_mpt_sequence_step(&strict,&first)==ATARI8_MPT_UNSUPPORTED);
  CHECK(!memcmp(&strict,&before_strict,sizeof strict)&&!memcmp(&first,&saved_first,sizeof first));
  if(route<4){
   before_finite.playing=false;before_finite.end_reason=ATARI8_MPT_ENDED_TRACK0;
   CHECK(atari8_mpt_sequence_step(&finite,&second)==ATARI8_MPT_EOF);
   CHECK(finite.calls==2);
   CHECK(atari8_mpt_sequence_step(&finite,&second)==ATARI8_MPT_EOF);
  }else CHECK(atari8_mpt_sequence_step(&finite,&second)==ATARI8_MPT_UNSUPPORTED);
  CHECK(!memcmp(&finite,&before_finite,sizeof finite)&&!memcmp(&second,&saved_second,sizeof second));
  CHECK(atari8_mpt_reference_reserved_track0(data,size,route==4?0:2)==(route<5));
 }
}

int main(void)
{
    stop_origin(); row_commands(); jumps_and_limits(); prefixes(); raw_timers(); shared_tail(); padded_gap();
    finite_track_end(); finite_index_wrap(); finite_short_side_track(); finite_jump_only_end();
    side_track_jump_cycle_is_error(); reserved_reference_bounds(); reserved_policy_matrix();
    puts("PASS: MPT control sequencing, commands, jumps, byte timers and transactional limits"); return 0;
}
