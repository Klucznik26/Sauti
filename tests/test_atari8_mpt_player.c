#include "../src/decoders/retro/atari8/atari8_mpt_player.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static int16_t pcm[100000][2],other[100000][2];
static size_t render(Atari8MptPlayer *s,int16_t (*out)[2],size_t chunk,Atari8MptResult expected)
{
    size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+chunk<=100000);r=atari8_mpt_player_read(s,out+total,chunk,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==expected&&s->position==total);return total;
}
static void memory_collisions(void)
{
    uint8_t bytes[4096],storage[48]={0};const uint8_t note[]={0x40,6};
    const uint8_t *patterns[]={note,note,note,note};const size_t sizes[]={2,2,2,2};
    const uint8_t tracks[4][8]={{0,0,254,0},{1,0,254,0},{2,0,254,0},{3,0,254,0}};
    size_t size=mpt_sequence_fixture(bytes,patterns,sizes,tracks,1,2);
    Atari8Mpt original,module;CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&original)==ATARI8_MPT_OK);
    mpt_put16(bytes+8,original.instruments[0].address);
    const unsigned addresses[]={0x200,0x500,0xe00,0x9000};
    for(unsigned i=0;i<4;++i){
        mpt_put16(bytes+6,addresses[i]);
        Atari8MptInstrumentMemory memory={storage,sizeof storage,(uint16_t)addresses[i]};
        CHECK(atari8_mpt_parse_instruments(bytes,size,ATARI8_MPT_MPT,&memory,&module)==ATARI8_MPT_OK);
        Atari8MptPlayerConfig config={0};config.module=&module;config.rate=8000;config.call_limit=10;
        config.init_address=0xbcd;config.play_address=0x503;
        Atari8MptPlayer out,before;memset(&out,0xa5,sizeof out);before=out;
        Atari8MptResult expected=i==1||i==2?ATARI8_MPT_UNSUPPORTED:ATARI8_MPT_OK;
        CHECK(atari8_mpt_player_open(&out,&config)==expected);
        if(expected!=ATARI8_MPT_OK)CHECK(!memcmp(&out,&before,sizeof out));
        if(i==3){
            config.bass=(Atari8MptBassTable){storage,storage,48};
            config.bass_low_address=0x9000;config.bass_high_address=0xa000;
            out=before;CHECK(atari8_mpt_player_open(&out,&config)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&out,&before,sizeof out));
            config.bass_low_address=0xa000;config.bass_high_address=0x9000;
            CHECK(atari8_mpt_player_open(&out,&config)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&out,&before,sizeof out));
            config.bass_high_address=0xfff0;
            CHECK(atari8_mpt_player_open(&out,&config)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&out,&before,sizeof out));
            config.bass.count=0;
        }
        config.play_address=0xff03;config.init_address=(uint16_t)(config.play_address+0x6ca);
        out=before;CHECK(atari8_mpt_player_open(&out,&config)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&out,&before,sizeof out));
    }
    puts("PASS: MPT external instrument view rejects resident/writable driver overlap and wrapping layout atomically; disjoint views remain valid");
}
int main(void)
{
    memory_collisions();
    uint8_t bytes[4096],tracks[4][8];const uint8_t pattern[]={0x40,10};
    const uint8_t *patterns[4]={pattern,pattern,pattern,pattern};const size_t sizes[4]={2,2,2,2};
    unsigned configs=0;uint64_t frames=0;
    const uint32_t rates[]={8000,44100,192000};
    for(unsigned finite=0;finite<2;++finite){
        for(unsigned ch=0;ch<4;++ch)for(unsigned i=0;i<8;i+=2){
            tracks[ch][i]=(uint8_t)(!finite&&i==6?254:ch);tracks[ch][i+1]=0;
        }
        size_t size=mpt_sequence_fixture(bytes,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
        Atari8Mpt module;CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
        uint8_t *p=bytes+(module.instruments[0].data-bytes);
        for(unsigned i=0;i<32;i+=2){p[i]=0xaf;p[i+1]=7;}p[40]=255;
        for(unsigned variant=0;variant<2;++variant)for(unsigned ntsc=0;ntsc<2;++ntsc)
        for(unsigned rate=0;rate<3;++rate)for(unsigned refresh=0;refresh<2;++refresh)
        for(unsigned fast=0;fast<2;++fast){
            module.variant=(Atari8MptVariant)variant;module.call_scanlines=variant?156:312;
            Atari8MptPlayerConfig config={0};config.module=&module;config.call_limit=100;
            config.rate=rates[rate];config.start_position=1;config.init_address=0xbcd;config.play_address=0x503;
            config.bass_low_address=0x9c6;config.bass_high_address=0xa05;
            config.end_policy=finite?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
            config.ntsc=ntsc!=0;config.refresh=refresh!=0;config.dc_block=true;config.nonlinear=true;
            config.scanlines=fast?1:0;
            Atari8MptPlayer a,b;
            CHECK(atari8_mpt_player_open(&a,&config)==ATARI8_MPT_OK);b=a;
            CHECK(a.position==0&&a.audio.position>0&&a.audio.cycle==a.next_entry);
            size_t n=render(&a,pcm,1,ATARI8_MPT_EOF),m=render(&b,other,257,ATARI8_MPT_EOF);
            CHECK(n&&n==m&&!memcmp(pcm,other,n*sizeof pcm[0]));
            uint64_t measured=UINT64_MAX;
            CHECK(atari8_mpt_player_length(&config,100,&measured)==ATARI8_MPT_OK&&measured==n);
            CHECK(a.eof&&b.eof&&a.engine.sequence.end_reason==
                (finite?ATARI8_MPT_ENDED_TRACK0:ATARI8_MPT_ENDED_STOP));
            CHECK(!memcmp(&a.audio.core,&b.audio.core,sizeof a.audio.core));
            CHECK(!memcmp(&a.audio.pcm,&b.audio.pcm,sizeof a.audio.pcm));
            CHECK((a.missed_intervals>0)==(fast!=0));
            Atari8MptPlayer saved=a;size_t produced=999;
            CHECK(atari8_mpt_player_read(&a,NULL,0,&produced)==ATARI8_MPT_OK&&!produced&&!memcmp(&a,&saved,sizeof a));
            CHECK(atari8_mpt_player_read(&a,other,1,&produced)==ATARI8_MPT_EOF&&!produced);
            CHECK(atari8_mpt_player_seek(&a,n+1)==ATARI8_MPT_OUT_OF_RANGE&&!memcmp(&a,&saved,sizeof a));
            const size_t positions[]={0,1,n/2,n-1,n};
            for(unsigned k=0;k<5;++k){
                size_t pos=positions[k];CHECK(atari8_mpt_player_seek(&a,pos)==ATARI8_MPT_OK&&a.position==pos);
                Atari8MptResult r=atari8_mpt_player_read(&a,other,n-pos+1,&produced);
                CHECK(r==ATARI8_MPT_EOF&&produced==n-pos&&!memcmp(other,pcm+pos,produced*sizeof pcm[0]));
            }
            CHECK(atari8_mpt_player_reset(&a)==ATARI8_MPT_OK&&a.position==0);
            CHECK(render(&a,other,113,ATARI8_MPT_EOF)==n&&!memcmp(other,pcm,n*sizeof pcm[0]));
            config.call_limit=1;CHECK(atari8_mpt_player_open(&a,&config)==ATARI8_MPT_OK);
            measured=12345;
            CHECK(atari8_mpt_player_length(&config,100,&measured)==ATARI8_MPT_LIMIT&&measured==12345);
            CHECK(atari8_mpt_player_length(&config,0,&measured)==ATARI8_MPT_BAD_FORMAT&&measured==12345);
            m=render(&a,other,257,ATARI8_MPT_LIMIT);CHECK(m>0&&a.engine.sequence.calls==1);
            saved=a;CHECK(atari8_mpt_player_read(&a,other,1,&produced)==ATARI8_MPT_LIMIT&&!produced&&!memcmp(&a,&saved,sizeof a));
            CHECK(atari8_mpt_player_seek(&a,m+1)==ATARI8_MPT_LIMIT&&!memcmp(&a,&saved,sizeof a));
            CHECK(atari8_mpt_player_seek(&a,0)==ATARI8_MPT_OK&&a.status==ATARI8_MPT_OK);
            saved=a;
            CHECK(atari8_mpt_player_read(&a,NULL,1,&produced)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&a,&saved,sizeof a));
            config.init_address++;CHECK(atari8_mpt_player_open(&a,&config)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&a,&saved,sizeof a));
            config.init_address--;module.variant=ATARI8_MPT_MD2;
            CHECK(atari8_mpt_player_open(&a,&config)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&a,&saved,sizeof a));
            module.variant=(Atari8MptVariant)variant;
            if(fast){
                CHECK(atari8_mpt_player_reset(&a)==ATARI8_MPT_OK);
                a.missed_intervals=UINT64_MAX;saved=a;
                CHECK(atari8_mpt_player_read(&a,other,1,&produced)==ATARI8_MPT_LIMIT&&!produced);
                saved.status=ATARI8_MPT_LIMIT;CHECK(!memcmp(&a,&saved,sizeof a));
                CHECK(atari8_mpt_player_reset(&a)==ATARI8_MPT_OK);
                a.next_entry=a.audio.cycle=a.audio.end_cycle=UINT64_MAX-8u;saved=a;
                CHECK(atari8_mpt_player_read(&a,other,1,&produced)==ATARI8_MPT_LIMIT&&!produced);
                saved.status=ATARI8_MPT_LIMIT;CHECK(!memcmp(&a,&saved,sizeof a));
            }
            ++configs;frames+=n;
        }
    }
    printf("PASS: native whole-song MPT/MPD: %u configurations, %llu frames; INIT/grid/overrun, STOP/finite EOF, start position, chunking, exact seek/reset and sticky errors\n",configs,(unsigned long long)frames);
    return 0;
}
