/* Headless SKCTL clock select 010, without two-tone or an external SIO
 * device. Optional C012294 checks every cycle; --golden runs reference
 * only, never using native state as reference input. No analog PCM claim. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_serial_clock_goldens.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef POKEY_SERIAL_SELECT_REFERENCE
#include "c012294.h"
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x); exit(1); } } while (0)
typedef struct {
    Atari8Pokey native;
    bool golden;
#ifdef POKEY_SERIAL_SELECT_REFERENCE
    ad_pokey reference;
#endif
} Run;

static void write_reg(Run *r,unsigned reg,unsigned value)
{
    if (!r->golden) CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef POKEY_SERIAL_SELECT_REFERENCE
    ad_pokey_write(&r->reference,(uint8_t)reg,(uint8_t)value);
#endif
}
static void advance(Run *r,unsigned clocks)
{
    if (!r->golden) atari8_pokey_step(&r->native,clocks);
#ifdef POKEY_SERIAL_SELECT_REFERENCE
    ad_pokey_advance(&r->reference,clocks);
#endif
}
static uint64_t observe(Run *r,uint64_t hash,unsigned ntsc,unsigned mode,unsigned ctl,unsigned tick)
{
    uint8_t bytes[10]={0};
    if (!r->golden) {
        memcpy(bytes,r->native.output,4);
        memcpy(bytes+4,r->native.filter_latch,2);
        CHECK(atari8_pokey_read(&r->native,14,bytes+6)); bytes[6]&=7u;
        bytes[7]=atari8_pokey_irq(&r->native);
        CHECK(atari8_pokey_read(&r->native,10,bytes+8));
        bytes[9]=atari8_pokey_level(&r->native);
    }
#ifdef POKEY_SERIAL_SELECT_REFERENCE
    uint8_t expected[10];
    memcpy(expected,r->reference.out,4);
    memcpy(expected+4,r->reference.highpass_latch,2);
    expected[6]=ad_pokey_read(&r->reference,14)&7u;
    expected[7]=ad_pokey_irq_asserted(&r->reference);
    expected[8]=ad_pokey_read(&r->reference,10);
    /* A disabled high-pass path has its own latch value; do not mask
     * that latch by AUDCTL a second time when calculating the XOR. */
    expected[9]=(uint8_t)(15u*((r->reference.out[0]^r->reference.highpass_latch[0])+
        (r->reference.out[1]^r->reference.highpass_latch[1])+r->reference.out[2]+r->reference.out[3]));
    if (r->golden) memcpy(bytes,expected,sizeof bytes);
    else if (memcmp(bytes,expected,sizeof bytes)) {
        fprintf(stderr,"FAIL serial select ntsc=%u mode=%02x ctl=%02x tick=%u\n",ntsc,mode,ctl,tick);
        exit(1);
    }
#else
    (void)ntsc; (void)mode; (void)ctl; (void)tick;
#endif
    for (unsigned i=0;i<sizeof bytes;++i) hash=(hash^bytes[i])*UINT64_C(1099511628211);
    return hash;
}

int main(int argc,char **argv)
{
    bool golden=argc==2&&!strcmp(argv[1],"--golden");
    if (argc!=1&&!golden) return 2;
#ifndef POKEY_SERIAL_SELECT_REFERENCE
    if (golden) return 2;
#endif
    unsigned cases=0,index=0;uint64_t observations=0;
    for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned mode=0;mode<9;++mode) {
        uint64_t hash=UINT64_C(14695981039346656037);
        for (unsigned ctl=0;ctl<256;++ctl) {
            Run r={0}; r.golden=golden;
            if (!golden) {
                atari8_pokey_reset(&r.native,ntsc!=0);
                r.native.experimental_stimer=true;
            }
#ifdef POKEY_SERIAL_SELECT_REFERENCE
            ad_pokey_init(&r.reference,ntsc?1789773u:1773447u,48000);
#endif
            write_reg(&r,15,0); advance(&r,64);
            for (unsigned ch=0;ch<4;++ch) {
                write_reg(&r,2*ch,ch*7); write_reg(&r,2*ch+1,0xaf);
            }
            write_reg(&r,8,ctl); write_reg(&r,15,3);
            write_reg(&r,14,7); write_reg(&r,9,0);
            unsigned target=mode==8?3u:0x20u+mode;
            for (unsigned tick=0;tick<1024;++tick) {
                if (tick==128) write_reg(&r,15,target);
                if (tick==400) write_reg(&r,13,0x55);
                if (tick==512) write_reg(&r,15,0x13);
                if (tick==700) write_reg(&r,13,0xa5);
                if (tick==768) write_reg(&r,15,3);
                advance(&r,1);
                hash=observe(&r,hash,ntsc,target,ctl,tick); ++observations;
            }
            ++cases;
        }
        if (golden) printf("UINT64_C(0x%016" PRIx64 "),\n",hash);
        else CHECK(hash==serial_clock_goldens[index]);
        ++index;
    }
    CHECK(index==18u&&cases==4608u&&observations==UINT64_C(4718592));
    if (!golden) puts("PASS: headless serial clock select: 4608 PAL/NTSC profiles, 4718592 clocks; raw4/filter2/level/RANDOM/timer IRQST/pad, Init and async transitions, SEROUT audio independence");
    return 0;
}
