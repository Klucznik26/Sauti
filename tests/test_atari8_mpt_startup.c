#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_player.h"
#include "mpt_startup_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_resident.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    uint8_t music[4096],bytes[8224],dac[256],low[256]={0},high[256]={0};
    size_t size=mpt_startup_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    for(unsigned i=0;i<256;++i)dac[i]=(uint8_t)(i^0xa5u);
    Atari8MptMd2Tables tables={low,high,dac,256,256};
    Atari8MptBassTable bass={low,high,256};const uint8_t random[4]={1,2,3,4};
    const unsigned prefixes[]={0,1,3,5,7};unsigned cases=0;
    for(unsigned variant=ATARI8_MPT_MD1;variant<=ATARI8_MPT_MD2;++variant)
    for(unsigned p=0;p<sizeof prefixes/sizeof prefixes[0];++p){
        Atari8Mpt module;Atari8MptBank bank;Atari8MptEngine source;
        Atari8MptControlClock clock={0};
        CHECK(atari8_mpt_parse(music,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_engine_open_mode0(&source,&module,0,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_sequence_set_end_policy(&source.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];mpt_md1_fixture_resident(cold,0x503);
        cold[0x8a1]=0x45;cold[0x8a2]=0x0a;
        Atari8MptResident resident;
        CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&source.sequence)==ATARI8_MPT_OK);
        CHECK(!resident.bytes[0x91b]&&!resident.bytes[0x919]&&resident.bytes[0x6e3]==0x40&&resident.bytes[0x6e4]==0x0c);
        CHECK(!memcmp(resident.bytes+0x799,cold+0x799,3));
        for(unsigned n=0;n<prefixes[p];++n){
            Atari8MptSequence seq=source.sequence;Atari8MptControlTime time;Atari8MptEngineFrame frame;
            CHECK(atari8_mpt_mode0_control_clock_step(&seq,&clock,0x503,&time)==ATARI8_MPT_OK);
            Atari8MptEngine entry=source;
            CHECK(atari8_mpt_engine_step(&source,random,&bass,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_resident_mode0_play(&resident,&entry,&source,&frame,&clock)==ATARI8_MPT_OK);
            CHECK(!memcmp(&source.sequence,&seq,sizeof seq));
        }
        CHECK(clock.sample_owner==(prefixes[p]>=3?255:0));
        CHECK(clock.volume_level==(prefixes[p]==3?7:prefixes[p]>=5?15:0));
        Atari8MptEngine saved=source;Atari8MptControlClock bad=clock;bad.volume_level=16;
        if(variant==ATARI8_MPT_MD1){
            Atari8MptMd1Player out,guard;memset(&out,0xa5,sizeof out);guard=out;
            CHECK(atari8_mpt_md1_player_from_mode0(&out,&source,&bad,&bank)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&out,&guard,sizeof out));
            CHECK(atari8_mpt_md1_player_from_mode0(&out,&source,&clock,&bank)==ATARI8_MPT_OK);
            CHECK(!memcmp(&out.sequence,&source.sequence,sizeof out.sequence));
            CHECK(!memcmp(&out.instrument,&source.instrument,sizeof out.instrument));
            CHECK(!out.sampler.active&&out.sampler.channel==clock.sample_owner);
            for(unsigned ch=0;ch<4;++ch)CHECK(out.instrument_live[ch]==(prefixes[p]>=3));
        }else{
            Atari8MptMd2Player out,guard;memset(&out,0xa5,sizeof out);guard=out;
            Atari8MptWrite write={0x1234,0x55};
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&clock,&bank,0xd0f,NULL,&write)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&out,&guard,sizeof out)&&write.address==0x1234&&write.value==0x55);
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&bad,&bank,0xd0f,&tables,&write)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&out,&guard,sizeof out));
            CHECK(atari8_mpt_md2_player_from_mode0(&out,&source,&clock,&bank,0xd0f,&tables,&write)==ATARI8_MPT_OK);
            CHECK(!memcmp(&out.control.sequence,&source.sequence,sizeof out.control.sequence));
            CHECK(!memcmp(&out.instrument,&source.instrument,sizeof out.instrument));
            CHECK(out.control.volume_level==clock.volume_level&&out.control.volume_ready);
            CHECK(!memcmp(out.control.volume,dac+16u*clock.volume_level,16));
            CHECK(write.address==0xd207&&write.value==0x18&&out.control.sampler.melody.address==0xd0f);
            CHECK(!out.control.sampler.melody.step&&!out.control.sampler.drum.enabled);
            if(prefixes[p]==3){
                Atari8MptMd2PlayerFrame frame;
                CHECK(atari8_mpt_md2_player_step(&out,&tables,random,&bass,&frame)==ATARI8_MPT_OK);
                CHECK((frame.registers.audctl&0x60u)==0x60u);
                for(unsigned ch=2;ch<4;++ch)CHECK(!memcmp(&out.instrument.envelopes[ch],&source.instrument.envelopes[ch],sizeof out.instrument.envelopes[ch]));
                Atari8MptInstrument held=out.instrument;
                Atari8MptSequenceFrame stop={0};stop.stopped=true;Atari8MptInstrumentFrame cleared;
                CHECK(atari8_mpt_instrument_tick_md2(&out.instrument,&stop,NULL,NULL,&cleared)==ATARI8_MPT_OK);
                for(unsigned ch=0;ch<4;++ch)CHECK(!out.instrument.envelopes[ch].volume&&out.instrument.envelopes[ch].audctl==held.envelopes[ch].audctl&&!out.instrument.channels[ch].frequency);
            }
        }
        CHECK(!memcmp(&source,&saved,sizeof source));
        Atari8MptResident guard=resident;
        CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,3,0)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&resident,&guard,sizeof resident));
        for(unsigned x=0;x<256;++x){
            resident=guard;
            CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,variant==ATARI8_MPT_MD1?5:6,(uint8_t)x)==ATARI8_MPT_OK);
            CHECK(resident.bytes[0x232]==x&&resident.bytes[0x236]==0);
            CHECK(resident.bytes[0x91b]==(variant==ATARI8_MPT_MD1?1:2));
            CHECK(resident.bytes[0x919]==(variant==ATARI8_MPT_MD1?clock.sample_owner:2));
            CHECK(resident.bytes[0x8a1]==guard.bytes[0x8a1]&&resident.bytes[0x8a2]==guard.bytes[0x8a2]);
            CHECK(resident.bytes[0x100]==cold[0x100]);
            if(variant==ATARI8_MPT_MD1){
                const uint8_t nop[]={0xea,0xea,0xea},wsync[]={0x8d,0x0a,0xd4};
                CHECK(!memcmp(resident.bytes+0x799,(x&1u)?nop:wsync,3));
                CHECK(!memcmp(resident.bytes+0x7a6,(x&1u)?nop:wsync,3));
            }else CHECK(resident.bytes[0x838]==0xad&&resident.bytes[0x861]==0xad&&!resident.bytes[0x879]&&!resident.bytes[0x87f]);
            Atari8MptResident before=resident;
            CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,5,0)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&resident,&before,sizeof resident));
        }
        if(prefixes[p]){
            CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&source.sequence)==ATARI8_MPT_BAD_FORMAT);
        }
        Atari8MptEngine fresh;
        CHECK(atari8_mpt_engine_open_mode0(&fresh,&module,1,100)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,0x503,&fresh.sequence)==ATARI8_MPT_OK);
        CHECK(resident.bytes[0x232]==1&&resident.bytes[0x916]==2);
        ++cases;
    }
    printf("PASS: mode-0 to MD1/MD2 handoff: %u histories, owner/live pointers, VOLSMP, held AUDCTL, STOP, policy/limit retention, source immutability and atomic errors; mode-0 resident/INIT patches for all 256 X values\n",cases);
    return 0;
}
