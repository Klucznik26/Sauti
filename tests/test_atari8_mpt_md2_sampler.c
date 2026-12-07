#include "../src/decoders/retro/atari8/atari8_mpt_md2_sampler.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
int main(void)
{
    uint8_t music[4096],bytes[8224],volume[16]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Sampler s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_sampler_open(&s,&module,&bank)==ATARI8_MPT_OK);
    for (unsigned j=0;j<16;++j) volume[j]=(uint8_t)(0x10u|j);
    Atari8MptMd2SamplerFrame f,guard; memset(&guard,0xa5,sizeof guard); f=guard;
    Atari8MptMd2Sampler saved=s;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_melody_trigger(&s.melody,1,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_drum_trigger(&s.drum,0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_OK && f.write_count==4);
    const uint16_t addresses[]={0xd207,0xd205,0xd207,0xd205};
    const uint8_t values[]={0x10,0x1d,0x10,0x14};
    for (unsigned j=0;j<4;++j) CHECK(f.writes[j].address==addresses[j] && f.writes[j].value==values[j]);
    CHECK(s.melody.address==0x9101 && s.melody.fraction==0 && s.drum.address==0x9001);
    s.drum.address=0x90ff; s.drum.pages=1; s.drum.enabled=true;
    s.melody.address=0x92ff; s.melody.fraction=0; s.melody.step=256;
    saved=s; f=guard;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    const uint8_t external[]={0,0xbc};
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,external,&f)==ATARI8_MPT_OK && f.write_count==3);
    CHECK(f.writes[0].address==0xd207 && f.writes[0].value==0x1d);
    CHECK(f.writes[1].address==0xd205 && f.writes[1].value==0x93 && f.melody[0].stopped);
    CHECK(f.writes[2].address==0xd205 && f.writes[2].value==0x1b && f.melody[1].external);
    CHECK(f.drum.ended && !s.drum.enabled && s.drum.address==0x9100 && !s.melody.step);
    CHECK(atari8_mpt_md2_melody_trigger(&s.melody,31,65535)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_drum_trigger(&s.drum,31)==ATARI8_MPT_OK);
    const uint8_t empty[]={0xab,0xcd};
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,empty,&f)==ATARI8_MPT_OK && f.write_count==2);
    CHECK(f.writes[0].address==0xd205 && f.writes[0].value==0x1a && f.writes[1].address==0xd205 && f.writes[1].value==0x1c);
    s.drum.bank=NULL; saved=s; f=guard;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,empty,&f)==ATARI8_MPT_BAD_FORMAT && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    puts("PASS: MD2 combined byte pair: ordered DAC writes, both voices/end/empty, second-step failure rolls back both voices and output");
    return 0;
}
