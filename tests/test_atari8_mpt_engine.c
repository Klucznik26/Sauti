#include "../src/decoders/retro/atari8/atari8_mpt_engine.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static size_t fixture(uint8_t *data,unsigned *off,bool stop)
{
    const uint8_t p[]={0x40,7,0xfe},*patterns[]={p,p,p,p}; const size_t sizes[]={3,3,3,3};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,1,2);
    *off=(data[6]|(unsigned)data[7]<<8)-0x4000+6;
    for (unsigned ch=0;ch<4;++ch) if (stop) data[0x1d0+ch*8+2]=0xfe;
    for (unsigned i=0;i<16;++i) data[*off+2*i]=0xaf;
    data[*off+1]=7; data[*off+40]=0xb7;
    return size;
}
static void failure(Atari8MptEngine *s,const uint8_t *random,
    const Atari8MptBassTable *bass,Atari8MptResult expected)
{
    Atari8MptEngine before=*s; Atari8MptEngineFrame out,saved;
    memset(&out,0xa5,sizeof out); saved=out;
    CHECK(atari8_mpt_engine_step(s,random,bass,&out)==expected);
    CHECK(!memcmp(s,&before,sizeof before) && !memcmp(&out,&saved,sizeof out));
}
static void retry_and_stop(void)
{
    uint8_t data[4096]; unsigned off; size_t size=fixture(data,&off,true);
    Atari8Mpt m; Atari8MptEngine s; Atari8MptEngineFrame out;
    const uint8_t random[]={0xff,0x55,0xaa,0};
    for (unsigned variant=0;variant<2;++variant) {
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_engine_open(&s,&m,0,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_engine_step(&s,NULL,NULL,&out)==ATARI8_MPT_OK && out.control.pattern_started);
        CHECK(out.write_count==10 && out.writes[0].address==0xd20f && out.writes[0].value==3);
        /* Missing input must not consume the note or reset a live envelope. */
        failure(&s,NULL,NULL,ATARI8_MPT_UNSUPPORTED);
        Atari8MptEngine uninterrupted=s;
        CHECK(atari8_mpt_engine_step(&s,random,NULL,&out)==ATARI8_MPT_OK);
        Atari8MptEngineFrame expected;
        CHECK(atari8_mpt_engine_step(&uninterrupted,random,NULL,&expected)==ATARI8_MPT_OK);
        CHECK(!memcmp(&s,&uninterrupted,sizeof s) && !memcmp(&out,&expected,sizeof out));
        CHECK(out.control.row_decoded && out.control.call==2 && out.registers.audf[0]==0xb7);
        for (unsigned ch=0;ch<4;++ch) {
            CHECK(out.writes[1+ch].address==0xd200+2*ch && out.writes[1+ch].value==(0xb7&random[ch]));
            CHECK(out.writes[5+ch].address==0xd201+2*ch && out.writes[5+ch].value==0xaf);
        }
        CHECK(atari8_mpt_engine_step(&s,NULL,NULL,&out)==ATARI8_MPT_OK && out.control.stopped);
        CHECK(out.write_count==9);
        for (unsigned i=0;i<9;++i) CHECK(out.writes[i].address==0xd208-i && !out.writes[i].value);
        failure(&s,NULL,NULL,ATARI8_MPT_EOF);
    }
    /* A banked variant must not silently run through the unsampled engine. */
    for (unsigned variant=2;variant<4;++variant) {
        CHECK(atari8_mpt_parse(data,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        Atari8MptEngine before=s;
        CHECK(atari8_mpt_engine_open(&s,&m,0,100)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&s,&before,sizeof s));
    }
}
static void end_and_limit(void)
{
    uint8_t data[4096]; unsigned off; size_t size=fixture(data,&off,false);
    data[off+1]=0; data[off+35]=0x10;
    Atari8Mpt m; Atari8MptEngine s; Atari8MptEngineFrame out;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_open(&s,&m,0,100)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_step(&s,NULL,NULL,&out)==ATARI8_MPT_OK);
    failure(&s,NULL,NULL,ATARI8_MPT_UNSUPPORTED);
    uint8_t low[8]={0},high[8]={0}; low[7]=19; high[7]=231;
    Atari8MptBassTable bass={low,high,8};
    CHECK(atari8_mpt_engine_step(&s,NULL,&bass,&out)==ATARI8_MPT_OK);
    CHECK(out.writes[1].value==19 && out.writes[2].value==231);
    CHECK(atari8_mpt_engine_open(&s,&m,0,1)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_step(&s,NULL,NULL,&out)==ATARI8_MPT_OK);
    failure(&s,NULL,&bass,ATARI8_MPT_LIMIT);

    data[off+35]=0;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_open(&s,&m,0,100)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&s.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (;;) {
        Atari8MptEngine before=s; Atari8MptEngineFrame saved=out;
        Atari8MptResult r=atari8_mpt_engine_step(&s,NULL,NULL,&out);
        if (r==ATARI8_MPT_EOF) {
            CHECK(s.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0 && !s.sequence.playing);
            CHECK(s.sequence.calls==before.sequence.calls);
            CHECK(!memcmp(&s.instrument,&before.instrument,sizeof s.instrument));
            CHECK(!memcmp(&out,&saved,sizeof out)); break;
        }
        CHECK(r==ATARI8_MPT_OK && out.write_count==10);
    }
    failure(&s,NULL,NULL,ATARI8_MPT_EOF);
}
static void write_offsets(void)
{
    Atari8MptEngineFrame frame={0}; uint16_t offsets[10],saved[10];
    frame.write_count=10;
    const uint16_t standard[]={0,16,24,32,40,59,71,87,99,119};
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x0503,0x09c6,0x0a05,offsets)==ATARI8_MPT_OK);
    CHECK(!memcmp(offsets,standard,sizeof standard));
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x05ee,0x09c6,0x0a05,offsets)==ATARI8_MPT_OK);
    for (unsigned i=1;i<10;++i) CHECK(offsets[i]==standard[i]+1u);
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x05c5,0x09c6,0x0a05,offsets)==ATARI8_MPT_OK);
    for (unsigned i=1;i<10;++i) CHECK(offsets[i]==standard[i]+(i>=5u));
    frame.registers.envelopes[1].audctl=0x10;
    for (unsigned pitch=0;pitch<256;++pitch) {
        frame.bass_pitch=(uint8_t)pitch;
        CHECK(atari8_mpt_engine_write_offsets(&frame,0x0503,0x09c6,0x0a05,offsets)==ATARI8_MPT_OK);
        unsigned shift=19u+(0xc6u+pitch>255u)+(5u+pitch>255u);
        CHECK(offsets[0]==0);
        for (unsigned i=1;i<10;++i) CHECK(offsets[i]==standard[i]+shift);
    }
    frame.control.stopped=true; frame.write_count=9;
    offsets[9]=0xbeef;
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x0503,0,0,offsets)==ATARI8_MPT_OK);
    for (unsigned i=0;i<9;++i) CHECK(offsets[i]==10u*i);
    CHECK(offsets[9]==0xbeef);
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x05c5,0,0,offsets)==ATARI8_MPT_OK);
    for (unsigned i=0;i<9;++i) CHECK(offsets[i]==11u*i);
    memcpy(saved,offsets,sizeof saved); frame.write_count=8;
    CHECK(atari8_mpt_engine_write_offsets(&frame,0x0503,0,0,offsets)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(offsets,saved,sizeof saved));
}
int main(void)
{
    retry_and_stop(); end_and_limit(); write_offsets();
    puts("PASS: MPT/MPD combined step, relative writes, whole-call retries, ordered stop, finite EOF and limits");
    return 0;
}
