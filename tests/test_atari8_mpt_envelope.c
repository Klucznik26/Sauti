#include "../src/decoders/retro/atari8/atari8_mpt_envelope.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static size_t fixture(uint8_t *data,unsigned *offset)
{
    const uint8_t p[]={0xfe},*patterns[]={p,p,p,p}; const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    size_t size=mpt_sequence_fixture(data,patterns,sizes,tracks,64,6);
    unsigned address=data[6]|(unsigned)data[7]<<8; *offset=address-0x4000+6;
    for (unsigned i=0;i<16;++i) data[*offset+2*i]=0xaf;
    data[*offset+34]=2; data[*offset+35]=0x64;
    mpt_put16(data+8,0x4000+(unsigned)size-6);
    memset(data+size,0,48);
    for (unsigned i=0;i<16;++i) data[size+2*i]=(uint8_t)(0xa1+(i%15));
    data[size+34]=9; data[size+35]=0x40;
    size+=48; mpt_put16(data+4,0x4000+(unsigned)size-7);
    return size;
}
static void fade_and_selection(void)
{
    uint8_t data[4096]; unsigned offset; size_t size=fixture(data,&offset);
    Atari8Mpt m; Atari8MptEnvelope s; Atari8MptEnvelopeFrame f;
    Atari8MptChannel voice={0}; voice.instrument_selected=true;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
    for (unsigned call=0;call<16;++call) {
        CHECK(atari8_mpt_envelope_tick(&s,&voice,call ? 0 : ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
        CHECK(f.active && f.advanced && f.volume==0xaf && f.audctl==0x64 && !f.action);
        CHECK(s.offset==2*(call+1) && s.fade_period==2 && s.fade_counter==2);
    }
    for (unsigned call=0;call<30;++call) {
        CHECK(atari8_mpt_envelope_tick(&s,&voice,0,false,&f)==ATARI8_MPT_OK);
        CHECK(!f.advanced && s.offset==32 && f.volume==0xaf-(call+1)/2);
    }
    CHECK(f.volume==0xa0);
    for (unsigned i=0;i<20;++i) CHECK(atari8_mpt_envelope_tick(&s,&voice,0,false,&f)==ATARI8_MPT_OK && f.volume==0xa0);
    voice.attenuation=3;
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK && f.volume==0xac && s.offset==2);
    voice.instrument=1; voice.attenuation=0;
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_INSTRUMENT|ATARI8_MPT_EVENT_NO_NOTE,false,&f)==ATARI8_MPT_OK);
    CHECK(s.offset==4 && s.fade_period==2 && s.fade_counter==2 && f.volume==0xa2 && f.audctl==0x40);
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
    CHECK(s.offset==2 && s.fade_period==9 && s.fade_counter==9 && f.volume==0xa1);
    voice.instrument=2; /* Missing instrument does not retrigger old envelope. */
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
    CHECK(!f.active && !f.volume && !f.audctl && s.offset==2 && s.fade_period==9);
    voice.instrument=0;
    CHECK(atari8_mpt_envelope_tick(&s,&voice,0,false,&f)==ATARI8_MPT_OK && f.audctl==0x64);
    uint8_t cursor=s.offset;
    CHECK(atari8_mpt_envelope_tick(&s,&voice,0,true,&f)==ATARI8_MPT_OK);
    CHECK(!f.active && !f.volume && !f.audctl && s.offset==cursor && s.audctl==0x64);
    CHECK(!s.volume && !s.fade_period && !s.fade_counter);
}
static void byte_volume_and_actions(void)
{
    uint8_t data[4096]; unsigned off; size_t size=fixture(data,&off);
    const uint8_t volumes[][3]={{0x00,1,0xf0},{0x1f,0,0x10},{0xa0,1,0x90},
        {0x8f,15,0x80},{0x0f,15,0},{0xff,0,0xf0},{0xaf,0,0xaf}};
    Atari8MptChannel voice={0}; voice.instrument_selected=true;
    for (unsigned i=0;i<sizeof volumes/sizeof volumes[0];++i) {
        data[off]=volumes[i][0]; voice.attenuation=volumes[i][1];
        Atari8Mpt m; Atari8MptEnvelope s; Atari8MptEnvelopeFrame f;
        CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
        CHECK(f.volume==volumes[i][2]);
    }
    voice.attenuation=0;
    for (unsigned slot=0;slot<8;++slot) for (unsigned action=1;action<8;++action) {
        data[off]=0xaf; data[off+1]=(uint8_t)((slot<<5)|0x18|action);
        data[off+40+slot]=(uint8_t)(slot*31+action);
        Atari8Mpt m; Atari8MptEnvelope s; Atari8MptEnvelopeFrame f;
        CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
        CHECK(f.action==action && f.parameter==(uint8_t)(slot*31+action) && !f.audctl && f.volume==0xaf);
    }
}
static void bounds(void)
{
    uint8_t data[4096]; unsigned off; (void)fixture(data,&off);
    /* A short last instrument: unused parameter bytes need not be present. */
    memset(data+0x46,0,128); mpt_put16(data+8,0);
    size_t size=off+43; mpt_put16(data+4,0x4000+(unsigned)size-7);
    data[off+1]=0xe1;
    Atari8Mpt m; Atari8MptEnvelope s; Atari8MptEnvelopeFrame f;
    Atari8MptChannel voice={0}; voice.instrument_selected=true;
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
    Atari8MptEnvelope before=s; memset(&f,0xa5,sizeof f); Atari8MptEnvelopeFrame saved=f;
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&s,&before,sizeof s) && !memcmp(&f,&saved,sizeof f));
    data[off+1]=0; /* Reparse after changing the borrowed image. */
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_tick(&s,&voice,ATARI8_MPT_EVENT_NOTE,false,&f)==ATARI8_MPT_OK);
    size=off+35; mpt_put16(data+4,0x4000+(unsigned)size-7);
    CHECK(atari8_mpt_parse(data,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_open(&s,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_envelope_tick(&s,&voice,0,false,&f)==ATARI8_MPT_BAD_FORMAT);
}
int main(void)
{
    fade_and_selection(); byte_volume_and_actions(); bounds();
    puts("PASS: MPT envelope volume, retrigger, cached fade, actions and bounded access"); return 0;
}
