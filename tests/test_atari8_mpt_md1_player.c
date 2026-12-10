#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void row(Atari8MptMd1Player *s,Atari8MptMd1PlayerFrame *f,unsigned expected)
{
    do { CHECK(atari8_mpt_md1_player_step(s,NULL,NULL,f)==ATARI8_MPT_OK && !f->music.control.stopped); }
    while (!f->music.control.row_decoded);
    CHECK(f->music.control.row==expected);
}
static void ownership(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_control_music(music,false);
    Atari8Mpt m; Atari8MptBank bank; Atari8MptMd1Player s; Atari8MptMd1PlayerFrame f;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&m)==ATARI8_MPT_OK);
    size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_player_open(&s,&m,&bank,0,100)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_player_step(&s,NULL,NULL,&f)==ATARI8_MPT_OK);
    CHECK(f.music.control.pattern_started && f.suppressed_audc==1 && f.music.write_count==9);
    row(&s,&f,0); CHECK(f.triggered==15 && !f.live_instruments && s.sampler.channel==0 && s.sampler.sample==0);
    Atari8MptMd1Frame sample;
    CHECK(atari8_mpt_md1_player_next_sample(&s,&sample)==ATARI8_MPT_OK && s.sampler.low);
    row(&s,&f,1); CHECK(f.live_instruments==3 && !f.triggered && !f.cancelled && f.suppressed_audc==1);
    CHECK(s.sampler.active && s.sampler.low && !s.sampler.position);
    row(&s,&f,2); CHECK(f.cancelled==1 && !f.suppressed_audc && s.sampler.channel==255 && !s.sampler.active);
    CHECK(f.music.write_count==10);
    row(&s,&f,3); CHECK(f.triggered==4 && s.sampler.channel==2 && (f.live_instruments&1));
    row(&s,&f,4); CHECK(f.triggered==1 && s.sampler.channel==0 && !s.sampler.active && f.suppressed_audc==1);
    row(&s,&f,5); CHECK(!f.cancelled && s.sampler.channel==0 && !(f.live_instruments&1));
    row(&s,&f,6); CHECK(f.cancelled==1 && s.sampler.channel==255);
    row(&s,&f,7); CHECK(f.triggered==8 && s.sampler.active && s.sampler.channel==3);
    CHECK(atari8_mpt_md1_player_step(&s,NULL,NULL,&f)==ATARI8_MPT_OK && f.music.control.stopped);
    CHECK(!s.sampler.active && !f.live_instruments && !f.suppressed_audc && f.music.write_count==9);
    for (unsigned i=0;i<9;++i) CHECK(f.music.writes[i].address==0xd208-i && !f.music.writes[i].value);
    Atari8MptMd1Player saved=s; Atari8MptMd1PlayerFrame before=f;
    CHECK(atari8_mpt_md1_player_step(&s,NULL,NULL,&f)==ATARI8_MPT_EOF && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&before,sizeof f));

    CHECK(atari8_mpt_md1_player_open(&s,&m,&bank,0,100)==ATARI8_MPT_OK); row(&s,&f,0);
    while (atari8_mpt_md1_player_next_sample(&s,&sample)==ATARI8_MPT_OK) {}
    CHECK(!s.sampler.active && s.sampler.channel==0);
    row(&s,&f,1); CHECK(f.suppressed_audc==1 && !f.cancelled && !s.sampler.active);
    row(&s,&f,2); CHECK(f.cancelled==1);

    Atari8Mpt finite=m;
    for (unsigned ch=0;ch<4;++ch) finite.track_length[ch]=2;
    CHECK(atari8_mpt_md1_player_open(&s,&finite,&bank,0,100)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&s.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned i=0;i<8;++i) row(&s,&f,i);
    saved=s; before=f;
    CHECK(atari8_mpt_md1_player_step(&s,NULL,NULL,&f)==ATARI8_MPT_EOF && s.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0);
    CHECK(!memcmp(&s.sampler,&saved.sampler,sizeof s.sampler) && !memcmp(&s.instrument,&saved.instrument,sizeof s.instrument));
    CHECK(!memcmp(&f,&before,sizeof f) && s.sampler.active);
    CHECK(atari8_mpt_md1_player_next_sample(&s,&sample)==ATARI8_MPT_OK);
    puts("PASS: MD1 sequence triggers, live pointers, channel ownership, empty/ended samples, stop and finite EOF");
}
static void retry(void)
{
    uint8_t music[4096],bytes[8224]; size_t size=mpt_md1_control_music(music,true);
    Atari8Mpt m; Atari8MptBank bank; Atari8MptMd1Player s; Atari8MptMd1PlayerFrame out;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD1,&m)==ATARI8_MPT_OK);
    size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D15,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_player_open(&s,&m,&bank,0,100)==ATARI8_MPT_OK); row(&s,&out,0);
    Atari8MptMd1Frame sample; CHECK(atari8_mpt_md1_player_next_sample(&s,&sample)==ATARI8_MPT_OK);
    for (;;) {
        Atari8MptMd1Player saved=s; Atari8MptMd1PlayerFrame before=out;
        Atari8MptResult r=atari8_mpt_md1_player_step(&s,NULL,NULL,&out);
        if (r==ATARI8_MPT_OK) continue;
        CHECK(r==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&out,&before,sizeof out)); break;
    }
    CHECK(s.sampler.channel==0 && s.sampler.low && !s.sampler.position);
    const uint8_t random[]={255,85,170,0};
    CHECK(atari8_mpt_md1_player_step(&s,random,NULL,&out)==ATARI8_MPT_OK);
    CHECK(out.music.control.row==1 && out.triggered==8 && s.sampler.channel==3 && !s.sampler.low);
    Atari8MptMd1Player saved=s;
    CHECK(atari8_mpt_md1_player_open(&s,&m,NULL,0,100)==ATARI8_MPT_NEEDS_SAMPLES && !memcmp(&s,&saved,sizeof s));
    puts("PASS: MD1 whole-call rollback preserves partial sample; retry commits pending trigger");
}
static void time_failure(const Atari8MptMd1PlayerFrame *frame)
{
    Atari8MptMd1PlayerFrame saved=*frame;Atari8MptMd1WriteTime out,guard;
    memset(&out,0xa5,sizeof out);guard=out;
    CHECK(atari8_mpt_md1_player_write_time(frame,0x503,0x3000,0x3100,&out)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&out,&guard,sizeof out)&&!memcmp(frame,&saved,sizeof saved));
}
static void write_timing(void)
{
    static const unsigned phases[]={0,0xbf,0xb5,0xa7,0x9d,0xeb};
    static const uint16_t golden[5][10]={
        {0,16,24,32,40,73,89,101,121}, {0,16,24,32,40,64,89,101,121},
        {0,16,24,32,40,64,76,101,121}, {0,16,24,32,40,64,76,92,121},
        {0,16,24,32,40,64,76,92,104,124}};
    unsigned cases=0;
    for(unsigned owner=0;owner<5;++owner)for(unsigned bass=0;bass<2;++bass)for(unsigned p=0;p<6;++p){
        Atari8MptMd1PlayerFrame frame={0};unsigned count=0;
        frame.suppressed_audc=owner<4?(uint8_t)(1u<<owner):0;
        frame.music.registers.envelopes[1].audctl=bass?0x10:0;frame.music.bass_pitch=255;
        frame.music.writes[count++]=(Atari8MptWrite){0xd20f,3};
        for(unsigned ch=0;ch<4;++ch)frame.music.writes[count++]=(Atari8MptWrite){(uint16_t)(0xd200+2u*ch),0};
        for(unsigned ch=0;ch<4;++ch)if(ch!=owner)frame.music.writes[count++]=(Atari8MptWrite){(uint16_t)(0xd201+2u*ch),0};
        frame.music.writes[count++]=(Atari8MptWrite){0xd208,0};frame.music.write_count=count;
        Atari8MptMd1PlayerFrame saved=frame;Atari8MptMd1WriteTime time;
        CHECK(atari8_mpt_md1_player_write_time(&frame,(uint16_t)(0x503+phases[p]),0x30ff,0x3101,&time)==ATARI8_MPT_OK);
        unsigned first_delta=bass?21u:(p==5?1u:0u);
        bool owner_cross=owner<4&&p==owner+1u;
        for(unsigned j=0;j<count;++j){
            unsigned expected=golden[owner][j]+(j?first_delta:0);
            uint16_t a=frame.music.writes[j].address;
            if(owner_cross&&(a==0xd208||(a>=0xd201&&a<=0xd207&&(a&1u)&&(a-0xd201)/2u>owner)))++expected;
            CHECK(time.offsets[j]==expected);
        }
        CHECK(!time.stop_first_cycle&&time.return_offset==golden[owner][count-1]+first_delta+owner_cross+6u);
        CHECK(!memcmp(&frame,&saved,sizeof frame));++cases;
        frame.music.writes[0].address=0xd200;time_failure(&frame);frame=saved;
        ++frame.music.write_count;time_failure(&frame);frame=saved;
        frame.suppressed_audc=3;time_failure(&frame);
    }
    const unsigned stop_phases[]={0,0xc1,0xc9};
    for(unsigned p=0;p<3;++p){
        Atari8MptMd1PlayerFrame frame={0};frame.music.control.stopped=true;frame.music.write_count=9;
        for(unsigned i=0;i<9;++i)frame.music.writes[i]=(Atari8MptWrite){(uint16_t)(0xd208-i),0};
        Atari8MptMd1WriteTime time;CHECK(atari8_mpt_md1_player_write_time(&frame,(uint16_t)(0x503+stop_phases[p]),0,0,&time)==ATARI8_MPT_OK);
        unsigned spacing=p==1?11u:10u;
        CHECK(time.stop_first_cycle==(p==2?1102u:1004u)&&time.return_offset==8u*spacing+10u);
        for(unsigned i=0;i<9;++i)CHECK(time.offsets[i]==i*spacing);
        frame.music.writes[8].value=1;time_failure(&frame);
    }
    puts("PASS: MD1 write timing: all owners/free owner, bass page penalties, golden branch-relocation edges, STOP clear/RTS and atomic malformed-frame refusal");
    CHECK(cases==60);
}

int main(void) { ownership(); retry(); write_timing(); return 0; }
