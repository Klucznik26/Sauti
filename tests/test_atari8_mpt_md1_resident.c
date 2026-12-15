#include "../src/decoders/retro/atari8/atari8_mpt_md1_resident.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    uint8_t music[4096],bytes[8224],cold[ATARI8_MPT_MD1_RESIDENT_SIZE];Atari8Mpt module;Atari8MptBank bank;
    size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    for(unsigned d15=0;d15<2;++d15){
        CHECK(atari8_mpt_bank_parse(bytes,bs,d15?ATARI8_MPT_D15:ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        Atari8MptMd1Player player;Atari8MptMd1Resident r;
        CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
        mpt_md1_fixture_resident(cold,0x503);
        CHECK(atari8_mpt_md1_resident_open(&r,cold,sizeof cold,0x503,&player)==ATARI8_MPT_OK);
        const uint8_t nops[]={0xea,0xea,0xea},wsync[]={0x8d,0x0a,0xd4};
        CHECK(!memcmp(r.bytes+0x799,d15?nops:wsync,3)&&!memcmp(r.bytes+0x7a6,d15?nops:wsync,3));
        CHECK(r.bytes[0x232]==d15&&r.bytes[0x91b]==1&&!r.bytes[0x919]);
        Atari8MptMd1Exec e;CHECK(atari8_mpt_md1_exec_open(&e,&bank,0xbcd,0,false)==ATARI8_MPT_OK);
        uint8_t value=0x5a;
        CHECK(atari8_mpt_md1_resident_read(&r,&e,0x600,&value)&&value==cold[0x100]);cold[0x100]^=1;
        CHECK(atari8_mpt_md1_resident_read(&r,&e,0x600,&value)&&value!=cold[0x100]);
        e.active=2;e.write_offset=6;e.mode=0;
        CHECK(atari8_mpt_md1_resident_read(&r,&e,0xe1a,&value)&&value==2);
        CHECK(atari8_mpt_md1_resident_read(&r,&e,0xe18,&value)&&value==6);
        CHECK(atari8_mpt_md1_resident_read(&r,&e,0xe1b,&value)&&value==0);
        value=0x5a;CHECK(!atari8_mpt_md1_resident_read(&r,&e,0xe20,&value)&&value==0x5a);
        e.init_address++;CHECK(!atari8_mpt_md1_resident_read(&r,&e,0x600,&value)&&value==0x5a);
        Atari8MptMd1Resident before=r;
        CHECK(atari8_mpt_md1_resident_open(&r,cold,sizeof cold-1u,0x503,&player)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&r,&before,sizeof r));
        cold[0]^=1;CHECK(atari8_mpt_md1_resident_open(&r,cold,sizeof cold,0x503,&player)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&r,&before,sizeof r));
        CHECK(atari8_mpt_md1_resident_open(&r,r.bytes,sizeof r.bytes,0x503,&player)==ATARI8_MPT_OK&&!memcmp(&r,&before,sizeof r));
        Atari8MptMd1PlayerFrame frame={0};frame.live_instruments=16;
        CHECK(atari8_mpt_md1_resident_play(&r,&player,&player,&frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&r,&before,sizeof r));
        frame.live_instruments=0;frame.music.control.stopped=true;
        CHECK(atari8_mpt_md1_resident_play(&r,&player,&player,&frame)==ATARI8_MPT_OK&&!r.bytes[0x22e]);
        for(unsigned i=0x8bd;i<sizeof r.bytes;++i)CHECK(!r.bytes[i]);
    }
    puts("PASS: native MD1 resident: D8/D15 INIT patches, copied/in-place images, live sampler fields, STOP and atomic rejection");return 0;
}
