#include "../src/decoders/retro/atari8/atari8_mpt_instrument.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static size_t fixture(uint8_t *data,unsigned *offset)
{
    const uint8_t p[]={0xfe},*patterns[]={p,p,p,p}; const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,64,6);
    *offset=(data[6]|(unsigned)data[7]<<8)-0x4000+6;
    for (unsigned i=0;i<256;++i) data[0xc6+i]=(uint8_t)(i*37u+11u);
    for (unsigned i=0;i<16;++i) data[*offset+2*i]=0xaf;
    return size;
}
static void failure(Atari8MptInstrument *s,const Atari8MptSequenceFrame *control,
    const uint8_t *random,const Atari8MptBassTable *bass,Atari8MptResult expected)
{
    Atari8MptInstrument before=*s; Atari8MptInstrumentFrame out,saved;
    memset(&out,0xa5,sizeof out); saved=out;
    CHECK(atari8_mpt_instrument_tick(s,control,random,bass,&out)==expected);
    CHECK(!memcmp(s,&before,sizeof before) && !memcmp(&out,&saved,sizeof out));
}
static void external_inputs(void)
{
    uint8_t data[4096]; unsigned off; size_t size=fixture(data,&off);
    Atari8Mpt m; Atari8MptInstrument s; Atari8MptInstrumentFrame out;
    Atari8MptSequenceFrame control={0};
    for (unsigned ch=0;ch<4;++ch) {
        control.channels[ch].instrument_selected=true;
        control.channels[ch].pitch=7;
        control.flags[ch]=ATARI8_MPT_EVENT_NOTE;
    }
    data[off+1]=7; data[off+40]=0xb7;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_instrument_open(&s,&m)==ATARI8_MPT_OK);
    failure(&s,&control,NULL,NULL,ATARI8_MPT_UNSUPPORTED);
    const uint8_t random[]={0xff,0x55,0xaa,0};
    CHECK(atari8_mpt_instrument_tick(&s,&control,random,NULL,&out)==ATARI8_MPT_OK);
    for (unsigned ch=0;ch<4;++ch) CHECK(out.audf[ch]==(0xb7&random[ch]) && out.audc[ch]==0xaf);

    data[off+1]=0; data[off+35]=0x10;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_instrument_open(&s,&m)==ATARI8_MPT_OK);
    uint8_t low[8]={0},high[8]={0}; low[7]=19; high[7]=231;
    Atari8MptBassTable bass={low,high,7};
    failure(&s,&control,NULL,NULL,ATARI8_MPT_UNSUPPORTED);
    failure(&s,&control,NULL,&bass,ATARI8_MPT_UNSUPPORTED);
    bass.count=257;
    failure(&s,&control,NULL,&bass,ATARI8_MPT_UNSUPPORTED);
    bass.count=8;
    CHECK(atari8_mpt_instrument_tick(&s,&control,NULL,&bass,&out)==ATARI8_MPT_OK);
    CHECK(out.audf[0]==19 && out.audf[1]==231 && out.audctl==0x10);
    control.stopped=true;
    CHECK(atari8_mpt_instrument_tick(&s,&control,NULL,NULL,&out)==ATARI8_MPT_OK);
    CHECK(!out.audctl && !s.call_phase);
    for (unsigned ch=0;ch<4;++ch) CHECK(!out.audf[ch] && !out.audc[ch]);
}
static void dynamic_bounds(void)
{
    uint8_t data[4096]; unsigned off; (void)fixture(data,&off);
    /* No patterns after the instrument: transpose 0..2 fits, byte 3 does not. */
    memset(data+0x46,0,128);
    size_t size=off+39; mpt_put16(data+4,0x4000+(unsigned)size-7);
    Atari8Mpt m; Atari8MptInstrument s; Atari8MptInstrumentFrame out;
    Atari8MptSequenceFrame control={0};
    control.channels[0].instrument_selected=true;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_instrument_open(&s,&m)==ATARI8_MPT_OK);
    for (unsigned i=0;i<3;++i) CHECK(atari8_mpt_instrument_tick(&s,&control,NULL,NULL,&out)==ATARI8_MPT_OK);
    failure(&s,&control,NULL,NULL,ATARI8_MPT_BAD_FORMAT);
    data[off+35]=4; /* Filter parameter at byte 40 is also dynamically bounded. */
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_instrument_open(&s,&m)==ATARI8_MPT_OK);
    failure(&s,&control,NULL,NULL,ATARI8_MPT_BAD_FORMAT);
}
int main(void)
{
    external_inputs(); dynamic_bounds();
    puts("PASS: MPT instrument external RANDOM/bass inputs, stop, bounds and atomic failures");
    return 0;
}
