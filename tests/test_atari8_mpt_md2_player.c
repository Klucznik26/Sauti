#include "../src/decoders/retro/atari8/atari8_mpt_md2_player.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void run(bool random_action)
{
    uint8_t music[4096],bytes[8224],lo[256],hi[256],dac[256];
    size_t size=mpt_md2_player_music(music,random_action),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Player s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for (unsigned j=0;j<256;++j) { lo[j]=(uint8_t)(j+1); hi[j]=(uint8_t)(255-j); dac[j]=(uint8_t)(0x10|(j&15)); }
    Atari8MptMd2Tables tables={lo,hi,dac,256,256}; Atari8MptBassTable bass={lo,hi,256};
    const uint8_t random[]={0x37,0x92,0xff,0xff};
    CHECK(atari8_mpt_md2_player_open(&s,&module,&bank,0,128)==ATARI8_MPT_OK);
    Atari8MptInstrument isolated=s.instrument;
    isolated.channels[2].frequency=0x59; isolated.channels[3].frequency=0x7b;
    Atari8MptSequenceFrame sample_only={0}; Atari8MptInstrumentFrame isolated_out;
    for (unsigned ch=2;ch<4;++ch) {
        sample_only.channels[ch].instrument_selected=true;
        sample_only.flags[ch]=ATARI8_MPT_EVENT_NOTE;
    }
    CHECK(atari8_mpt_instrument_tick_md2(&isolated,&sample_only,NULL,NULL,&isolated_out)==ATARI8_MPT_OK);
    CHECK(isolated_out.audf[2]==0x59 && isolated_out.audf[3]==0x7b && !isolated_out.audc[2] && !isolated_out.audc[3]);
    CHECK(!isolated.envelopes[2].offset && !isolated.envelopes[3].offset);
    Atari8MptMd2PlayerFrame f,guard; memset(&guard,0xa5,sizeof guard);
    CHECK(atari8_mpt_md2_player_step(&s,&tables,NULL,NULL,&f)==ATARI8_MPT_OK && f.write_count==8);
    Atari8MptMd2Player saved=s; f=guard;
    /* Both sample triggers and their DAC update have already been staged
     * when the normal instrument needs its missing RANDOM/bass inputs. */
    CHECK(atari8_mpt_md2_player_step(&s,&tables,NULL,NULL,&f)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_player_step(&s,&tables,random,&bass,&f)==ATARI8_MPT_OK);
    CHECK(f.samples.melody_triggered && f.samples.drum_triggered && f.write_count==9);
    CHECK(f.registers.audc[0]==0xaf && f.registers.audc[1]==0xaf && !f.registers.audc[2] && !f.registers.audc[3]);
    if (random_action) CHECK(f.registers.audf[0]==random[0] && f.registers.audf[1]==random[1] && !f.registers.audctl);
    else CHECK(f.registers.audf[0]==lo[5] && f.registers.audf[1]==hi[5] && f.registers.audctl==0x16);
    const uint16_t addresses[]={0xd207,0xd20f,0xd200,0xd202,0xd204,0xd206,0xd201,0xd203,0xd208};
    for (unsigned j=0;j<9;++j) CHECK(f.writes[j].address==addresses[j]);
    CHECK(f.writes[0].value==0x18);
    CHECK(!s.instrument.envelopes[2].offset && !s.instrument.envelopes[3].offset);
    bool empty_seen=false;
    for (unsigned j=0;j<8 && !f.samples.music.stopped;++j) {
        CHECK(atari8_mpt_md2_player_step(&s,&tables,random,&bass,&f)==ATARI8_MPT_OK);
        if (f.samples.drum_triggered && !s.control.sampler.drum.enabled) {
            empty_seen=true; CHECK(f.writes[0].address==0xd207 && f.writes[0].value==0x18);
        }
    }
    CHECK(empty_seen);
    CHECK(f.samples.music.stopped && f.write_count==9);
    for (unsigned j=0;j<9;++j) CHECK(f.writes[j].address==0xd208-j && !f.writes[j].value);
    saved=s; f=guard;
    CHECK(atari8_mpt_md2_player_step(&s,NULL,NULL,NULL,&f)==ATARI8_MPT_EOF);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    Atari8Mpt finite=module; finite.track_length[0]=2;
    CHECK(atari8_mpt_md2_player_open(&s,&finite,&bank,0,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_sequence_set_end_policy(&s.control.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    for (unsigned j=0;j<7;++j) CHECK(atari8_mpt_md2_player_step(&s,&tables,random,&bass,&f)==ATARI8_MPT_OK);
    Atari8MptInstrument held=s.instrument; Atari8MptMd2Sampler samples=s.control.sampler; f=guard;
    CHECK(atari8_mpt_md2_player_step(&s,NULL,NULL,NULL,&f)==ATARI8_MPT_EOF);
    CHECK(!memcmp(&held,&s.instrument,sizeof held) && !memcmp(&samples,&s.control.sampler,sizeof samples) && !memcmp(&f,&guard,sizeof f));
}
static void sampler_entry(void)
{
    uint8_t music[4096],bytes[8224],dac[256];
    size_t size=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Player s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for (unsigned j=0;j<256;++j) dac[j]=(uint8_t)(j^0x5a);
    Atari8MptMd2Tables tables={NULL,NULL,dac,0,256};
    CHECK(atari8_mpt_md2_player_open(&s,&module,&bank,0,128)==ATARI8_MPT_OK);
    Atari8MptMd2Player saved=s; Atari8MptWrite write={0x1234,0xab};
    CHECK(atari8_mpt_md2_player_init_sampler(&s,0x0d0f,NULL,&write)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && write.address==0x1234 && write.value==0xab);
    tables.dac_size=255;
    CHECK(atari8_mpt_md2_player_init_sampler(&s,0x0d0f,&tables,&write)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s));
    tables.dac_size=256;
    CHECK(atari8_mpt_md2_player_init_sampler(&s,0x0d0f,&tables,&write)==ATARI8_MPT_OK);
    CHECK(write.address==0xd207 && write.value==0x18 && s.control.volume_ready && !memcmp(s.control.volume,dac,16));
    CHECK(s.control.sampler.melody.triggered && s.control.sampler.melody.address==0x0d0f && !s.control.sampler.melody.step);
    CHECK(!memcmp(&s.instrument,&saved.instrument,sizeof s.instrument) && !memcmp(&s.control.sequence,&saved.control.sequence,sizeof s.control.sequence));
    Atari8MptMd2SamplerFrame pair,guard; memset(&guard,0xa5,sizeof guard); pair=guard; saved=s;
    CHECK(atari8_mpt_md2_control_pair(&s.control,NULL,&pair)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&pair,&guard,sizeof pair));
    const uint8_t idle[]={0x18,0x18};
    CHECK(atari8_mpt_md2_control_pair(&s.control,idle,&pair)==ATARI8_MPT_OK && pair.write_count==2);
    CHECK(pair.writes[0].value==dac[1] && pair.writes[1].value==dac[1] && pair.melody[0].external && pair.melody[1].external);
    CHECK(s.control.sampler.drum.address==1 && !s.control.sampler.drum.enabled);
    /* Warm entry keeps current volume row and fractional phase/end page;
     * drum page wrap still advances while its stores are disabled. */
    s.control.sampler.melody.fraction=0x80; s.control.sampler.melody.end_page=0xa7;
    s.control.sampler.melody.step=0x1234;
    s.control.sampler.drum.address=0xffff; s.control.sampler.drum.pages=0;
    s.control.sampler.drum.enabled=true;
    s.control.volume_level=7; memcpy(s.control.volume,dac+112,16); saved=s;
    CHECK(atari8_mpt_md2_player_init_sampler(&s,0x0d0f,NULL,&write)==ATARI8_MPT_OK);
    CHECK(s.control.sampler.melody.fraction==0x80 && s.control.sampler.melody.end_page==0xa7 && !s.control.sampler.melody.step);
    CHECK(s.control.sampler.drum.address==0xffff && !s.control.sampler.drum.pages && !s.control.sampler.drum.enabled);
    CHECK(s.control.volume_level==7 && !memcmp(s.control.volume,saved.control.volume,16));
    CHECK(atari8_mpt_md2_control_pair(&s.control,idle,&pair)==ATARI8_MPT_OK && pair.write_count==2);
    CHECK(pair.writes[0].value==dac[120] && pair.writes[1].value==dac[120] && s.control.sampler.drum.address==0 && s.control.sampler.drum.pages==255);
    puts("PASS: MD2 sampler entry: fresh DAC/idle pairs, missing-RAM rollback, warm phase/end/DAC retention and disabled drum wrap");
}
int main(void)
{
    run(true); run(false); sampler_entry();
    puts("PASS: MD2 PLAY combines POKEY 0/1 and both samples, skips sample envelopes, filters/bass, whole-call retry, ordered STOP and finite EOF");
    return 0;
}
