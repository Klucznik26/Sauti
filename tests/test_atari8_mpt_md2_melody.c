#include "../src/decoders/retro/atari8/atari8_mpt_md2_melody.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
int main(void)
{
    uint8_t music[4096],bytes[8224],volume[16],external=0xbc;
    size_t size=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Melody s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_melody_open(&s,&module,NULL)==ATARI8_MPT_NEEDS_SAMPLES);
    CHECK(atari8_mpt_md2_melody_open(&s,&module,&bank)==ATARI8_MPT_OK);
    for (unsigned i=0;i<16;++i) volume[i]=(uint8_t)(i*13u+3u);
    Atari8MptMd2MelodyFrame frame,guard; memset(&guard,0xa5,sizeof guard); frame=guard;
    Atari8MptMd2Melody saved=s;
    CHECK(atari8_mpt_md2_melody_next(&s,volume,&external,&frame)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&frame,&guard,sizeof frame));
    const unsigned positions[]={0,255,511},fractions[]={0,127,255}; unsigned long cases=0;
    for (unsigned pitch=0;pitch<=65535;++pitch) for (unsigned p=0;p<3;++p) for (unsigned f=0;f<3;++f) {
        CHECK(atari8_mpt_md2_melody_trigger(&s,17,(uint16_t)pitch)==ATARI8_MPT_OK);
        s.address=(uint16_t)(0x9100u+positions[p]); s.fraction=(uint8_t)fractions[f];
        uint32_t phase=((uint32_t)s.address<<8)+s.fraction+pitch;
        uint16_t address=(uint16_t)(phase>>8); uint8_t fraction=(uint8_t)phase;
        bool stop=(s.address>>8)!=(address>>8) && (address>>8)==0x93;
        CHECK(atari8_mpt_md2_melody_next(&s,volume,&external,&frame)==ATARI8_MPT_OK);
        uint8_t packed=address>=0x9100 && address<0x9300 ? (uint8_t)((address-0x9100u)*37u+29u) : external;
        uint8_t nibble=(uint8_t)((fraction&128 ? packed : packed>>4)&15u);
        CHECK(s.address==address && s.fraction==fraction && s.step==(stop ? 0u : pitch));
        CHECK(frame.sample_address==address && frame.stopped==stop && frame.value==(stop ? 0x93u : volume[nibble]) && frame.level==(frame.value&15u));
        if (stop) {
            saved=s; frame=guard;
            CHECK(atari8_mpt_md2_melody_next(&s,volume,NULL,&frame)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&frame,&guard,sizeof frame));
            CHECK(atari8_mpt_md2_melody_next(&s,volume,&external,&frame)==ATARI8_MPT_OK && frame.external && !frame.stopped && frame.value==volume[(fraction&128 ? external : external>>4)&15u]);
            CHECK(s.address==address && s.fraction==fraction && !s.step);
        }
        ++cases;
    }
    CHECK(atari8_mpt_md2_melody_trigger(&s,0,0x100)==ATARI8_MPT_OK);
    for (unsigned j=0;j<256;++j) CHECK(atari8_mpt_md2_melody_next(&s,volume,NULL,&frame)==ATARI8_MPT_OK && frame.stopped==(j==255));
    CHECK(frame.value==0x91 && s.address==0x9100 && s.step==0);
    CHECK(atari8_mpt_md2_melody_next(&s,volume,NULL,&frame)==ATARI8_MPT_OK && !frame.external && frame.value==volume[29u>>4]);
    CHECK(atari8_mpt_md2_melody_trigger(&s,31,65535)==ATARI8_MPT_OK && s.address==0 && s.step==0);
    saved=s; frame=guard;
    CHECK(atari8_mpt_md2_melody_next(&s,volume,NULL,&frame)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&frame,&guard,sizeof frame));
    CHECK(atari8_mpt_md2_melody_next(&s,volume,&external,&frame)==ATARI8_MPT_OK && frame.external && frame.value==volume[11]);
    saved=s;
    CHECK(atari8_mpt_md2_melody_trigger(&s,32,1)==ATARI8_MPT_OUT_OF_RANGE && !memcmp(&s,&saved,sizeof s));
    /* Timing matrix exercises taken branches across every code page phase,
     * upper/lower nibble paths and indexed DAC lookup page crossings. */
    const uint16_t addresses[]={0x9101,0x91ff,0x92ff};
    const uint8_t phases[]={0,128};
    unsigned timed=0;
    for (unsigned code=0;code<256;code++) for(unsigned a=0;a<3;a++)
        for(unsigned f=0;f<2;f++) for(unsigned vol=240;vol<256;vol++) {
            CHECK(atari8_mpt_md2_melody_trigger(&s,17,0x100)==ATARI8_MPT_OK);
            s.address=addresses[a];s.fraction=phases[f];
            Atari8MptMd2Melody ordinary=s;
            Atari8MptMd2MelodyFrame expected;
            CHECK(atari8_mpt_md2_melody_next(&ordinary,volume,&external,&expected)==ATARI8_MPT_OK);
            uint16_t cycles=0;
            CHECK(atari8_mpt_md2_melody_next_timed(&s,volume,&external,(uint16_t)(0x1000u+code),
                (uint16_t)(0x3000u+vol),&frame,&cycles)==ATARI8_MPT_OK);
            CHECK(!memcmp(&s,&ordinary,sizeof s) && !memcmp(&frame,&expected,sizeof frame));
            CHECK(expected.stopped ? cycles==46u : cycles>=48u && cycles<=69u);
            ++timed;
        }
    saved=s;frame=guard;uint16_t untouched=0xa55a;
    s.triggered=false;saved=s;
    CHECK(atari8_mpt_md2_melody_next_timed(&s,volume,&external,0x10ff,0x30ff,&frame,&untouched)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&frame,&guard,sizeof frame) && untouched==0xa55a);
    CHECK(atari8_mpt_md2_melody_next_timed(&s,volume,&external,0,0,&frame,NULL)==ATARI8_MPT_BAD_FORMAT);
    printf("PASS: MD2 K6 timing matrix: %u relocated/page-lookup cases and atomic failures\n",timed);
    bank.variant=ATARI8_MPT_D15;
    CHECK(atari8_mpt_md2_melody_open(&s,&module,&bank)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s));
    printf("PASS: MD2 melodic core: %lu phase cases, full increment range, end-page DAC, frozen reads, next-sample/empty/external memory, atomic failures\n",cases);
    return 0;
}
