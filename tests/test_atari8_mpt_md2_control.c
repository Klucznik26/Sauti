#include "../src/decoders/retro/atari8/atari8_mpt_md2_control.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
int main(void)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256],dac[256];
    size_t size=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Control s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for (unsigned j=0;j<256;++j) { lo[j]=(uint8_t)(j*17u+3u); hi[j]=(uint8_t)(j>>6); dac[j]=(uint8_t)(0x10u|(((j&15u)*(j>>4)+7u)&15u)); }
    Atari8MptMd2Tables tables={lo,hi,dac,256,256},broken=tables;
    CHECK(atari8_mpt_md2_control_open(&s,&module,&bank,0,128)==ATARI8_MPT_OK);
    Atari8MptMd2ControlFrame f,guard; memset(&guard,0xa5,sizeof guard); f=guard;
    Atari8MptMd2Control saved=s;
    CHECK(atari8_mpt_md2_control_step(&s,NULL,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK && f.music.pattern_started && s.volume_level==0 && !memcmp(s.volume,dac,16));
    saved=s; f=guard; broken.pitch_count=5;
    CHECK(atari8_mpt_md2_control_step(&s,&broken,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK && f.melody_triggered && f.drum_triggered && f.volume_updated && f.volume_level==3);
    CHECK(s.sampler.melody.step==lo[5] && s.sampler.melody.address==0x9000 && s.sampler.drum.address==0x9100 && s.sampler.drum.pages==2);
    Atari8MptMd2SamplerFrame pair;
    CHECK(atari8_mpt_md2_control_pair(&s,NULL,&pair)==ATARI8_MPT_OK && pair.write_count==4);
    Atari8MptMd2Sampler held=s.sampler; broken=tables; broken.pitch_low=broken.pitch_high=NULL;
    CHECK(atari8_mpt_md2_control_step(&s,&broken,&f)==ATARI8_MPT_OK && !f.melody_triggered && !f.drum_triggered && f.volume_level==15 && !memcmp(&s.sampler,&held,sizeof held));
    CHECK(atari8_mpt_md2_control_step(&s,&broken,&f)==ATARI8_MPT_OK && !f.melody_triggered && f.drum_triggered && f.volume_level==0 && s.sampler.drum.address==0x9000);
    CHECK(atari8_mpt_md2_control_pair(&s,NULL,&pair)==ATARI8_MPT_OK);
    uint8_t pages=s.sampler.drum.pages,low=(uint8_t)s.sampler.drum.address;
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK && f.melody_triggered && f.drum_triggered && !s.sampler.melody.step && s.sampler.melody.address==0 && !s.sampler.drum.enabled && s.sampler.drum.address==low && s.sampler.drum.pages==pages);
    saved=s; Atari8MptMd2SamplerFrame pair_guard; memset(&pair_guard,0xa5,sizeof pair_guard); pair=pair_guard;
    CHECK(atari8_mpt_md2_control_pair(&s,NULL,&pair)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&pair,&pair_guard,sizeof pair));
    const uint8_t external[]={0xab,0xcd};
    CHECK(atari8_mpt_md2_control_pair(&s,external,&pair)==ATARI8_MPT_OK && pair.write_count==2);
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK && f.melody_triggered && f.drum_triggered);
    saved=s; broken=tables; broken.dac_size=255; f=guard;
    CHECK(atari8_mpt_md2_control_step(&s,&broken,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK && f.volume_updated && !f.melody_triggered && !f.drum_triggered);
    held=s.sampler; uint8_t volume[16]; memcpy(volume,s.volume,16);
    CHECK(atari8_mpt_md2_control_step(&s,NULL,&f)==ATARI8_MPT_OK && f.music.stopped && !memcmp(&held,&s.sampler,sizeof held) && !memcmp(volume,s.volume,16));
    f=guard;
    CHECK(atari8_mpt_md2_control_step(&s,NULL,&f)==ATARI8_MPT_EOF && !memcmp(&f,&guard,sizeof f));
    Atari8Mpt finite=module; finite.track_length[0]=2;
    CHECK(atari8_mpt_md2_control_open(&s,&finite,&bank,0,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&s.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned j=0;j<7;++j) CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_OK);
    held=s.sampler; f=guard;
    CHECK(atari8_mpt_md2_control_step(&s,&tables,&f)==ATARI8_MPT_EOF && s.sequence.calls==7 && s.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0 && !memcmp(&held,&s.sampler,sizeof held) && !memcmp(&f,&guard,sizeof f));
    puts("PASS: MD2 note controller: transposed melody, pitch-independent drum, volume-only/FE/instrument-only rows, empty slots, STOP/finite EOF and whole-call retries");
    return 0;
}
