#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

static void test_period(unsigned divider, unsigned freq, bool ntsc)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, ntsc);
    CHECK(p.clock_hz == (ntsc ? 1789773u : 1773447u));
    CHECK(atari8_pokey_write(&p, 8, divider == 114));
    CHECK(atari8_pokey_write(&p, 0, (uint8_t)freq));
    CHECK(atari8_pokey_write(&p, 1, 0xaf));
    CHECK(atari8_pokey_write(&p, 9, 0));
    unsigned half = divider * (freq + 1);
    CHECK(atari8_pokey_level(&p) == 0);
    atari8_pokey_step(&p, half - 1);
    CHECK(atari8_pokey_level(&p) == 0);
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 15);
    atari8_pokey_step(&p, half);
    CHECK(atari8_pokey_level(&p) == 0);
}

static void test_volume_and_rejection(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_level(&p) == 0);
    for (unsigned ch = 0; ch < 4; ++ch)
        CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch + 1), 0x1f));
    CHECK(atari8_pokey_level(&p) == 60);
    atari8_pokey_step(&p, 10000);
    CHECK(atari8_pokey_level(&p) == 60);
    CHECK(!atari8_pokey_write(&p, 14, 0x80));
    CHECK(!atari8_pokey_write(&p, 255, 0));
    CHECK(p.audctl == 0 && p.audc[0] == 0x1f);
    CHECK(atari8_pokey_level(&p) == 60);
    CHECK(atari8_pokey_write(&p, 1, 0));
    CHECK(atari8_pokey_level(&p) == 45);
    atari8_pokey_reset(&p, true);
    CHECK(atari8_pokey_level(&p) == 0);
}

/* A rejected mode must preserve pending same-clock join state as well as
 * audible registers. Exercise real phase transitions, without injecting
 * internal flags, then continue both machines through the reverse switch. */
static void test_rejected_mode_transition(void)
{
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned slow=0;slow<2;++slow)
    for(unsigned pair=0;pair<2;++pair){
        Atari8Pokey joined;atari8_pokey_reset(&joined,ntsc!=0);
        unsigned divider=slow?114u:28u,low=pair*2u;
        uint8_t ctl=(uint8_t)(slow|(pair?0x28u:0x50u));
        CHECK(atari8_pokey_write(&joined,8,(uint8_t)slow));
        for(unsigned ch=0;ch<4;++ch){
            CHECK(atari8_pokey_write(&joined,(uint8_t)(ch*2u),ch==low?6:2));
            CHECK(atari8_pokey_write(&joined,(uint8_t)(ch*2u+1u),0xaf));
        }
        CHECK(atari8_pokey_write(&joined,9,0));
        atari8_pokey_step(&joined,divider-1u);
        CHECK(atari8_pokey_write(&joined,8,ctl));
        CHECK(joined.same_clock_join==(1u<<pair));
        for(unsigned reg=14;reg<=15;++reg)for(unsigned value=0;value<256;++value){
            bool rejected=reg==14?(value&0xf8u)!=0:
                ((value&0x78u)!=0&&(value&0xf8u)!=0x88u&&(value&0x78u)!=0x10u&&(value&0xf8u)!=0x20u);
            if(!rejected)continue;
            Atari8Pokey actual=joined,reference=joined;
            CHECK(!atari8_pokey_write(&actual,(uint8_t)reg,(uint8_t)value));
            CHECK(!memcmp(&actual,&reference,sizeof actual));
            CHECK(atari8_pokey_write(&actual,8,(uint8_t)slow));
            CHECK(atari8_pokey_write(&reference,8,(uint8_t)slow));
            for(unsigned tick=0;tick<128;++tick){
                atari8_pokey_step(&actual,1);atari8_pokey_step(&reference,1);
                CHECK(!memcmp(&actual,&reference,sizeof actual));
            }
            ++cases;
        }
    }
    printf("PASS: POKEY rejected IRQEN/SKCTL: %u natural pending-join cases, complete state and reverse-transition continuity\n",cases);
}

/* Volume-only writes must not reset the oscillator or its divider.
 * Compare an uninterrupted channel against a temporarily silent one,
 * including changes in the middle of a timer period. */
static void test_mute_phase(void)
{
    static const unsigned frequencies[] = {0, 12, 31, 182, 255};
    static const uint8_t modes[] = {0xa0, 0x80, 0x00, 0xc0};
    for (unsigned ntsc=0; ntsc<2; ++ntsc) {
        for (unsigned slow=0; slow<2; ++slow) {
            unsigned div=slow?114u:28u;
            for (unsigned ch=0; ch<4; ++ch) {
                for (unsigned f=0; f<sizeof(frequencies)/sizeof(frequencies[0]); ++f) {
                    unsigned half=div*(frequencies[f]+1u);
                    const unsigned starts[]={0, 1, half-1, half, half+1};
                    const unsigned lengths[]={1, half-1, half, half+1, 2*half+1};
                    for (unsigned mode=0; mode<sizeof(modes)/sizeof(modes[0]); ++mode) {
                        for (unsigned i=0; i<sizeof(starts)/sizeof(starts[0]); ++i) {
                            for (unsigned j=0; j<sizeof(lengths)/sizeof(lengths[0]); ++j) {
                                Atari8Pokey a,b;
                                uint8_t reg=(uint8_t)(2u*ch+1u);
                                uint8_t audible=(uint8_t)(modes[mode]|11u);
                                atari8_pokey_reset(&a,ntsc!=0);
                                CHECK(atari8_pokey_write(&a,8,(uint8_t)slow));
                                CHECK(atari8_pokey_write(&a,(uint8_t)(reg-1u),
                                                        (uint8_t)frequencies[f]));
                                CHECK(atari8_pokey_write(&a,reg,audible));
                                CHECK(atari8_pokey_write(&a,9,0));
                                atari8_pokey_step(&a,starts[i]);
                                b=a;
                                CHECK(atari8_pokey_write(&b,reg,modes[mode]));
                                CHECK(atari8_pokey_level(&b)==0);
                                atari8_pokey_step(&a,lengths[j]);
                                atari8_pokey_step(&b,lengths[j]);
                                CHECK(a.counter[ch]==b.counter[ch]);
                                CHECK(a.output[ch]==b.output[ch]);
                                CHECK(a.phase28==b.phase28 && a.phase114==b.phase114);
                                CHECK(atari8_pokey_level(&b)==0);
                                CHECK(atari8_pokey_write(&b,reg,audible));
                                for (unsigned k=0;k<4;++k) {
                                    CHECK(a.counter[ch]==b.counter[ch]);
                                    CHECK(a.output[ch]==b.output[ch]);
                                    CHECK(atari8_pokey_level(&a)==atari8_pokey_level(&b));
                                    atari8_pokey_step(&a,div+1);
                                    atari8_pokey_step(&b,div+1);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

static void test_channels(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    for (unsigned ch = 0; ch < 4; ++ch) {
        CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch), (uint8_t)ch));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch + 1),
                                (uint8_t)(0xa1 + ch)));
    }
    CHECK(atari8_pokey_write(&p, 9, 0));
    atari8_pokey_step(&p, 28);
    CHECK(atari8_pokey_level(&p) == 8);
    atari8_pokey_step(&p, 28);
    CHECK(atari8_pokey_level(&p) == 9);
    atari8_pokey_step(&p, 28);
    CHECK(atari8_pokey_level(&p) == 7);
    atari8_pokey_step(&p, 28);
    CHECK(atari8_pokey_level(&p) == 0);
}

static void test_fast(unsigned ch, unsigned freq)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, ch == 0 ? 0x40 : 0x20));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch), (uint8_t)freq));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch + 1), 0xaf));
    CHECK(atari8_pokey_write(&p, 9, 0));
    unsigned initial = ch < 2 ? 0 : 15;
    atari8_pokey_step(&p, freq + 3);
    CHECK(atari8_pokey_level(&p) == initial);
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 15 - initial);
    atari8_pokey_step(&p, freq + 4);
    CHECK(atari8_pokey_level(&p) == initial);
}

static void test_experimental_stimer_waveform(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,0x40));
    CHECK(atari8_pokey_write(&p,0,8));
    CHECK(atari8_pokey_write(&p,1,0xaf));
    p.counter[0]=6;
    p.output[0]=0;
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,1);
    CHECK(p.stimer_delay==3 && p.output[0]==0);
    CHECK(atari8_pokey_write(&p,9,0)); /* same strobe, no restart */
    atari8_pokey_step(&p,1);
    CHECK(p.stimer_delay==2 && p.output[0]==1);
    atari8_pokey_step(&p,2);
    CHECK(p.stimer_delay==0 && p.counter[0]==12 && p.output[0]==1);

    /* A timer event on T+2 follows the waveform reset. */
    atari8_pokey_reset(&p,false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,0x40));
    CHECK(atari8_pokey_write(&p,0,8));
    CHECK(atari8_pokey_write(&p,1,0xaf));
    p.counter[0]=5;
    atari8_pokey_step(&p,3);
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,2);
    CHECK(p.output[0]==0);
    atari8_pokey_step(&p,2);
    CHECK(p.output[0]==0 && p.counter[0]==12);

    /* A reset prevents an old countdown from creating a new event while
     * the reload is in progress. */
    atari8_pokey_reset(&p,false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,0x40));
    CHECK(atari8_pokey_write(&p,0,8));
    CHECK(atari8_pokey_write(&p,1,0xaf));
    p.counter[0]=6;
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,3);
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,3);
    CHECK(p.output[0]==1);
}

static void test_stimer_clock_reload(unsigned ch)
{
    for (unsigned slow=0;slow<2;++slow) for (unsigned start_fast=0;start_fast<2;++start_fast) {
        Atari8Pokey p;
        uint8_t fast=ch ? 0x20u : 0x40u;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(slow | (start_fast ? fast : 0))));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,3);
        CHECK(p.stimer_delay==1);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(slow | (start_fast ? 0 : fast))));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==(start_fast ? 9u : 12u));
    }
    for (unsigned slow=0;slow<2;++slow) for (unsigned distance=1;distance<=4;++distance) {
        Atari8Pokey p;
        unsigned period=slow ? 114u : 28u;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,9,0));
        unsigned before=(period-distance-4u)%period;
        if (slow) p.phase114=before; else p.phase28=before;
        atari8_pokey_step(&p,4);
        CHECK(p.counter[ch]==9u);
        atari8_pokey_step(&p,distance);
        CHECK(p.counter[ch]==(distance<=3u ? 9u : 8u));
    }
}

static void test_fast_reload_capture(unsigned ch)
{
    for (unsigned late=0;late<2;++late) {
        Atari8Pokey p;
        atari8_pokey_reset(&p, false);
        CHECK(atari8_pokey_write(&p, 8, ch==0 ? 0x40 : 0x20));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*ch), 5));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*ch+1), 0xaf));
        CHECK(atari8_pokey_write(&p, 9, 0));
        atari8_pokey_step(&p, late ? 8 : 7);
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*ch), 12));
        atari8_pokey_step(&p, late ? 1 : 2);
        CHECK(p.counter[ch]==(late ? 9u : 16u));
        atari8_pokey_step(&p, late ? 9 : 16);
        CHECK(p.counter[ch]==16u);
    }
}

static void test_slow_reload_capture(unsigned ch, unsigned divider)
{
    for (unsigned late=0;late<2;++late) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,divider==114u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),5));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,divider*6u-(late ? 1u : 2u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),12));
        atari8_pokey_step(&p,late ? 1u : 2u);
        CHECK(p.counter[ch]==(late ? 6u : 13u));
        atari8_pokey_step(&p,divider*(late ? 6u : 13u));
        CHECK(p.counter[ch]==13u);
    }
}

static void test_fast_linked_reload_capture(unsigned low)
{
    for (unsigned late=0;late<2;++late) {
        Atari8Pokey p;
        atari8_pokey_reset(&p, false);
        CHECK(atari8_pokey_write(&p, 8, low==0 ? 0x50 : 0x28));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*low), 5));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*low+2), 0));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*low+3), 0xaf));
        CHECK(atari8_pokey_write(&p, 9, 0));
        atari8_pokey_step(&p, late ? 11 : 10);
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*low), 12));
        CHECK(atari8_pokey_write(&p, (uint8_t)(2*low+2), 1));
        atari8_pokey_step(&p, late ? 1 : 2);
        CHECK(p.counter[low+1]==(late ? 12u : 275u));
        CHECK(p.counter[low]==(late ? 9u : 16u));
        atari8_pokey_step(&p, late ? 12 : 275);
        CHECK(p.counter[low+1]==275u);
    }
}

static void test_linked_minimum_reload_stimer(unsigned low)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,low==0 ? 0x50 : 0x28));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,11);
    CHECK(p.counter[low]==4u && p.stimer_fast_pending[low]);
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,3);
    CHECK(p.output[low]==0);
}

/* AUDF writes made while a slow joined reload is in flight must be sampled
 * on its penultimate clock for both the low and high byte. */
static void test_linked_slow_reload_capture(unsigned low, unsigned divider)
{
    Atari8Pokey p;
    unsigned tick;
    uint8_t ctl=(uint8_t)((low ? 8u : 16u)|(divider==114u ? 1u : 0u));
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,ctl));
    CHECK(atari8_pokey_write(&p,9,0));
    for (tick=0;tick<1000u;++tick) {
        atari8_pokey_step(&p,1);
        if (p.slow_pair_event[low+1u]==2u) break;
    }
    CHECK(tick<1000u);
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),7));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+2u),1));
    atari8_pokey_step(&p,1);
    CHECK(p.counter[low]==8u && p.counter[low+1u]==264u);
}

static void test_link(unsigned low, unsigned n, unsigned divider)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    uint8_t ctl = low == 0 ? 0x10 : 0x08;
    if (divider == 1)
        ctl |= low == 0 ? 0x40 : 0x20;
    if (divider == 114)
        ctl |= 1;
    CHECK(atari8_pokey_write(&p, 8, ctl));
    CHECK(atari8_pokey_write(&p, (uint8_t)(low * 2), (uint8_t)n));
    CHECK(atari8_pokey_write(&p, (uint8_t)(low * 2 + 2), (uint8_t)(n >> 8)));
    CHECK(atari8_pokey_write(&p, (uint8_t)(low * 2 + 3), 0xaf));
    CHECK(atari8_pokey_write(&p, (uint8_t)(low * 2 + 1), 0xa0));
    CHECK(atari8_pokey_write(&p, 9, 0));
    uint32_t half = divider == 1 ? n + 7u : (n + 1u) * divider;
    unsigned initial = low == 0 ? 0 : 15;
    atari8_pokey_step(&p, half - 1 + (divider==1 ? 0u : 3u));
    CHECK(atari8_pokey_level(&p) == initial);
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 15 - initial);
    atari8_pokey_step(&p, half);
    CHECK(atari8_pokey_level(&p) == initial);
}

static void test_mixed_clocks(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, 0x40));
    CHECK(atari8_pokey_write(&p, 1, 0xa1));
    CHECK(atari8_pokey_write(&p, 3, 0xa2));
    CHECK(atari8_pokey_write(&p, 9, 0));
    atari8_pokey_step(&p, 4);
    CHECK(atari8_pokey_level(&p) == 1);
    atari8_pokey_step(&p, 24);
    CHECK(atari8_pokey_level(&p) == 3);
    CHECK(atari8_pokey_write(&p, 8, 0x50));
    CHECK(p.audctl == 0x50);
    CHECK(atari8_pokey_write(&p, 1, 0x13));
    CHECK(atari8_pokey_level(&p) == 5);
}

/* Verify full polynomial cycles, uniqueness and output balance. */
static void test_polynomials(void)
{
    static const unsigned periods[] = {15, 31};
    for (unsigned i = 0; i < 2; ++i) {
        Atari8Pokey p;
        atari8_pokey_reset(&p, false);
        unsigned initial = p.poly[i];
        unsigned ones = 0;
        for (unsigned n = 0; n < periods[i]; ++n) {
            atari8_pokey_step(&p, 1);
            CHECK(p.poly[i] != 0);
            CHECK((p.poly[i] == initial) == (n + 1 == periods[i]));
            ones += p.noise_history[i] & 1u;
        }
        CHECK(ones == periods[i] / 2u);
    }
    for (unsigned short_mode=0;short_mode<2;++short_mode) {
        Atari8Pokey p;
        unsigned period=short_mode ? 511u : 131071u, ones=0;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,short_mode ? 0x80u : 0u));
        atari8_pokey_step(&p,100);
        uint32_t initial=p.poly_shared;
        for (unsigned n=0;n<period;++n) {
            atari8_pokey_step(&p,1);
            CHECK((p.poly_shared==initial)==(n+1u==period));
            ones+=p.noise_history[2]&1u;
        }
        CHECK(ones==period/2u);
    }
}

/* Documented short-polynomial bit patterns, allowing a cyclic rotation
 * because hardware initialization phase is not yet implemented. */
static void test_short_pattern(unsigned i, const char *pattern, unsigned n)
{
    Atari8Pokey p;
    char observed[31];
    atari8_pokey_reset(&p, false);
    for (unsigned j = 0; j < n; ++j) {
        atari8_pokey_step(&p, 1);
        observed[j] = (char)('0' + (p.noise_history[i] & 1u));
    }
    unsigned matches = 0;
    for (unsigned offset = 0; offset < n; ++offset) {
        unsigned j;
        for (j = 0; j < n; ++j)
            if (observed[j] != pattern[(offset + j) % n])
                break;
        matches += j == n;
    }
    CHECK(matches == 1);
}

static void test_waveforms(void)
{
    /* Independent bit-selection expectations at successive timer events,
     * including the five-bit gate and per-channel delay. */
    for (unsigned short_noise = 0; short_noise < 2; ++short_noise) {
        for (unsigned mode = 0; mode < 8; ++mode) {
            Atari8Pokey p;
            uint8_t expected[4] = {1, 1, 1, 1};
            atari8_pokey_reset(&p, false);
            CHECK(atari8_pokey_write(&p, 8, short_noise ? 0x80 : 0));
            for (unsigned ch = 0; ch < 4; ++ch)
                CHECK(atari8_pokey_write(&p, (uint8_t)(2 * ch + 1),
                                        (uint8_t)(mode * 32 + 15)));
            CHECK(atari8_pokey_write(&p, 9, 0));
            for (unsigned n = 0; n < 1000; ++n) {
                atari8_pokey_step(&p, 28);
                for (unsigned ch = 0; ch < 4; ++ch) {
                    if ((mode >= 4) || ((p.noise_history[1] >> (ch+1u)) & 1)) {
                        if (mode & 1)
                            expected[ch] = 1 - expected[ch];
                        else {
                            unsigned source = (mode & 2) ? 0 : 2;
                            expected[ch] = (p.noise_history[source] >> ch) & 1;
                        }
                    }
                    CHECK(p.output[ch] == expected[ch]);
                }
            }
        }
    }
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 1, 0xaf));
    CHECK(atari8_pokey_write(&p, 9, 0));
    atari8_pokey_step(&p, 27);
    CHECK(atari8_pokey_write(&p, 8, 0x80));
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 15);
}

static void test_filter(unsigned low)
{
    Atari8Pokey p;
    uint8_t ctl = low == 0 ? 4 : 2;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, ctl));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low), 1));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 1), 0xaf));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 4), 2));
    CHECK(atari8_pokey_write(&p, 9, 0));
    CHECK(atari8_pokey_level(&p) == 0);
    atari8_pokey_step(&p, 56);
    CHECK(atari8_pokey_level(&p) == 15);
    atari8_pokey_step(&p, 26);
    CHECK(atari8_pokey_level(&p) == 15);
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 0);
    atari8_pokey_step(&p, 3);
    CHECK(atari8_pokey_level(&p) == 0);
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 1), 0x1f));
    CHECK(atari8_pokey_level(&p) == 15);
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 1), 0xaf));
    CHECK(atari8_pokey_level(&p) == 0);
    atari8_pokey_step(&p, 26);
    CHECK(atari8_pokey_level(&p) == 15);
    CHECK(atari8_pokey_write(&p, 8, 0));
    CHECK(atari8_pokey_level(&p) == 15);
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_level(&p) == 0);
}

static void test_filter_disable_clock(unsigned low)
{
    Atari8Pokey p;
    uint8_t ctl=(uint8_t)(low ? 2 : 4);
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,ctl));
    p.output[low]=0; p.filter_latch[low]=0;
    p.filter_sample[low]=0; p.filter_delay[low]=1;
    CHECK(atari8_pokey_write(&p,8,0));
    CHECK(p.filter_latch[low]==0 && p.filter_delay[low]==1);
    /* A second write on the same clock does not consume the pending event. */
    CHECK(atari8_pokey_write(&p,8,ctl));
    atari8_pokey_step(&p,1);
    CHECK(p.filter_latch[low]==0 && p.filter_delay[low]==0);
    CHECK(atari8_pokey_write(&p,8,0));
    CHECK(p.filter_latch[low]==0);
    atari8_pokey_step(&p,1);
    CHECK(p.filter_latch[low]==1);
}

/* A just-changed clock mode keeps the existing event path until the
 * independent-slow configuration has remained stable. */
static void test_slow_filter_mode_guard(void)
{
    const uint8_t fast_modes[]={0x20,0x40};
    for (unsigned i=0;i<sizeof(fast_modes);++i) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,4));
        CHECK(atari8_pokey_write(&p,5,0xaf));
        atari8_pokey_step(&p,32);
        p.counter[2]=100;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(4|fast_modes[i]))); atari8_pokey_step(&p,1);
        CHECK(atari8_pokey_write(&p,8,4));
        p.output[0]=0; p.output[2]=0; p.counter[0]=3; p.counter[2]=1;
        p.phase28=27; p.borrow_skip_slow[2]=false; p.filter_latch[0]=1; p.filter_delay[0]=0;
        atari8_pokey_step(&p,1);
        CHECK(p.filter_delay[0]==2 && p.filter_sample[0]==0);
        atari8_pokey_step(&p,2);
        CHECK(p.filter_latch[0]==0);
    }
}

/* A filter edge on the first stable clock still needs fallback if no early
 * sample was taken on the preceding clock. */
static void test_filter_first_stable_clock(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,4));
    p.filter_timing_history[0]=7u; p.filter_enabled_history[0]=15u;
    p.output[0]=0; p.filter_latch[0]=1; p.counter[0]=3; p.counter[2]=1;
    p.phase28=27; p.borrow_skip_slow[2]=false;
    atari8_pokey_step(&p,1);
    CHECK(p.filter_delay[0]==2);
    atari8_pokey_step(&p,2);
    CHECK(p.filter_latch[0]==0);
}

/* A committed slow filter edge samples the source across the STIMER reset. */
static void test_slow_filter_stimer_sample(void)
{
    for (unsigned low=0;low<2u;++low) for (unsigned delay=2;delay<=4u;++delay) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(low ? 2u : 4u)));
        p.filter_timing_history[low]=15u; p.filter_enabled_history[low]=15u;
        p.output[low]=0; p.filter_latch[low]=1;
        p.counter[low+2u]=1; p.phase28=26; p.stimer_delay=(uint8_t)delay;
        atari8_pokey_step(&p,1);
        CHECK(p.filter_latch[low]==0);
        if (delay==3u) CHECK(p.output[low]==1);
    }
}

/* Switching channel 3's clock must not disrupt channel 4's filter. */
static void test_independent_filter_routing(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,2));
    atari8_pokey_step(&p,32);
    CHECK(atari8_pokey_write(&p,8,0x22));
    p.output[1]=0; p.filter_latch[1]=1; p.counter[3]=1;
    p.phase28=26; p.borrow_skip_slow[3]=false;
    atari8_pokey_step(&p,1);
    CHECK(p.filter_latch[1]==0);
    CHECK((p.filter_timing_history[0]&0xffffu)!=0xffffu && (p.filter_timing_history[1]&0xffffu)==0xffffu);
}

/* A filter pulse interrupted by disable must not latch on re-enable. */
static void test_fast_filter_interrupted_pulse(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,0x24));
    p.filter_timing_history[0]=0xffffu;
    p.filter_enabled_history[0]=4u;
    p.output[0]=0; p.filter_latch[0]=1; p.counter[0]=30; p.counter[2]=2;
    atari8_pokey_step(&p,1);
    CHECK(p.counter[2]==1 && p.filter_latch[0]==1);
}

/* A stable independent fast channel 3 uses its shorter filter pipeline. */
static void test_fast_filter_four_clock_guard(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,0x24));
    p.filter_timing_history[0]=7u; p.filter_enabled_history[0]=15u;
    p.output[0]=0; p.filter_latch[0]=1; p.counter[0]=30; p.counter[2]=2;
    atari8_pokey_step(&p,1);
    CHECK(p.counter[2]==1 && p.filter_latch[0]==0);
}

/* Re-enabling a filter cannot revive a pulse that began while disabled. */
static void test_fast_filter_old_pulse(bool enabled_throughout)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,4));
    p.filter_enabled_history[0]=enabled_throughout ? 15u : 0u;
    p.filter_timing_history[0]=0; p.output[0]=0; p.filter_latch[0]=1;
    p.counter[0]=30; p.fast_borrow[2]=1; p.fast_borrow_real[2]=true;
    atari8_pokey_step(&p,1);
    CHECK(p.filter_delay[0]==(enabled_throughout ? 2u : 0u));
    atari8_pokey_step(&p,2);
    CHECK(p.filter_latch[0]==(enabled_throughout ? 0u : 1u));
}

/* A filter pulse sampled on the previous clock must not be sampled again
 * after a routing change; a missing event must not mask a later pulse. */
static void test_fast_filter_early_once(bool event_immediately)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,4));
    p.filter_enabled_history[0]=15u; p.filter_early=1;
    p.output[0]=0; p.filter_latch[0]=1; p.counter[0]=30;
    if (!event_immediately) atari8_pokey_step(&p,1);
    p.fast_borrow[2]=1; p.fast_borrow_real[2]=true;
    atari8_pokey_step(&p,1);
    CHECK(!p.filter_early);
    CHECK(p.filter_delay[0]==(event_immediately ? 0u : 2u));
    atari8_pokey_step(&p,2);
    CHECK(p.filter_latch[0]==(event_immediately ? 1u : 0u));
}

/* A filter pulse sampled on the fast clock must not be sampled again if
 * the timer switches to slow before its already-pending output event. */
static void test_fast_filter_switch_after_early_sample(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,0x24));
    p.filter_enabled_history[0]=15u; p.filter_timing_history[0]=0xffffu;
    p.output[0]=1; p.filter_latch[0]=0; p.counter[0]=30; p.counter[2]=2;
    atari8_pokey_step(&p,1);
    CHECK(p.filter_latch[0]==1);
    CHECK(atari8_pokey_write(&p,8,4));
    p.output[0]=0; p.fast_borrow[2]=1; p.fast_borrow_real[2]=true;
    atari8_pokey_step(&p,3);
    CHECK(p.filter_latch[0]==1);
}

/* A real in-flight fast borrow still clocks the filter after returning
 * to slow mode; a canceled borrow must not clock it. */
static void test_fast_filter_borrow_after_switch(bool real)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,4));
    p.filter_enabled_history[0]=15u; p.filter_timing_history[0]=0;
    p.output[0]=0; p.filter_latch[0]=1; p.counter[0]=30;
    p.fast_borrow[2]=2; p.fast_borrow_real[2]=real;
    atari8_pokey_step(&p,1);
    CHECK(p.fast_borrow[2]==1);
    CHECK(p.filter_latch[0]==(real ? 0u : 1u));
}

/* Simultaneous filter/source events sample the source before its toggle. */
static void test_simultaneous_filter(unsigned low)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,low ? 2 : 4));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2*low+1),0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,30);
    CHECK(atari8_pokey_level(&p)==15);
    atari8_pokey_step(&p,28);
    CHECK(atari8_pokey_level(&p)==15);
}

/* Deferred timer events must sample the filtered voice, not their own
 * waveform. Exercise both possible source states in both filter pairs. */
static void test_deferred_filter_source(unsigned low, unsigned source)
{
    Atari8Pokey p;
    unsigned high=low+2u;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,low ? 2 : 4));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*high+1u),0xaf));
    p.output[low]=(uint8_t)source;
    p.output[high]=(uint8_t)source;
    if (low) p.unjoin_delayed_high[high]=1;
    else p.deferred_join_event[high]=1;
    atari8_pokey_step(&p,1);
    CHECK(p.output[high]==(uint8_t)(source^1u));
    CHECK(p.filter_delay[low]==2 && p.filter_sample[low]==source);
    atari8_pokey_step(&p,2);
    CHECK(p.filter_latch[low]==source);
}

/* Exercise the same filter sources through actual join/unjoin writes. */
static void test_deferred_filter_mode_changes(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,0x24));
    CHECK(atari8_pokey_write(&p,5,0xaf));
    p.counter[2]=4; p.stimer_fast_pending[2]=true;
    CHECK(atari8_pokey_write(&p,9,0)); atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_write(&p,8,0x2c)); atari8_pokey_step(&p,2);
    CHECK(p.deferred_join_event[2]==1 && p.output[2]==1);
    p.output[0]=1;
    CHECK(atari8_pokey_write(&p,8,0x24)); atari8_pokey_step(&p,1);
    /* The committed filter sample has retired before this late source
     * change. The waveform must not schedule another, later sample. */
    CHECK(p.output[2]==0 && p.filter_delay[0]==0 && p.filter_latch[0]==1);
    atari8_pokey_step(&p,2);
    CHECK(p.filter_latch[0]==1);

    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,0x22));
    CHECK(atari8_pokey_write(&p,5,0xaf)); CHECK(atari8_pokey_write(&p,7,0xaf));
    p.counter[2]=3; p.counter[3]=1; p.stimer_fast_pending[2]=true; p.phase28=25;
    CHECK(atari8_pokey_write(&p,9,0)); CHECK(atari8_pokey_write(&p,8,0x2a));
    CHECK(p.unjoin_delayed_high[3]==3); atari8_pokey_step(&p,2);
    CHECK(p.output[3]==1); p.output[1]=1; atari8_pokey_step(&p,1);
    CHECK(p.output[3]==0 && p.filter_delay[1]==2 && p.filter_sample[1]==1);
}

static void test_polarity(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 1, 0xaf));
    CHECK(atari8_pokey_write(&p, 5, 0xaf));
    CHECK(atari8_pokey_write(&p, 9, 0));
    for (unsigned n = 0; n < 20; ++n) {
        CHECK(atari8_pokey_level(&p) == 15);
        atari8_pokey_step(&p, 28);
    }
    CHECK(atari8_pokey_write(&p, 1, 0x1f));
    CHECK(atari8_pokey_write(&p, 5, 0x1f));
    CHECK(atari8_pokey_level(&p) == 30);
}

static void check_irq(const Atari8Pokey *p, uint8_t expected)
{
    uint8_t value = 0;
    CHECK(atari8_pokey_read(p, 14, &value));
    CHECK(value == expected);
    /* IRQST is not the physical pad: IRQEN may have just acknowledged
     * the final source, before its one-clock pin propagation. The separate
     * IRQ pad regression checks both signals and their exact boundaries. */
    CHECK(atari8_pokey_read(p, 14, &value));
    CHECK(value == expected);
}

static void test_irq_latches(unsigned divider)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    check_irq(&p, 0xff);
    CHECK(atari8_pokey_write(&p, 8, divider == 114));
    CHECK(atari8_pokey_write(&p, 0, 1));
    CHECK(atari8_pokey_write(&p, 2, 2));
    CHECK(atari8_pokey_write(&p, 4, 0)); /* timer 3: no IRQ */
    CHECK(atari8_pokey_write(&p, 6, 3));
    CHECK(atari8_pokey_write(&p, 9, 0));
    CHECK(atari8_pokey_write(&p, 14, 7));
    atari8_pokey_step(&p, divider * 2 - 1);
    check_irq(&p, 0xff);
    atari8_pokey_step(&p, 1);
    check_irq(&p, 0xfe);
    atari8_pokey_step(&p, divider);
    check_irq(&p, 0xfc);
    atari8_pokey_step(&p, divider);
    check_irq(&p, 0xf8);
    CHECK(atari8_pokey_write(&p, 9, 0));
    check_irq(&p, 0xf8); /* STIMER is not IRQ acknowledgment. */
    CHECK(atari8_pokey_write(&p, 14, 6));
    check_irq(&p, 0xf9);
    CHECK(atari8_pokey_write(&p, 14, 4));
    check_irq(&p, 0xfb);
    CHECK(atari8_pokey_write(&p, 14, 0));
    check_irq(&p, 0xff);
    atari8_pokey_step(&p, divider * 12);
    check_irq(&p, 0xff);
    CHECK(atari8_pokey_write(&p, 14, 7));
    check_irq(&p, 0xff); /* no retroactive IRQ for disabled events */
    atari8_pokey_step(&p, divider * 2);
    check_irq(&p, 0xfe);
    atari8_pokey_reset(&p, true);
    check_irq(&p, 0xff);
    CHECK(p.irq_enable == 0);
}

/* AltirraBridge observation: isolated fast timer 1, STIMER at T=0,
 * first IRQ at AUDF+8, AUDF capture deadline T+2. Settle the old
 * timer with IRQ disabled to avoid ambiguous earlier events. */
static void test_stimer_pipeline(void)
{
    for (unsigned ntsc=0;ntsc<2;++ntsc) {
        for (unsigned freq=0;freq<256;++freq) {
            Atari8Pokey p;
            atari8_pokey_reset(&p,ntsc!=0);
            CHECK(atari8_pokey_write(&p,8,0x40));
            CHECK(atari8_pokey_write(&p,0,255));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,20);
            p.experimental_stimer=true;
            CHECK(atari8_pokey_write(&p,0,(uint8_t)freq));
            CHECK(atari8_pokey_write(&p,14,1));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,freq+7);
            check_irq(&p,0xff);
            atari8_pokey_step(&p,1);
            check_irq(&p,0xfe);
            for (unsigned j=0;j<3;++j) {
                CHECK(atari8_pokey_write(&p,14,0));
                CHECK(atari8_pokey_write(&p,14,1));
                atari8_pokey_step(&p,freq+3);
                check_irq(&p,0xff);
                atari8_pokey_step(&p,1);
                check_irq(&p,0xfe);
            }
        }
        for (unsigned delay=0;delay<=6;++delay) {
            Atari8Pokey p;
            atari8_pokey_reset(&p,ntsc!=0);
            CHECK(atari8_pokey_write(&p,8,0x40));
            CHECK(atari8_pokey_write(&p,0,63));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,20);
            p.experimental_stimer=true;
            CHECK(atari8_pokey_write(&p,14,1));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,delay);
            CHECK(atari8_pokey_write(&p,0,12));
            unsigned first=delay<=2?20u:71u;
            atari8_pokey_step(&p,first-delay-1);
            check_irq(&p,0xff);
            atari8_pokey_step(&p,1);
            check_irq(&p,0xfe);
            CHECK(atari8_pokey_write(&p,14,0));
            CHECK(atari8_pokey_write(&p,14,1));
            atari8_pokey_step(&p,15);
            check_irq(&p,0xff);
            atari8_pokey_step(&p,1);
            check_irq(&p,0xfe);
        }
    }
}

/* Experimental relative-cycle model: bridge SKCTL release, STIMER
 * sweep and steady linked IRQ lag. Audio edge timing not certified. */
static void test_slow_irq_pipeline(void)
{
    for (unsigned divider=28;divider<=114;divider+=86) {
        uint8_t ctl=(uint8_t)(divider==114);
        for (unsigned freq=0;freq<=3;++freq) {
            Atari8Pokey p;
            atari8_pokey_reset(&p,false);
            p.experimental_stimer=true;
            p.experimental_slow_irq=true;
            CHECK(atari8_pokey_write(&p,8,ctl));
            CHECK(atari8_pokey_write(&p,15,0));
            CHECK(atari8_pokey_write(&p,0,(uint8_t)freq));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,400);
            CHECK(atari8_pokey_write(&p,14,1));
            CHECK(atari8_pokey_write(&p,15,3));
            unsigned first=(divider==28?25u:84u)+freq*divider;
            atari8_pokey_step(&p,first-1);
            check_irq(&p,0xff);
            atari8_pokey_step(&p,1);
            check_irq(&p,0xfe);
        }
        for (unsigned delay=0;delay<=divider;++delay) {
            Atari8Pokey p;
            atari8_pokey_reset(&p,false);
            p.experimental_stimer=true;
            p.experimental_slow_irq=true;
            CHECK(atari8_pokey_write(&p,8,ctl));
            CHECK(atari8_pokey_write(&p,15,0));
            CHECK(atari8_pokey_write(&p,0,3));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,400);
            CHECK(atari8_pokey_write(&p,14,1));
            CHECK(atari8_pokey_write(&p,15,3));
            atari8_pokey_step(&p,(divider==28?25u:84u)+3u*divider);
            check_irq(&p,0xfe);
            CHECK(atari8_pokey_write(&p,14,0));
            CHECK(atari8_pokey_write(&p,14,1));
            atari8_pokey_step(&p,delay);
            CHECK(atari8_pokey_write(&p,9,0));
            unsigned first=(delay<=divider-8u?4u:5u)*divider-delay;
            atari8_pokey_step(&p,first-1);
            check_irq(&p,0xff);
            atari8_pokey_step(&p,1);
            check_irq(&p,0xfe);
        }
        for (unsigned freq=0;freq<=64;freq=freq==0?1:freq==1?3:freq==3?64:65) {
            Atari8Pokey p;
            atari8_pokey_reset(&p,false);
            p.experimental_stimer=true;
            p.experimental_slow_irq=true;
            CHECK(atari8_pokey_write(&p,8,(uint8_t)(ctl|0x10)));
            CHECK(atari8_pokey_write(&p,15,0));
            CHECK(atari8_pokey_write(&p,0,(uint8_t)freq));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,400);
            CHECK(atari8_pokey_write(&p,14,3));
            CHECK(atari8_pokey_write(&p,15,3));
            unsigned first=(divider==28?25u:84u)+freq*divider;
            for (unsigned j=0;j<3;++j) {
                atari8_pokey_step(&p,first-1);
                check_irq(&p,0xff);
                atari8_pokey_step(&p,1);
                check_irq(&p,0xfe);
                atari8_pokey_step(&p,2);
                check_irq(&p,0xfe);
                atari8_pokey_step(&p,1);
                check_irq(&p,0xfc);
                CHECK(atari8_pokey_write(&p,14,0));
                CHECK(atari8_pokey_write(&p,14,3));
                first=(freq+1u)*divider-3u;
            }
        }
    }
}

/* External CH2 IRQ probe: first period unchanged by AUDF writes
 * around the event; the next period captures writes through IRQ-2. */
static void test_slow_audf_capture(void)
{
    for (unsigned ntsc=0;ntsc<2;++ntsc) {
        for (unsigned div=28;div<=114;div+=86) {
            for (unsigned freq=3;freq<=12;freq+=9) {
                const unsigned first=(div==28?25u:84u)+freq*div;
                const unsigned period=(freq+1u)*div;
                for (int offset=-5;offset<=5;++offset) {
                    Atari8Pokey p;
                    atari8_pokey_reset(&p,ntsc!=0);
                    p.experimental_stimer=true;
                    p.experimental_slow_irq=true;
                    CHECK(atari8_pokey_write(&p,15,0));
                    CHECK(atari8_pokey_write(&p,8,(uint8_t)(div==114)));
                    CHECK(atari8_pokey_write(&p,2,(uint8_t)freq));
                    CHECK(atari8_pokey_write(&p,3,0xa3));
                    CHECK(atari8_pokey_write(&p,9,0));
                    atari8_pokey_step(&p,400);
                    CHECK(atari8_pokey_write(&p,14,2));
                    CHECK(atari8_pokey_write(&p,15,3));
                    unsigned delay=(unsigned)((int)first+offset);
                    unsigned second=first+period*(offset<=-2?2u:1u);
                    for (unsigned t=1;t<=second;++t) {
                        atari8_pokey_step(&p,1);
                        check_irq(&p,t==first || t==second?0xfd:0xff);
                        if (t==first) {
                            CHECK(atari8_pokey_write(&p,14,0));
                            CHECK(atari8_pokey_write(&p,14,2));
                        }
                        if (t==delay)
                            CHECK(atari8_pokey_write(&p,2,(uint8_t)(2u*freq+1u)));
                    }
                }
            }
        }
    }
}

/* Acid800 STIMER preemption: the reset cancels IRQ on T+4 while an
 * already committed waveform edge can still clock on that same cycle. */
static void test_fast_irq_stimer_preemption(void)
{
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned timer=0;timer<3;++timer)
    for(unsigned remaining=1;remaining<=6;++remaining){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        unsigned ch=timer==0?0u:(timer==1?1u:3u),low=ch==3?2u:0u;
        uint8_t mask=(uint8_t)(1u<<timer),ctl=timer==0?0x40u:(timer==1?0x50u:0x28u);
        CHECK(atari8_pokey_write(&p,8,ctl));
        CHECK(atari8_pokey_write(&p,(uint8_t)(low*2u),8));
        CHECK(atari8_pokey_write(&p,(uint8_t)(ch*2u+1u),0xaf));
        CHECK(atari8_pokey_write(&p,14,mask));
        CHECK(atari8_pokey_write(&p,9,0));
        unsigned period=timer==0?12u:15u;
        atari8_pokey_step(&p,4u+period-remaining);
        CHECK(p.counter[ch]==remaining);
        CHECK(atari8_pokey_write(&p,14,0)&&atari8_pokey_write(&p,14,mask));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,remaining);
        CHECK((p.irq_pending&mask)==(remaining<4u?mask:0u));
        if(remaining==4u)CHECK(p.output[ch]==0u); /* waveform survives, IRQ does not */
        /* IRQEN acknowledgement still clears a surviving earlier edge. */
        CHECK(atari8_pokey_write(&p,14,0));check_irq(&p,0xff);
    }
}

static void test_irq_fast_and_linked(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, 0x40));
    CHECK(atari8_pokey_write(&p, 0, 9));
    CHECK(atari8_pokey_write(&p, 9, 0));
    CHECK(atari8_pokey_write(&p, 14, 1));
    atari8_pokey_step(&p, 12);
    check_irq(&p, 0xff);
    atari8_pokey_step(&p, 1);
    check_irq(&p, 0xfe);
    CHECK(atari8_pokey_write(&p, 8, 0x50));
    CHECK(!atari8_pokey_write(&p, 14, 0xff));
    check_irq(&p, 0xfe);
    CHECK(p.audctl == 0x50 && p.irq_enable == 1);
    CHECK(atari8_pokey_write(&p, 14, 0));
    CHECK(atari8_pokey_write(&p, 8, 0x78)); /* both linked, fast */
    CHECK(atari8_pokey_write(&p, 14, 1));
    CHECK(atari8_pokey_write(&p, 0, 1));
    CHECK(atari8_pokey_write(&p, 2, 1));
    CHECK(atari8_pokey_write(&p, 4, 2));
    CHECK(atari8_pokey_write(&p, 6, 1));
    CHECK(atari8_pokey_write(&p, 14, 6));
    CHECK(atari8_pokey_write(&p, 9, 0));
    atari8_pokey_step(&p, 263);
    check_irq(&p, 0xff);
    atari8_pokey_step(&p, 1);
    check_irq(&p, 0xfd);
    atari8_pokey_step(&p, 1);
    check_irq(&p, 0xf9);
    uint8_t v = 42;
    CHECK(atari8_pokey_read(&p, 0, &v) && v == 228);
    v = 42;
    CHECK(!atari8_pokey_read(&p, 16, &v));
    CHECK(v == 42);
    CHECK(!atari8_pokey_read(&p, 14, NULL));
}

/* Example $0140: two low pulses per high period. In fast mode the
 * low pulse precedes the high pulse by three modeled master cycles. */
static void test_linked_low(unsigned low, unsigned divider)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    uint8_t ctl = low == 0 ? 0x10 : 0x08;
    if (divider == 1)
        ctl |= low == 0 ? 0x40 : 0x20;
    if (divider == 114)
        ctl |= 1;
    CHECK(atari8_pokey_write(&p, 8, ctl));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low), 0x40));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 2), 1));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 1), 0xaf));
    CHECK(atari8_pokey_write(&p, (uint8_t)(2 * low + 3), 0xa7));
    CHECK(atari8_pokey_write(&p, 14, low == 0 ? 3 : 4));
    CHECK(atari8_pokey_write(&p, 9, 0));
    unsigned first = divider == 1 ? 68 : 65 * divider;
    unsigned gap = 256 * divider;
    unsigned lag = 3;
    uint8_t high_irq = low == 0 ? 2 : 4;
    for (unsigned period = 0; period < 3; ++period) {
        uint8_t high_before = p.output[low + 1];
        CHECK(p.output[low] == 1);
        atari8_pokey_step(&p, first - 1 - ((period && divider!=1) ? 3u : 0u));
        CHECK(p.output[low] == 1 && p.output[low + 1] == high_before);
        check_irq(&p, 0xff);
        atari8_pokey_step(&p, 1);
        CHECK(p.output[low] == 0 && p.output[low + 1] == high_before);
        check_irq(&p, low == 0 ? 0xfe : 0xff);
        atari8_pokey_step(&p, gap - 1);
        CHECK(p.output[low] == 0 && p.output[low + 1] == high_before);
        atari8_pokey_step(&p, 1);
        CHECK(p.output[low] == 1);
        if (lag) {
            CHECK(p.output[low + 1] == high_before);
            atari8_pokey_step(&p, lag);
        }
        CHECK(p.output[low + 1] != high_before);
        check_irq(&p, (uint8_t)~(high_irq | (low == 0 ? 1u : 0u)));
        CHECK(atari8_pokey_write(&p, 14, 0));
        CHECK(atari8_pokey_write(&p, 14, low == 0 ? 3 : 4));
    }
}

static void test_linked_filter(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p, 15, 0));
    atari8_pokey_step(&p, 64);
    CHECK(atari8_pokey_write(&p, 8, 0x0c));
    CHECK(atari8_pokey_write(&p, 0, 1));
    CHECK(atari8_pokey_write(&p, 1, 0xaf));
    CHECK(atari8_pokey_write(&p, 4, 2));
    CHECK(atari8_pokey_write(&p, 6, 1));
    CHECK(atari8_pokey_write(&p, 15, 3));
    CHECK(atari8_pokey_write(&p, 9, 0));
    /* Register-only Init/STIMER preamble checked independently against
     * C012294: the linked low borrow clocks filter 1 before its output,
     * sampling channel 1 on clock 80, not after the low waveform edge. */
    atari8_pokey_step(&p, 79);
    CHECK(atari8_pokey_level(&p) == 15);
    CHECK(p.filter_latch[0] == 1);
    atari8_pokey_step(&p, 1);
    CHECK(atari8_pokey_level(&p) == 0);
    CHECK(p.filter_latch[0] == 0);
    CHECK(atari8_pokey_write(&p, 8, 0x0e)); /* both filters with linked pair */
}

static uint8_t random_byte(const Atari8Pokey *p)
{
    uint8_t value = 0;
    CHECK(atari8_pokey_read(p, 10, &value));
    return value;
}

static void test_random(bool short_mode)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, short_mode ? 0x80 : 0));
    atari8_pokey_step(&p, 197);
    CHECK(atari8_pokey_write(&p, 15, 0));
    atari8_pokey_step(&p, 9);
    CHECK(random_byte(&p) == 255);
    atari8_pokey_step(&p, 9);
    CHECK(random_byte(&p) == 255);
    CHECK(p.poly[0] == 15u && p.poly[1] == 31u);
    CHECK(p.poly_shared == 255u);
    atari8_pokey_step(&p, 200);
    CHECK(random_byte(&p) == 255);
    CHECK(atari8_pokey_write(&p, 15, 3));
    /* A register write reaches the shared generator on the next clock. */
    for (unsigned i = 0; i < 4; ++i) {
        atari8_pokey_step(&p, 1);
        CHECK(random_byte(&p) == (255u >> i));
    }
    CHECK(!atari8_pokey_write(&p, 15, 0x0b));
    CHECK(p.skctl == 3);
}

static void test_random_scanline(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, 0x80));
    /* Find the unique 9-bit state whose visible byte is zero. */
    unsigned n = 0;
    while (random_byte(&p) != 0 && n++ < 511)
        atari8_pokey_step(&p, 1);
    CHECK(random_byte(&p) == 0);
    /* Independently documented 114-cycle sample progression. */
    static const uint8_t sequence[] = {0xdf, 0xee, 0x16, 0xb9};
    for (unsigned i = 0; i < sizeof(sequence); ++i) {
        atari8_pokey_step(&p, 114);
        CHECK(random_byte(&p) == sequence[i]);
    }
}

static void test_random_mode_switch(void)
{
    /* Reference samples from the independent c012294 model after a long
     * initialization, eight release clocks and another 100 clocks. */
    static const uint8_t expected[2][20]={
        {0x18,0x0c,0x86,0xc3,0x61,0xb0,0x58,0xac,0x56,0xab,0x55,0x2a,0x95,0xca,0xe5,0x72,0x39,0x9c,0x4e,0x27},
        {0x79,0xbc,0x5e,0x2f,0x97,0xcb,0xe5,0xf2,0x79,0xbc,0x5e,0xaf,0x57,0x2b,0x95,0xca,0x65,0xb2,0x59,0xac}
    };
    static const char *noise[2]={"11001111001010101100","11000010110000101011"};
    for (unsigned initial=0;initial<2;++initial) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,15,0));
        CHECK(atari8_pokey_write(&p,8,initial ? 0x80u : 0u));
        atari8_pokey_step(&p,50);
        CHECK(atari8_pokey_write(&p,15,3));
        atari8_pokey_step(&p,108);
        uint8_t before=random_byte(&p);
        CHECK(atari8_pokey_write(&p,8,initial ? 0u : 0x80u));
        CHECK(random_byte(&p)==before);
        for (unsigned i=0;i<20;++i) {
            CHECK(random_byte(&p)==expected[initial][i]);
            atari8_pokey_step(&p,1);
            CHECK((p.noise_history[2]&1u)==(unsigned)(noise[initial][i]-'0'));
        }
    }
    /* A different switching phase distinguishes the old and new feedback
     * paths; the reference values follow the same initialized timeline. */
    { static const uint8_t expected_edge[]={0x3c,0x9e,0xcf,0xe7,0xf3,0xf9,0xfc,0x7e};
      Atari8Pokey p;
      atari8_pokey_reset(&p,false);
      CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,50);
      CHECK(atari8_pokey_write(&p,15,3));
      atari8_pokey_step(&p,36); CHECK(atari8_pokey_write(&p,8,0x80));
      atari8_pokey_step(&p,256); CHECK(atari8_pokey_write(&p,8,0));
      for (unsigned i=0;i<sizeof(expected_edge);++i) {
          CHECK(random_byte(&p)==expected_edge[i]);
          atari8_pokey_step(&p,1);
      } }
}

static void test_skctl_clocks(unsigned divider)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_write(&p, 8, (uint8_t)(0x40 | (divider == 114))));
    CHECK(atari8_pokey_write(&p, 0, 0));
    CHECK(atari8_pokey_write(&p, 2, 0));
    CHECK(atari8_pokey_write(&p, 1, 0xaf));
    CHECK(atari8_pokey_write(&p, 3, 0xaf));
    CHECK(atari8_pokey_write(&p, 9, 0));
    CHECK(atari8_pokey_write(&p, 14, 3));
    CHECK(atari8_pokey_write(&p, 15, 0));
    atari8_pokey_step(&p, 4);
    CHECK(p.output[0] == 0 && p.output[1] == 1);
    check_irq(&p, 0xfe);
    atari8_pokey_step(&p, 400);
    CHECK(p.output[1] == 1 && p.counter[1] == 1);
    CHECK(atari8_pokey_write(&p, 15, 1));
    unsigned first = divider == 114 ? 84u : 25u;
    atari8_pokey_step(&p, first - 1);
    CHECK(p.output[1] == 1);
    atari8_pokey_step(&p, 1);
    CHECK(p.output[1] == 0);
    check_irq(&p, 0xfc);
    atari8_pokey_step(&p, divider);
    CHECK(p.output[1] == 1);
}

static void test_settled_init_batching(void)
{
    Atari8Pokey batched, single;
    /* Six clocks settle the 64 kHz divider; seven settle both. */
    atari8_pokey_reset(&batched,false);
    atari8_pokey_reset(&single,false);
    CHECK(atari8_pokey_write(&batched,15,0));
    CHECK(atari8_pokey_write(&single,15,0));
    atari8_pokey_step(&batched,6);
    atari8_pokey_step(&single,7);
    CHECK(atari8_pokey_write(&batched,15,3));
    CHECK(atari8_pokey_write(&single,15,3));
    CHECK(batched.phase28==3u && batched.phase114==30u);
    CHECK(single.phase28==3u && single.phase114==30u);
    atari8_pokey_reset(&batched,false);
    atari8_pokey_reset(&single,false);
    CHECK(atari8_pokey_write(&batched,15,0));
    CHECK(atari8_pokey_write(&single,15,0));
    atari8_pokey_step(&batched,32);
    for (unsigned i=0;i<32u;++i) atari8_pokey_step(&single,1);
    /* A repeated Init write does not restart the hold duration. */
    CHECK(atari8_pokey_write(&batched,15,0));
    CHECK(atari8_pokey_write(&single,15,0));
    atari8_pokey_step(&batched,32);
    for (unsigned i=0;i<32u;++i) atari8_pokey_step(&single,1);
    CHECK(atari8_pokey_write(&batched,15,3));
    CHECK(atari8_pokey_write(&single,15,3));
    for (unsigned tick=0;tick<200u;++tick) {
        atari8_pokey_step(&batched,1);
        atari8_pokey_step(&single,1);
        CHECK(batched.phase28==single.phase28 && batched.phase114==single.phase114);
        for (unsigned ch=0;ch<4u;++ch)
            CHECK(batched.output[ch]==single.output[ch] && batched.counter[ch]==single.counter[ch]);
    }
}

static void test_init_pending_pulse_batching(void)
{
    Atari8Pokey batched, single;
    atari8_pokey_reset(&batched,false);
    atari8_pokey_reset(&single,false);
    CHECK(atari8_pokey_write(&batched,1,0xaf));
    CHECK(atari8_pokey_write(&single,1,0xaf));
    atari8_pokey_step(&batched,23);
    atari8_pokey_step(&single,23);
    CHECK(atari8_pokey_write(&batched,15,0));
    CHECK(atari8_pokey_write(&single,15,0));
    /* The pending pulse is observable on clock five under Init. Its
     * representation may be a divider chain/queue instead of a countdown. */
    CHECK(batched.output[0]==0u&&single.output[0]==0u);
    atari8_pokey_step(&batched,5);
    for(unsigned i=0;i<5u;++i){
        atari8_pokey_step(&single,1);
        CHECK(single.output[0]==(i==4u));
    }
    CHECK(batched.output[0]==1u);
    CHECK(!memcmp(&batched,&single,sizeof batched));
}

static void test_headless_inputs(void)
{
    Atari8Pokey p;
    uint8_t v;
    atari8_pokey_reset(&p, false);
    CHECK(atari8_pokey_read(&p,8,&v) && v==0);
    CHECK(atari8_pokey_write(&p,8,0x40));
    CHECK(atari8_pokey_read(&p,8,&v) && v==0 && p.audctl==0x40);
    CHECK(atari8_pokey_write(&p,11,0));
    CHECK(atari8_pokey_read(&p,8,&v) && v==255);
    CHECK(atari8_pokey_read(&p,7,&v) && v==0);
    atari8_pokey_step(&p,114u*227u);
    CHECK(atari8_pokey_read(&p,8,&v) && v==255);
    CHECK(atari8_pokey_read(&p,0,&v) && v==227);
    atari8_pokey_step(&p,114);
    CHECK(atari8_pokey_read(&p,8,&v) && v==0);
    CHECK(atari8_pokey_read(&p,7,&v) && v==228);
    CHECK(atari8_pokey_write(&p,15,7));
    CHECK(atari8_pokey_write(&p,11,0));
    atari8_pokey_step(&p,227);
    CHECK(atari8_pokey_read(&p,8,&v) && v==255);
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_read(&p,8,&v) && v==0);
    CHECK(atari8_pokey_read(&p,9,&v) && v==255);
    CHECK(atari8_pokey_read(&p,15,&v) && v==255);
    CHECK(atari8_pokey_write(&p,10,0));
    CHECK(atari8_pokey_write(&p,13,0xa5) && p.serout==0xa5);
    CHECK(atari8_pokey_read(&p,13,&v) && v==0xff);
    CHECK(!atari8_pokey_write(&p,15,0x0b));
    CHECK(!atari8_pokey_read(&p,16,&v));
}

static void test_two_tone_break(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,0,4)); /* timer 1 period 5 ticks */
    CHECK(atari8_pokey_write(&p,2,2)); /* timer 2 period 3 ticks */
    CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,3,0xaf));
    CHECK(atari8_pokey_write(&p,15,0x8b));
    CHECK(atari8_pokey_write(&p,14,3));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,84);
    CHECK(p.counter[0]==5 && p.counter[1]==3);
    CHECK(p.output[0]==1 && p.output[1]==0);
    CHECK(p.irq_pending==2);
    atari8_pokey_step(&p,84);
    CHECK(p.counter[0]==5 && p.output[0]==1 && p.output[1]==1);
    CHECK(p.irq_pending==2);
    CHECK(atari8_pokey_write(&p,15,3));
    atari8_pokey_step(&p,140);
    CHECK(p.output[0]==0 && (p.irq_pending & 1u));
    CHECK(atari8_pokey_write(&p,15,0x20));
    CHECK(p.skctl==0x20);
    /* Init gates the divider heads. Old source pulses may finish; after
     * settling, observable timers and waveforms must remain held. Exact
     * entry/short-Init edges are independently covered by short-init goldens. */
    atari8_pokey_step(&p,64);
    Atari8Pokey held=p;
    atari8_pokey_step(&p,114);
    CHECK(!memcmp(p.counter,held.counter,sizeof p.counter));
    CHECK(!memcmp(p.output,held.output,sizeof p.output));
    CHECK(!memcmp(p.filter_latch,held.filter_latch,sizeof p.filter_latch));
    CHECK(p.irq_pending==held.irq_pending);
    uint8_t before_random,after_random;
    CHECK(atari8_pokey_read(&held,10,&before_random));
    CHECK(atari8_pokey_read(&p,10,&after_random)&&before_random==after_random);
    CHECK(!atari8_pokey_write(&p,15,0x33));
}

static void test_async_idle(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,5,0xaf));
    CHECK(atari8_pokey_write(&p,7,0xaf));
    CHECK(atari8_pokey_write(&p,14,5));
    CHECK(atari8_pokey_write(&p,9,0));
    CHECK(atari8_pokey_write(&p,15,0x96));
    atari8_pokey_step(&p,28);
    CHECK(p.output[0]==0 && p.output[2]==1 && p.output[3]==1);
    CHECK(p.irq_pending==1 && p.counter[2]==1 && p.counter[3]==1);
    CHECK(atari8_pokey_write(&p,15,3));
    atari8_pokey_step(&p,28);
    CHECK(p.output[0]==1 && p.output[2]==0 && p.output[3]==0);
    CHECK(p.irq_pending==5);
}
static void test_audctl_independent_channels(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    for (unsigned ch=0;ch<4;++ch) {
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),(uint8_t)(7u+ch)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
    }
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,123);
    for (unsigned bit=3;bit<=6;++bit) {
        uint32_t counters[4]; uint8_t outputs[4];
        for (unsigned ch=0;ch<4;++ch) { counters[ch]=p.counter[ch]; outputs[ch]=p.output[ch]; }
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(p.audctl^(1u<<bit))));
        unsigned independent=bit==3u || bit==5u ? 0u : 2u;
        for (unsigned ch=independent;ch<independent+2u;++ch)
            CHECK(p.counter[ch]==counters[ch] && p.output[ch]==outputs[ch]);
        atari8_pokey_step(&p,37);
    }
    /* Switching 64 kHz / 15 kHz changes the source, not timer state. */
    CHECK(atari8_pokey_write(&p,8,0));
    atari8_pokey_step(&p,123);
    uint32_t slow_counts[4]; uint8_t slow_outputs[4];
    for (unsigned ch=0;ch<4;++ch) {
        slow_counts[ch]=p.counter[ch]; slow_outputs[ch]=p.output[ch];
    }
    CHECK(atari8_pokey_write(&p,8,1));
    for (unsigned ch=0;ch<4;++ch)
        CHECK(p.counter[ch]==slow_counts[ch] && p.output[ch]==slow_outputs[ch]);
    /* The next audible edge is scheduled from the retained countdown. */
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,0,7) && atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,123);
    uint32_t remaining=p.counter[0], until=114u-p.phase114+114u*(remaining-1u);
    uint8_t level=p.output[0];
    CHECK(atari8_pokey_write(&p,8,1));
    atari8_pokey_step(&p,until-1u);
    CHECK(p.output[0]==level);
    atari8_pokey_step(&p,1);
    CHECK(p.output[0]!=(uint8_t)level);
    /* Both fast pairs keep running when only the slow base clock changes. */
    CHECK(atari8_pokey_write(&p,8,0x60));
    atari8_pokey_step(&p,37);
    uint32_t first=p.counter[0], third=p.counter[2];
    uint8_t first_output=p.output[0], third_output=p.output[2];
    CHECK(atari8_pokey_write(&p,8,0x61));
    CHECK(p.counter[0]==first && p.output[0]==first_output &&
          p.counter[2]==third && p.output[2]==third_output);
}

/* AUDCTL changes select timer routing without resetting audio latches.
 * STIMER remains a separate operation that resets those latches. */
/* Independent two-counter model at slow-clock boundaries. It intentionally
 * does not claim cycle-accurate borrow propagation between those edges. */
static void test_slow_linked_sequence(unsigned low, unsigned divider)
{
    Atari8Pokey p;
    unsigned count[2]={8,4}, freq[2]={7,3};
    uint8_t phase[2]={1,1};
    uint8_t base=(uint8_t)(divider==114u ? 1u : 0u);
    uint8_t link=(uint8_t)(low ? 8u : 16u);
    bool joined=false;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,base));
    for (unsigned ch=0;ch<2;++ch) {
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*(low+ch)),(uint8_t)freq[ch]));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*(low+ch)+1u),0xaf));
    }
    CHECK(atari8_pokey_write(&p,9,0));
    for (unsigned t=0;t<2048u;++t) {
        if (t%17u==0u) {
            unsigned ch=(t/17u)&1u;
            freq[ch]=(t*13u+5u)&31u;
            CHECK(atari8_pokey_write(&p,(uint8_t)(2u*(low+ch)),(uint8_t)freq[ch]));
        }
        if (t%11u==0u) {
            joined=!joined;
            CHECK(atari8_pokey_write(&p,8,(uint8_t)(base|(joined ? link : 0u))));
        }
        bool low_event=--count[0]==0u;
        if (low_event) {
            phase[0]^=1u;
            count[0]=joined ? 256u : freq[0]+1u;
        }
        bool high_event=(!joined || low_event) && --count[1]==0u;
        if (high_event) {
            phase[1]^=1u;
            count[1]=freq[1]+1u;
            if (joined) count[0]=freq[0]+1u;
        }
        atari8_pokey_step(&p,divider);
        CHECK(p.output[low]==phase[0] && p.output[low+1u]==(uint8_t)(phase[1]^(high_event && joined)));
        CHECK(p.counter[low]==count[0]);
        CHECK(p.counter[low+1u]==(joined ? (count[1]-1u)*256u+count[0] : count[1]));
    }
}

static void test_slow_linked_transition(unsigned low, unsigned divider)
{
    Atari8Pokey p;
    uint8_t base=(uint8_t)(divider==114u ? 1u : 0u);
    uint8_t link=(uint8_t)(low ? 8u : 16u);
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,base));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),6));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+2u),2));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+3u),0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,divider);
    CHECK(p.counter[low]==6u && p.counter[low+1u]==2u);
    uint8_t high_phase=p.output[low+1u];
    CHECK(atari8_pokey_write(&p,8,(uint8_t)(base|link)));
    CHECK(p.counter[low]==6u && p.counter[low+1u]==262u);
    atari8_pokey_step(&p,100u*divider);
    CHECK(p.counter[low]==162u && p.counter[low+1u]==162u);
    CHECK(p.output[low+1u]==high_phase);
    CHECK(atari8_pokey_write(&p,8,base));
    CHECK(p.counter[low]==162u && p.counter[low+1u]==1u);
    atari8_pokey_step(&p,divider-1u);
    CHECK(p.output[low+1u]==high_phase);
    atari8_pokey_step(&p,1);
    CHECK(p.output[low+1u]!=(uint8_t)high_phase);
}

static void test_linked_transition_output(void)
{
    static const uint8_t transitions[][2]={
        {0x00,0x10}, {0x10,0x00}, {0x10,0x50}, {0x50,0x10},
        {0x00,0x08}, {0x08,0x00}, {0x08,0x28}, {0x28,0x08}
    };
    for (unsigned i=0;i<sizeof(transitions)/sizeof(transitions[0]);++i) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,transitions[i][0]));
        for (unsigned ch=0;ch<4;++ch) {
            CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
            p.output[ch]=(uint8_t)(ch&1u);
        }
        CHECK(atari8_pokey_write(&p,8,transitions[i][1]));
        for (unsigned ch=0;ch<4;++ch) CHECK(p.output[ch]==(ch&1u));
        CHECK(atari8_pokey_write(&p,9,0));
        for (unsigned ch=0;ch<4;++ch) CHECK(p.output[ch]==1u);
    }
}

static void test_fast_borrow_slow_edge(unsigned ch)
{
    for (unsigned experimental=0;experimental<2;++experimental)
    for (unsigned slow=0;slow<2;++slow)
    for (unsigned distance=1;distance<=4;++distance) {
        Atari8Pokey p;
        unsigned period=slow ? 114u : 28u;
        unsigned tick=experimental ? 3u : 0u;
        uint8_t fast=(uint8_t)((ch ? 0x20u : 0x40u)|slow);
        atari8_pokey_reset(&p,false);
        p.experimental_slow_irq=experimental!=0;
        CHECK(atari8_pokey_write(&p,8,fast));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,11);
        CHECK(p.counter[ch]==1u);
        unsigned before=(tick+period-distance-1u)%period;
        if (slow) p.phase114=before; else p.phase28=before;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==9u);
        atari8_pokey_step(&p,distance);
        CHECK(p.counter[ch]==(distance<=3u ? 9u : 8u));
        CHECK(!p.borrow_skip_slow[ch]);
    }
    /* A later reset or clock change must not leave the old edge masked. */
    for (unsigned action=0;action<4;++action) {
        Atari8Pokey p;
        uint8_t fast=ch ? 0x20u : 0x40u;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,fast));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,11);
        p.phase28=26u;
        CHECK(atari8_pokey_write(&p,8,0));
        atari8_pokey_step(&p,1);
        CHECK(p.borrow_skip_slow[ch]);
        if (action==0) CHECK(atari8_pokey_write(&p,9,0));
        if (action==1) CHECK(atari8_pokey_write(&p,8,fast));
        if (action==2) CHECK(atari8_pokey_write(&p,8,1));
        if(action==3){
            uint32_t counter=p.counter[ch];uint8_t output=p.output[ch];
            CHECK(atari8_pokey_write(&p,15,0));
            /* Init must retain the mask until the committed source pulse
             * arrives next clock; it must not decrement this reloaded timer. */
            atari8_pokey_step(&p,1);
            CHECK(p.counter[ch]==counter&&p.output[ch]==output);
        }
        CHECK(!p.borrow_skip_slow[ch]);
    }
}

static void test_clock_switch_phase(unsigned ch)
{
    for (unsigned experimental=0;experimental<2;++experimental)
    for (unsigned slow=0;slow<2;++slow)
    for (unsigned distance=0;distance<=5;++distance) {
        Atari8Pokey p;
        unsigned period=slow ? 114u : 28u;
        unsigned edge=experimental ? 3u : 0u;
        unsigned phase=(edge+period-distance)%period;
        unsigned adjustment=distance>0u && distance<=4u ? 3u : 4u;
        uint8_t fast=(uint8_t)((ch ? 0x20u : 0x40u)|slow);
        atari8_pokey_reset(&p,false);
        p.experimental_slow_irq=experimental!=0;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
        CHECK(atari8_pokey_write(&p,9,0));
        if (slow) p.phase114=phase; else p.phase28=phase;
        CHECK(atari8_pokey_write(&p,8,fast));
        CHECK(p.counter[ch]==9u+adjustment);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        CHECK(p.counter[ch]==9u);

        if (distance>0u && distance<=4u) {
            atari8_pokey_step(&p,1);
            p.counter[ch]=1;
            if (slow) p.phase114=phase; else p.phase28=phase;
            uint8_t output=p.output[ch];
            CHECK(atari8_pokey_write(&p,8,fast));
            CHECK(p.fast_borrow[ch]==distance);
            atari8_pokey_step(&p,distance);
            CHECK(!p.fast_borrow[ch] && p.output[ch]!=(uint8_t)output);
            CHECK(p.counter[ch]==12u);
            CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
            p.counter[ch]=1;
            p.borrow_skip_slow[ch]=true;
            if (slow) p.phase114=phase; else p.phase28=phase;
            CHECK(atari8_pokey_write(&p,8,fast));
            CHECK(!p.fast_borrow[ch] && p.counter[ch]==5u);
            CHECK(!p.borrow_skip_slow[ch]);
        }
    }
}

static void test_stimer_canceled_borrow_switch(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u;
    for (unsigned pending=0;pending<2;++pending) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,fast));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
        p.counter[ch]=5u;
        if (pending) atari8_pokey_step(&p,1);
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,1);
        CHECK(p.stimer_fast_pending[ch]==(pending!=0));
        CHECK(atari8_pokey_write(&p,8,0));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,1);
        uint8_t before=p.output[ch];
        atari8_pokey_step(&p,p.fast_borrow[ch]);
        CHECK(p.output[ch]==(uint8_t)(before^(pending ? 1u : 0u)));
    }
}

static void test_join_pending_slow_high(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned d=2;d<=4u;++d) {
        Atari8Pokey p;
        unsigned period=slow ? 114u : 28u;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),17));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xaf));
        p.counter[ch]=10u; p.counter[ch+1]=1u;
        if (slow) p.phase114=period-d; else p.phase28=period-d;
        uint8_t before=p.output[ch+1];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch]==10u && p.counter[ch+1]==d);
        atari8_pokey_step(&p,d-1u);
        CHECK(p.output[ch+1]==before);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1]!=(uint8_t)before && p.counter[ch]==21u);
    }
}

static void test_join_last_slow_clock(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xaf));
        p.counter[ch]=10u; p.counter[ch+1]=1u;
        p.previous_audf[ch+1]=2u;
        if (slow) p.phase114=113u; else p.phase28=27u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),3u));
        uint8_t before=p.output[ch+1];
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1]!=(uint8_t)before);
        CHECK(p.counter[ch]==9u && p.counter[ch+1]==524u);
        CHECK(!p.join_preserve_low[ch+1]);
    }
}

static void test_join_stimer_preserves_low_event(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),1u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=4u; p.counter[ch+1]=1u;
        p.stimer_fast_pending[ch]=true;
        if (slow) p.phase114=111u; else p.phase28=25u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,3);
        CHECK(p.output[ch]==1u && p.deferred_join_event[ch]==1u);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]==0u && !p.deferred_join_event[ch]);
    }
}

static void test_join_stimer_waveform_reset_priority(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),1u));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
    p.counter[ch]=3u; p.counter[ch+1]=1u;
    p.stimer_fast_pending[ch]=true; p.phase28=26u;
    CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|join)));
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,1);
    atari8_pokey_step(&p,1);
    CHECK(p.output[ch]==1u && !p.deferred_join_event[ch]);
}

static void test_fast_join_preserves_phase(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        p.counter[ch]=20u; p.counter[ch+1]=3u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch]==20u && p.counter[ch+1]==535u);
        atari8_pokey_step(&p,7);
        CHECK(p.counter[ch]==13u && p.counter[ch+1]==528u);
    }
}

static void test_fast_unjoin_preserves_phase(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        p.counter[ch]=20u; p.counter[ch+1]=535u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.counter[ch]==20u && p.counter[ch+1]==3u);
        atari8_pokey_step(&p,7);
        CHECK(p.counter[ch]==13u && p.counter[ch+1]==3u);
    }
}

static void test_fast_unjoin_masks_slow_edge(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned d=1;d<=4u;++d) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        p.counter[ch]=20u; p.counter[ch+1]=535u;
        if (slow) p.phase114=114u-d; else p.phase28=28u-d;
        /* This test injects a settled phase rather than running the mux. */
        p.mux_active=0; p.mux_pipeline=0;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.counter[ch]==20u && p.counter[ch+1]==3u && p.borrow_skip_slow[ch+1]);
        atari8_pokey_step(&p,d);
        CHECK(p.counter[ch]==20u-d && p.counter[ch+1]==3u && !p.borrow_skip_slow[ch+1]);
    }
}

static void test_fast_unjoin_pending_low(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned left=2;left<=4u;++left) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),9u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        p.counter[ch]=left; p.counter[ch+1]=512u+left+3u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t before=p.output[ch];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.counter[ch]==left && p.counter[ch+1]==3u);
        atari8_pokey_step(&p,left);
        CHECK(p.output[ch]!=(uint8_t)before && p.counter[ch]==13u);
    }
}

static void test_fast_unjoin_last_low_event(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),1u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        CHECK(atari8_pokey_write(&p,14,ch ? 4u : 2u));
        p.counter[ch]=1u; p.counter[ch+1]=4u;
        if (slow) p.phase114=109u; else p.phase28=23u;
        uint8_t before=p.output[ch+1];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==256u && p.counter[ch+1]==2u);
        atari8_pokey_step(&p,3);
        CHECK(p.output[ch+1]!=(uint8_t)before);
        CHECK(p.irq_pending & (ch ? 4u : 2u));
    }
}

static void test_fast_unjoin_pending_high(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=256u; p.counter[ch+1u]=3u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t low=p.output[ch], high=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==255u && p.output[ch]==low && p.output[ch+1u]==high);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),3u));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch+1u]==4u && p.output[ch+1u]==high);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]==low && p.output[ch+1u]!=(uint8_t)high);
    }
}

static void test_fast_rapid_unjoin_pending_high(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=14u; p.counter[ch+1u]=1u;
        if (slow) p.phase114=111u; else p.phase28=25u;
        uint8_t low=p.output[ch], high=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        atari8_pokey_step(&p,1);
        CHECK(p.join_pending_borrow[ch+1u] && p.counter[ch]==13u);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(!p.join_pending_borrow[ch+1u] && p.counter[ch]==13u);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch]==low && p.output[ch+1u]!=(uint8_t)high);
        CHECK(p.counter[ch]==11u);
    }
}

static void test_fast_rejoin_pending_high(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=256u; p.counter[ch+1u]=3u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t high=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.unjoin_capture_high[ch+1u] && p.unjoin_delayed_high[ch+1u]==2u);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(!p.unjoin_capture_high[ch+1u] && !p.unjoin_delayed_high[ch+1u]);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1u]==high && p.counter[ch+1u]==1u);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),11u));
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1u]!=(uint8_t)high && p.counter[ch]==4u);
    }
}

static void test_fast_unjoin_overlapping_events(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned high_left=1u;high_left<=2u;++high_left) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.phase28=25u; p.counter[ch]=1u; p.counter[ch+1u]=high_left;
        p.join_pending_borrow[ch+1u]=true;
        p.fast_reload_capture[ch+1u]=11u;
        p.fast_reload_valid[ch+1u]=(high_left==1u);
        uint8_t low=p.output[ch], high=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,fast));
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]!=(uint8_t)low);
        CHECK(p.counter[ch]==(high_left==1u ? 15u : 256u));
        if (high_left==2u) {
            CHECK(p.output[ch+1u]==high);
            atari8_pokey_step(&p,1);
        }
        CHECK(p.output[ch+1u]!=(uint8_t)high);
    }
}

static void test_fast_rejoin_after_low_event(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),11u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1u]=4u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t low=p.output[ch], high=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]!=(uint8_t)low && p.unjoin_delayed_high[ch+1u]==3u);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(!p.unjoin_delayed_high[ch+1u] && p.counter[ch+1u]==3u);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch+1u]==high);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1u]!=(uint8_t)high && p.counter[ch]==15u);
    }
}

static void test_stimer_captured_join_mode(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned old_fast=0;old_fast<2u;++old_fast)
    for (unsigned new_fast=0;new_fast<2u;++new_fast)
    for (unsigned unjoin=0;unjoin<2u;++unjoin) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)((old_fast ? fast : 0u)|(unjoin ? join : 0u))));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),255u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),255u));
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,3);
        CHECK(p.stimer_delay==1u);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),2u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),3u));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)((new_fast ? fast : 0u)|(unjoin ? 0u : join))));
        CHECK(p.stimer_reload[ch]==255u+(new_fast ? 4u : 1u));
        CHECK(p.stimer_reload[ch+1u]==(unjoin ? 256u : 65535u+(new_fast ? 7u : 1u)));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==p.stimer_reload[ch] && p.counter[ch+1u]==p.stimer_reload[ch+1u]);
    }
}

static void test_join_last_low_during_high_borrow(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),132u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        p.previous_audf[ch]=132u; p.counter[ch]=1u; p.counter[ch+1u]=1u;
        if (slow) p.phase114=110u; else p.phase28=24u;
        uint8_t low=p.output[ch];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch]!=(uint8_t)low && p.counter[ch]==135u);
        CHECK(p.join_pending_borrow[ch+1u]);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==134u && p.output[ch]!=(uint8_t)low);
    }
}

static void test_join_high_count_during_slow_edge(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned high=2u;high<=5u;high+=3u) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=67u; p.counter[ch+1u]=high;
        if (slow) p.phase114=110u; else p.phase28=24u;
        uint8_t low=p.output[ch], hi=p.output[ch+1u];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch+1u]==(high-2u)*256u+70u);
        atari8_pokey_step(&p,67u);
        CHECK(p.output[ch]!=(uint8_t)low && p.output[ch+1u]==hi);
        atari8_pokey_step(&p,(high-2u)*256u+3u);
        CHECK(p.output[ch+1u]!=(uint8_t)hi);
    }
}

static void test_join_high_count_last_low(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1u]=5u; p.previous_audf[ch]=194u;
        if (slow) p.phase114=111u; else p.phase28=25u;
        uint8_t low=p.output[ch];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),200u));
        CHECK(p.counter[ch+1u]==970u);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]!=(uint8_t)low && p.counter[ch]==198u && p.counter[ch+1u]==969u);
    }
}

static void test_unjoin_captures_pending_high_frequency(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1u]=4u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.unjoin_delayed_high[ch+1u]==3u);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),3u));
        atari8_pokey_step(&p,2);
        CHECK(!p.unjoin_capture_high[ch+1u] && p.counter[ch+1u]==4u);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),5u));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch+1u]==4u);
    }
}

static void test_stimer_pending_event_across_mode_changes(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
    p.counter[ch]=4u; p.stimer_fast_pending[ch]=true;
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,1);
    CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|join)));
    CHECK(p.deferred_join_event[ch]==3u && p.deferred_preserve_reset[ch]);
    atari8_pokey_step(&p,2);
    CHECK(p.deferred_join_event[ch]==1u && p.output[ch]==1u);
    CHECK(atari8_pokey_write(&p,8,fast));
    atari8_pokey_step(&p,1);
    CHECK(p.output[ch]==0u && !p.deferred_join_event[ch] && !p.deferred_preserve_reset[ch]);

    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
    p.counter[ch]=2u; p.stimer_fast_pending[ch]=true;
    CHECK(atari8_pokey_write(&p,9,0));
    CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|join)));
    atari8_pokey_step(&p,2);
    /* The event was committed before STIMER and clocks after its latch reset. */
    CHECK(p.output[ch]==0u && !p.deferred_preserve_reset[ch]);
}

static void test_stimer_pending_slow_high_join(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=3u; p.counter[ch+1u]=1u; p.stimer_fast_pending[ch]=true;
        if (slow) p.phase114=111u; else p.phase28=25u;
        CHECK(atari8_pokey_write(&p,9,0));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.unjoin_delayed_high[ch+1u]==3u && p.stimer_pair_mode_change[ch/2u]);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch+1u]==1u);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1u]==0u);

        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        p.counter[ch]=4u; p.counter[ch+1u]=7u; p.stimer_fast_pending[ch]=true;
        if (slow) p.phase114=109u; else p.phase28=23u;
        CHECK(atari8_pokey_write(&p,9,0));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,2);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(!p.unjoin_delayed_high[ch+1u]);
    }
}

static void test_stimer_unjoin_pending_high(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned rejoin=0;rejoin<2u;++rejoin) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1u]=4u;
        p.stimer_fast_pending[ch]=p.stimer_fast_pending[ch+1u]=true;
        if (slow) p.phase114=113u; else p.phase28=27u;
        CHECK(atari8_pokey_write(&p,9,0));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.unjoin_delayed_high[ch+1u]==4u && p.stimer_high_from_linked[ch/2u]);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch+1u]==1u && p.unjoin_delayed_high[ch+1u]==2u);
        if (rejoin) CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch+1u]==0u && !p.unjoin_delayed_high[ch+1u]);
        CHECK(!p.stimer_high_from_linked[ch/2u]);
    }
}

static void test_stimer_slow_high_double_toggle(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned freq=0;freq<2u;++freq) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),(uint8_t)freq));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=3u; p.counter[ch+1u]=1u; p.stimer_fast_pending[ch]=true;
        if (slow) p.phase114=111u; else p.phase28=25u;
        CHECK(atari8_pokey_write(&p,9,0));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch+1u]==1u && p.unjoin_delayed_high[ch+1u]==1u);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.unjoin_delayed_high[ch+1u]==1u && p.borrow_skip_slow[ch+1u]);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1u]==0u && !p.unjoin_delayed_high[ch+1u]);
    }
}

static void test_repeated_stimer_slow_edge(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned distance=2u;distance<=3u;++distance) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch+1u]=1u;
        if (slow) p.phase114=114u-distance-2u; else p.phase28=28u-distance-2u;
        /* The phase is injected directly, so discard the old mux history. */
        p.mux_active=0; p.mux_pipeline=0;
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,2);
        CHECK(p.stimer_delay==2u);
        CHECK(atari8_pokey_write(&p,9,0));
        CHECK(p.borrow_skip_slow[ch+1u]==(distance==3u));
        atari8_pokey_step(&p,distance);
        CHECK(p.output[ch+1u]==(distance==3u ? 1u : 0u));
    }
}

static void test_fast_join_pending_low(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned left=2;left<=4u;++left) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        p.counter[ch]=left; p.counter[ch+1]=3u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t before=p.output[ch];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch]==left && p.counter[ch+1]==512u+left+3u);
        atari8_pokey_step(&p,left);
        CHECK(p.output[ch]!=(uint8_t)before && p.counter[ch]==256u);
        CHECK(p.counter[ch+1]==515u);
    }
}

static void test_fast_join_last_low(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1]=4u;
        p.previous_audf[ch]=11u;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t low=p.output[ch], high=p.output[ch+1];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),18u));
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]!=(uint8_t)low && p.output[ch+1]==high);
        atari8_pokey_step(&p,14);
        CHECK(p.output[ch]!=(uint8_t)low && p.output[ch+1]==high);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch]==low && p.output[ch+1]==high);
        atari8_pokey_step(&p,770);
        CHECK(p.output[ch+1]==high);
        atari8_pokey_step(&p,1);
        CHECK(p.output[ch+1]!=(uint8_t)high);
    }
}

static void test_join_overlapping_timer_borrows(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=2u; p.counter[ch+1]=1u;
        if (slow) p.phase114=112u; else p.phase28=26u;
        uint8_t low=p.output[ch], high=p.output[ch+1];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch]==2u && p.counter[ch+1]==2u);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch]!=(uint8_t)low && p.output[ch+1]!=(uint8_t)high);
    }
}

static void test_join_simultaneous_borrows(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        p.counter[ch]=1u; p.counter[ch+1]=1u;
        p.previous_audf[ch]=9u; p.previous_audf[ch+1]=2u;
        if (slow) p.phase114=113u; else p.phase28=27u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),11u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+2u),3u));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==13u && p.counter[ch+1]==528u);
    }
}

static void test_join_delayed_stimer_overlap(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),1u));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xafu));
        p.previous_audf[ch]=1u; p.counter[ch]=1u; p.counter[ch+1]=1u;
        if (slow) p.phase114=110u; else p.phase28=24u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        atari8_pokey_step(&p,2);
        CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,2);
        CHECK(p.deferred_join_event[ch]==2u);
        atari8_pokey_step(&p,2);
        CHECK(p.output[ch]==0u && !p.deferred_join_event[ch]);
    }
}

static void test_fast_rejoin_masked_edge(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        p.counter[ch]=20u; p.counter[ch+1]=535u;
        if (slow) p.phase114=110u; else p.phase28=24u;
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        CHECK(p.borrow_skip_slow[ch+1]);
        atari8_pokey_step(&p,1);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(p.counter[ch]==19u && p.counter[ch+1]==534u);
        CHECK(!p.borrow_skip_slow[ch+1]);
    }
}

static void test_unjoin_high_finish(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow|join)));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+3u),0xafu));
        CHECK(atari8_pokey_write(&p,14,ch ? 4u : 2u));
        p.counter[ch]=254u; p.counter[ch+1]=1u;
        p.fast_reload_capture[ch+1]=66u; p.fast_reload_high[ch+1]=2u;
        p.fast_reload_valid[ch+1]=true;
        if (slow) p.phase114=90u; else p.phase28=10u;
        uint8_t before=p.output[ch+1];
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(fast|slow)));
        atari8_pokey_step(&p,1);
        CHECK(p.counter[ch]==70u && p.counter[ch+1]==3u);
        CHECK(p.output[ch+1]!=(uint8_t)before && (p.irq_pending&(ch ? 4u : 2u)));
    }
}

static void test_fast_clock_transitions(unsigned ch)
{
    const uint8_t fast=ch ? 0x20u : 0x40u;
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,300);
    uint32_t remaining=p.counter[ch]; uint8_t phase=p.output[ch];
    CHECK(phase==0);
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(p.counter[ch]==remaining+4u && p.output[ch]==phase);
    atari8_pokey_step(&p,remaining+3u);
    CHECK(p.output[ch]==phase);
    atari8_pokey_step(&p,1);
    CHECK(p.output[ch]!=(uint8_t)phase);

    /* A switch before underflow retains the timer's actual remaining count. */
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,5);
    phase=p.output[ch];
    CHECK(p.counter[ch]==7u && atari8_pokey_write(&p,8,0));
    CHECK(p.counter[ch]==3u && p.output[ch]==phase && !p.fast_borrow[ch]);
    uint32_t until=28u-p.phase28+28u*2u;
    atari8_pokey_step(&p,until-1u);
    CHECK(p.output[ch]==phase);
    atari8_pokey_step(&p,1);
    CHECK(p.output[ch]!=(uint8_t)phase);

    /* The four master-clock borrow phases complete after switching to slow,
     * including when fast clock is selected again before completion. */
    for (unsigned pending=1;pending<=4;++pending) {
        for (unsigned switch_back=0;switch_back<=1;++switch_back) {
            atari8_pokey_reset(&p,false);
            CHECK(atari8_pokey_write(&p,8,fast));
            CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
            CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
            CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,12u-pending);
            phase=p.output[ch];
            CHECK(p.counter[ch]==pending && atari8_pokey_write(&p,8,0));
            CHECK(p.fast_borrow[ch]==pending && p.output[ch]==phase);
            if (switch_back) CHECK(atari8_pokey_write(&p,8,fast));
            atari8_pokey_step(&p,pending-1u);
            CHECK(p.output[ch]==phase);
            atari8_pokey_step(&p,1);
            CHECK(p.output[ch]!=(uint8_t)phase && !p.fast_borrow[ch]);
            CHECK(p.counter[ch]==(switch_back ? 12u : 9u));
        }
    }
    /* A write on the output-event clock misses the borrow's reload. */
    for (unsigned pending=1;pending<=4;++pending) {
        for (unsigned offset=0;offset<=pending;++offset) {
            for (unsigned switch_back=0;switch_back<=1;++switch_back) {
                atari8_pokey_reset(&p,false);
                CHECK(atari8_pokey_write(&p,8,fast));
                CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
                CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
                CHECK(atari8_pokey_write(&p,9,0));
                atari8_pokey_step(&p,12u-pending);
                CHECK(atari8_pokey_write(&p,8,0));
                if (switch_back) CHECK(atari8_pokey_write(&p,8,fast));
                phase=p.output[ch];
                atari8_pokey_step(&p,offset);
                CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),17));
                atari8_pokey_step(&p,pending-offset);
                CHECK(!p.fast_borrow[ch] && p.output[ch]!=(uint8_t)phase);
                CHECK(p.counter[ch]==(offset+1u<pending ? 18u : 9u)
                                      +(switch_back ? 3u : 0u));
            }
        }
    }
    /* STIMER cancels an in-flight borrow and restarts the selected clock. */
    atari8_pokey_reset(&p,false);
    CHECK(atari8_pokey_write(&p,8,fast));
    CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),8));
    CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,10);
    CHECK(atari8_pokey_write(&p,8,0) && p.fast_borrow[ch]==2);
    CHECK(atari8_pokey_write(&p,9,0) && !p.fast_borrow[ch] && p.counter[ch]==9);
    if (!ch) {
        /* Two-tone timer 2 reset also cancels timer 1's pending borrow. */
        atari8_pokey_reset(&p,false);
        CHECK(atari8_pokey_write(&p,15,0x8b));
        CHECK(atari8_pokey_write(&p,8,fast));
        CHECK(atari8_pokey_write(&p,0,8) && atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,10);
        CHECK(atari8_pokey_write(&p,8,0) && p.fast_borrow[0]==2);
        p.phase28=27; p.counter[1]=1;
        atari8_pokey_step(&p,1);
        CHECK(!p.fast_borrow[0] && p.counter[0]==9);
    }
}

/* A selected old edge remains in flight, whereas an imminent edge of the
 * new source has not entered the selector. Expected masks come from the
 * cycle-by-cycle reference comparison, not from the mux queue fields. */
static void test_slow_selector_pending_edge(void)
{
    for (unsigned slow=0;slow<2u;++slow) {
        Atari8Pokey p;
        unsigned mask=0;
        atari8_pokey_reset(&p,false); p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,50);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        CHECK(atari8_pokey_write(&p,1,0xaf));
        CHECK(atari8_pokey_write(&p,15,3)); CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,1000);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(slow^1u)));
        uint8_t previous=p.output[0];
        for (unsigned t=0;t<16u;++t) {
            atari8_pokey_step(&p,1);
            if (previous!=p.output[0]) mask|=1u<<t;
            previous=p.output[0];
        }
        CHECK(mask==(slow ? 0u : 0x10u));
    }
}

static void test_slow_selector_settled_init(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,50);
    CHECK(atari8_pokey_write(&p,0,1)); CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,15,3)); CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,1028);
    CHECK(atari8_pokey_write(&p,8,1)); CHECK(atari8_pokey_write(&p,15,0));
    atari8_pokey_step(&p,7);
    CHECK(atari8_pokey_write(&p,15,3));
    atari8_pokey_step(&p,83); CHECK(p.output[0]==1u);
    atari8_pokey_step(&p,1); CHECK(p.output[0]==0u);
}

static void test_short_init_15khz_phase(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,50);
    CHECK(atari8_pokey_write(&p,8,1)); CHECK(atari8_pokey_write(&p,0,1));
    CHECK(atari8_pokey_write(&p,1,0xaf)); CHECK(atari8_pokey_write(&p,15,3));
    CHECK(atari8_pokey_write(&p,9,0)); atari8_pokey_step(&p,1000);
    CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,5);
    CHECK(atari8_pokey_write(&p,15,3));
    atari8_pokey_step(&p,85); CHECK(p.output[0]==1u);
    atari8_pokey_step(&p,1); CHECK(p.output[0]==0u);
}

static void test_selector_revert_on_init(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.experimental_stimer=true;
    CHECK(atari8_pokey_write(&p,15,0)); atari8_pokey_step(&p,50);
    CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,15,3)); CHECK(atari8_pokey_write(&p,9,0));
    atari8_pokey_step(&p,1560); CHECK(p.output[0]==0u);
    CHECK(atari8_pokey_write(&p,8,1)); CHECK(atari8_pokey_write(&p,15,0));
    CHECK(atari8_pokey_write(&p,8,0)); atari8_pokey_step(&p,5);
    CHECK(p.output[0]==0u);
}

static void test_rmt_reset_silent_noise_phase(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false);
    /* Match the slow-divider phase of the reference's settled release. */
    p.phase28=3u; p.phase114=30u;
    atari8_pokey_step(&p,25);
    /* The silent first channel must not latch the next noise bit early. */
    CHECK(p.output[0]==0u);
}

static void test_rmt_reset_fast_join(void)
{
    for (unsigned pair=0;pair<2u;++pair) {
        Atari8Pokey p; unsigned low=2u*pair;
        atari8_pokey_reset(&p,false);
        p.phase28=3u; p.phase114=30u;
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+3u),0xaf));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(pair ? 0x28u : 0x50u)));
        atari8_pokey_step(&p,4); CHECK(p.output[low]==0u && p.output[low+1u]==0u);
        atari8_pokey_step(&p,1); CHECK(p.output[low]==1u && p.output[low+1u]==0u);
        atari8_pokey_step(&p,3); CHECK(p.output[low]==1u && p.output[low+1u]==1u);
    }
}

static void test_rmt_staggered_fast_join(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.phase28=3u; p.phase114=30u;
    atari8_pokey_step(&p,41); CHECK(atari8_pokey_write(&p,1,0xaf));
    atari8_pokey_step(&p,16); CHECK(atari8_pokey_write(&p,3,0xaf));
    atari8_pokey_step(&p,36); CHECK(p.output[0]==0u && p.output[1]==0u);
    CHECK(atari8_pokey_write(&p,8,0x50));
    atari8_pokey_step(&p,4); CHECK(p.output[0]==0u && p.output[1]==0u);
    atari8_pokey_step(&p,1); CHECK(p.output[0]==1u && p.output[1]==0u);
    atari8_pokey_step(&p,3); CHECK(p.output[0]==1u && p.output[1]==1u);
}

static void test_fast_join_pending_filter(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.phase28=3u; p.phase114=30u;
    CHECK(atari8_pokey_write(&p,2,7)); CHECK(atari8_pokey_write(&p,3,0xaf));
    CHECK(atari8_pokey_write(&p,8,2));
    CHECK(atari8_pokey_write(&p,5,0x0f)); CHECK(atari8_pokey_write(&p,7,0x0f));
    atari8_pokey_step(&p,1171);
    CHECK(p.phase28==26u && p.output[1]==0u && p.filter_latch[1]==1u);
    CHECK(atari8_pokey_write(&p,8,0x2a));
    CHECK(p.filter_latch[1]==1u);
    atari8_pokey_step(&p,1);
    CHECK(p.filter_latch[1]==0u);
}

static void test_fast_join_counted_slow_pulse(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.phase28=3u; p.phase114=30u;
    CHECK(atari8_pokey_write(&p,0,7)); CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,2,1)); CHECK(atari8_pokey_write(&p,3,0xaf));
    atari8_pokey_step(&p,1001);
    CHECK(p.output[0]==1u && p.output[1]==0u);
    CHECK(atari8_pokey_write(&p,8,0x50));
    atari8_pokey_step(&p,8); CHECK(p.output[0]==1u && p.output[1]==0u);
    atari8_pokey_step(&p,1); CHECK(p.output[0]==0u && p.output[1]==0u);
    atari8_pokey_step(&p,3); CHECK(p.output[0]==0u && p.output[1]==1u);
}

static void test_fast_join_last_slow_pulse(void)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p,false); p.phase28=3u; p.phase114=30u;
    CHECK(atari8_pokey_write(&p,0,0)); CHECK(atari8_pokey_write(&p,1,0xaf));
    CHECK(atari8_pokey_write(&p,2,1)); CHECK(atari8_pokey_write(&p,3,0xaf));
    atari8_pokey_step(&p,1032);
    CHECK(p.phase28==27u && p.output[0]==0u && p.output[1]==0u);
    CHECK(atari8_pokey_write(&p,8,0x50));
    atari8_pokey_step(&p,1); CHECK(p.output[0]==1u && p.output[1]==1u);
    atari8_pokey_step(&p,4); CHECK(p.output[0]==0u && p.output[1]==1u);
}

/* Filter 2 connects channels 2 and 4. An independent channel 1 clock
 * change must leave its source, clock and sample sequence unchanged. */
static void test_filter_second_pair_clock_independence(void)
{
    static const unsigned frequencies[3]={0,7,137};
    for(unsigned slow=0;slow<2u;slow++)for(unsigned source=0;source<3u;source++)
    for(unsigned clock=0;clock<3u;clock++)for(unsigned mode=0;mode<8u;mode++){
        Atari8Pokey normal,fast;
        atari8_pokey_reset(&normal,false);
        CHECK(atari8_pokey_write(&normal,15,3));
        CHECK(atari8_pokey_write(&normal,2,(uint8_t)frequencies[source]));
        CHECK(atari8_pokey_write(&normal,3,(uint8_t)((mode<<5)|15u)));
        CHECK(atari8_pokey_write(&normal,6,(uint8_t)frequencies[clock]));
        CHECK(atari8_pokey_write(&normal,7,0xaf));
        CHECK(atari8_pokey_write(&normal,8,(uint8_t)(2u|slow)));
        atari8_pokey_step(&normal,1000);fast=normal;
        CHECK(atari8_pokey_write(&fast,8,(uint8_t)(0x42u|slow)));
        for(unsigned tick=0;tick<2000u;tick++){
            if(tick==997u)CHECK(atari8_pokey_write(&fast,8,(uint8_t)(2u|slow)));
            atari8_pokey_step(&normal,1);atari8_pokey_step(&fast,1);
            CHECK(normal.output[1]==fast.output[1]);
            CHECK(normal.output[3]==fast.output[3]);
            CHECK(normal.filter_latch[1]==fast.filter_latch[1]);
        }
    }
}

/* Synthetic digital trace from the optional c012294 oracle: independent
 * fast source/clock, 1000 warm-up clocks, STIMER at observation clock 17.
 * Bits 2/1/0 are source waveform / clock waveform / filter latch. */
static void test_fast_first_filter_trace(void)
{
    static const uint8_t expected[2][64]={
        {0,0,0,0,2,2,2,2,6,4,4,4,4,5,7,7,7,7,7,5,5,5,5,5,5,7,7,7,7,7,5,5,
         5,5,5,7,7,7,7,7,5,5,5,5,1,3,3,3,3,2,0,0,0,0,0,2,2,2,2,2,0,0,0,0},
        {1,1,1,0,6,6,6,6,3,1,1,1,5,5,7,7,3,3,6,4,0,0,0,0,4,6,6,6,2,2,0,0,
         4,4,5,7,3,3,3,2,4,4,4,4,1,3,3,3,7,7,5,5,1,1,0,2,6,6,6,7,1,1,1,1}
    };
    for(unsigned mode=0;mode<2u;mode++){
        Atari8Pokey p;atari8_pokey_reset(&p,false);p.experimental_stimer=true;
        p.phase28=3u;p.phase114=30u;
        CHECK(atari8_pokey_write(&p,15,3));
        CHECK(atari8_pokey_write(&p,0,0));
        CHECK(atari8_pokey_write(&p,1,mode?0xaf:0x4f));
        CHECK(atari8_pokey_write(&p,4,1));CHECK(atari8_pokey_write(&p,5,0xaf));
        CHECK(atari8_pokey_write(&p,8,0x64));atari8_pokey_step(&p,1000);
        for(unsigned tick=0;tick<64u;tick++){
            if(tick==17u)CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,1);
            unsigned observed=(p.output[0]<<2)|(p.output[2]<<1)|p.filter_latch[0];
            CHECK(observed==expected[mode][tick]);
        }
    }
}

/* Golden digital edges from the separately supplied C012294 core. The
 * complete optional differential matrix covers distortion and AUDF writes.
 * Start/end are public register operations; no private phase injection. */
static void test_linked_clock_preservation(void)
{
    static const struct {unsigned initial;uint32_t at[8];uint8_t bits[8];} gold[2][2]={
        {{2,{5329,5332,6225,13393,13396,14289,21457,21460},{3,1,0,1,3,2,3,1}},
         {2,{21758,21761,25406,54590,54593,58238,87422,87425},{3,1,0,1,3,2,3,1}}},
        {{3,{33,289,292,327,583,586,621,877},{2,3,1,0,1,3,2,3}},
         {3,{35,291,294,329,585,588,623,879},{2,3,1,0,1,3,2,3}}}};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned pair=0;pair<2;++pair)
    for(unsigned direction=0;direction<2;++direction)for(unsigned slow=0;slow<2;++slow){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        unsigned low=pair*2u;uint8_t clock_bit=pair?0x20u:0x40u;
        uint8_t ctl=(uint8_t)((pair?8u:16u)|slow|(direction?0u:clock_bit));
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        CHECK(atari8_pokey_write(&p,8,ctl));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),31));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+2u),1));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+3u),0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));atari8_pokey_step(&p,100);
        unsigned bits=p.output[low]|((unsigned)p.output[low+1u]<<1),event=0;
        CHECK(bits==gold[direction][slow].initial);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(ctl^clock_bit)));
        for(unsigned t=1;t<=gold[direction][slow].at[7];++t){
            atari8_pokey_step(&p,1);
            if(event<8&&t==gold[direction][slow].at[event])bits=gold[direction][slow].bits[event++];
            CHECK((p.output[low]|((unsigned)p.output[low+1u]<<1))==bits);
            /* Disabled filters hold their latches high: channels 0/1
             * are inverted downstream of their raw waveform flip-flops. */
            unsigned audible=bits^(pair?0u:3u);
            CHECK(atari8_pokey_level(&p)==15u*((audible&1u)+(audible>>1)));
        }
        CHECK(event==8);++cases;
    }
    printf("PASS: linked clock preservation: %u golden PAL/NTSC pair/direction/divider wave and digital level traces\n",cases);
}

/* Original independent C012294 traces: SKCTL Init, fast joined AUDF=1/0,
 * STIMER, 101 clocks, clock-only fast->slow, then a later STIMER. Characters
 * encode raw low/high output bits and latched IRQ1/2 for the first 12 clocks. */
static void test_linked_clock_pending(void)
{
    static const int delay[]={-1,0,2,3,4,6,8};
    static const char *wave[]={"333222000000","333222222222","333222222222","333233111111",
        "333223111111","333222033333","333222000333"};
    static const char *irq[]={"000111333333","000000000000","000111111111","000111111111",
        "000111333333","000111333333","000111333333"};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned pair=0;pair<2;++pair)
    for(unsigned slow=0;slow<2;++slow)for(unsigned reset=0;reset<7;++reset){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        unsigned low=pair*2u;uint8_t ctl=(uint8_t)((pair?0x28u:0x50u)|slow),mask=pair?4u:3u;
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        CHECK(atari8_pokey_write(&p,8,ctl));CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),1));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+2u),0));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+3u),0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));atari8_pokey_step(&p,101);
        CHECK(atari8_pokey_write(&p,14,0));CHECK(atari8_pokey_write(&p,14,mask));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(ctl^(pair?0x20u:0x40u))));
        for(unsigned t=0;t<12;++t){
            if((int)t==delay[reset])CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,1);uint8_t status;
            CHECK((p.output[low]|((unsigned)p.output[low+1u]<<1))==(unsigned)(wave[reset][t]-'0'));
            CHECK(atari8_pokey_read(&p,14,&status));unsigned expected=(unsigned)(irq[reset][t]-'0');
            if(pair)expected=(expected&2u)?4u:0u;
            CHECK(((unsigned)~status&mask)==expected);
        }
        ++cases;
    }
    printf("PASS: linked clock pending borrow: %u golden wave/IRQ/STIMER traces, reset cancels IRQ without discarding committed wave\n",cases);
}

/* Independent C012294 digital traces, using register-driven Init/STIMER.
 * Encoded bits: filter-2 latch, source 2, low 3, high 4, latched IRQ4.
 * Four preambles reach each retained terminal carry phase; two more
 * exercise a just-completed slow pulse (phase zero). */
static void test_linked_clock_pending_filter(void)
{
    static const char *gold[2][6][7]={
    {
        {"fffbbbjhhhhh","fffbbbjhhhhh","fffbbbjhhhhh","fffbbbjhhhhh","fffbbbbbbbbb","fffbbbbbbbbb","fffbff777777"},
        {"11554sssssss","11555ttttttt","11554sssssss","11554sssssss","1fbbbbbbbbbb","115ff7777777","1155emmmmmmm"},
        {"1554ssssssss","1555tttttttt","1554ssssssss","1555tttttttt","1bbbbbbbbbbb","155fnnnnnnnn","1554mmmmmmmm"},
        {"554sssssssss","555ttttttttt","555ttttttttt","555ttttttttt","5ff777777777","554nnnnnnnnn","554suuuuuuuu"},
        {"333777vvvvvv","333777vvvvvv","333777vvvvvv","333777vvvvvv","3ffbbbbbbbbb","333bbbbbbbbb","3337ff777777"},
        {"fffbbbjjjjjj","fffbbbjjjjjj","fffbbbjjjjjj","fffbbbjjjjjj","fffbbbbbbbbb","fffbbbbbbbbb","fffbff777777"}
    },
    {
        {"fffbbbjjjjjj","fffbbbjjjjjj","fffbbbjjjjjj","fffbbbjjjjjj","fffbbbbbbbbb","fffbbbbbbbbb","fffbff777777"},
        {"33777vvvvvvv","33777vvvvvvv","33777vvvvvvv","33777vvvvvvv","3fbbbbbbbbbb","337ff7777777","3377fnnnnnnn"},
        {"3777vvvvvvvv","3777vvvvvvvv","3777vvvvvvvv","3777vvvvvvvv","3bbbbbbbbbbb","377fnnnnnnnn","3777nnnnnnnn"},
        {"777vvvvvvvvv","777vvvvvvvvv","777vvvvvvvvv","777vvvvvvvvv","7ff777777777","777nnnnnnnnn","777vvvvvvvvv"},
        {"ffbbbjjjjjjj","ffbbbjjjjjjj","ffbbbjjjjjjj","ffbbbjjjjjjj","ffbbbbbbbbbb","ffbff7777777","ffbbfnnnnnnn"},
        {"bbbjjjjjjjjj","bbbjjjjjjjjj","bbbjjjjjjjjj","bbbjjjjjjjjj","bff777777777","bbbnnnnnnnnn","bbbjvvvvvvvv"}
    }
    };
    static const unsigned pre[2][6]={{113,122,123,124,9,65},{113,122,123,124,98,212}};
    const char *alphabet="0123456789abcdefghijklmnopqrstuv";
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned slow=0;slow<2;++slow)
    for(unsigned phase=0;phase<6;++phase)for(unsigned scenario=0;scenario<7;++scenario){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        uint8_t ctl=(uint8_t)(0x28u|slow|((scenario==2||scenario==3)?0u:2u));
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        CHECK(atari8_pokey_write(&p,8,ctl));
        CHECK(atari8_pokey_write(&p,2,7));CHECK(atari8_pokey_write(&p,3,0xaf));
        CHECK(atari8_pokey_write(&p,4,1));CHECK(atari8_pokey_write(&p,5,0xaf));
        CHECK(atari8_pokey_write(&p,6,0));CHECK(atari8_pokey_write(&p,7,0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,100u+pre[slow][phase]);
        if(phase>=4u)CHECK((slow?p.phase114:p.phase28)==0u);
        CHECK(atari8_pokey_write(&p,14,0));CHECK(atari8_pokey_write(&p,14,4));
        ctl^=0x20u;CHECK(atari8_pokey_write(&p,8,ctl));
        for(unsigned tick=0;tick<12;++tick){
            if((scenario==1&&tick==1)||(scenario==5&&tick==3)){
                ctl&=(uint8_t)~2u;CHECK(atari8_pokey_write(&p,8,ctl));
            }
            if((scenario==1&&tick==2)||(scenario==2&&tick==0)||
               (scenario==3&&tick==1)||(scenario==5&&tick==4)){
                ctl|=2u;CHECK(atari8_pokey_write(&p,8,ctl));
            }
            if((scenario==4&&tick==0)||(scenario==5&&tick==2)||(scenario==6&&tick==3))
                CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,1);uint8_t irq;
            CHECK(atari8_pokey_read(&p,14,&irq));
            unsigned observed=p.filter_latch[1]|(p.output[1]<<1)|(p.output[2]<<2)|
                (p.output[3]<<3)|((~irq&4u)?16u:0u);
            CHECK(alphabet[observed]==gold[slow][phase][scenario][tick]);
            unsigned expected=(unsigned)(strchr(alphabet,gold[slow][phase][scenario][tick])-alphabet);
            CHECK(atari8_pokey_level(&p)==15u*((((expected>>1)^expected)&1u)+
                ((expected>>2)&1u)+((expected>>3)&1u)));
        }
        ++cases;
    }
    printf("PASS: linked clock pending filter: %u golden PAL/NTSC latch/wave/IRQ/digital-level traces\n",cases);
}

/* Altirra Hardware Reference, chapter 5: STIMER sets raw outputs to one.
 * With disabled high-pass, channels 1/2 are inverted, 3/4 are not. Equal
 * synchronized tones therefore cancel across groups and add within a group.
 * Volume-only bypasses that inversion. This is a hardware invariant, not
 * agreement with an emulator's arbitrary phase after its STIMER model. */
static void test_stimer_polarity_mix(void)
{
    unsigned cases=0;
    uint64_t clocks=0;
    const unsigned frequencies[]={35,71,143};
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned slow=0;slow<2;++slow)
    for(unsigned delayed=0;delayed<2;++delayed)for(unsigned f=0;f<3;++f)
    for(unsigned mask=0;mask<16;++mask)for(unsigned volume=0;volume<2;++volume){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);
        p.experimental_stimer=delayed!=0;
        CHECK(atari8_pokey_write(&p,15,3));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        unsigned low=(mask&1u)+((mask>>1)&1u);
        unsigned high=((mask>>2)&1u)+((mask>>3)&1u);
        for(unsigned ch=0;ch<4;++ch){
            CHECK(atari8_pokey_write(&p,(uint8_t)(2*ch),(uint8_t)frequencies[f]));
            CHECK(atari8_pokey_write(&p,(uint8_t)(2*ch+1),
                (uint8_t)((mask&(1u<<ch))?(volume?0x1f:0xaf):0)));
        }
        unsigned period=(slow?114u:28u)*(frequencies[f]+1u);
        /* Reset after a non-aligned running prefix, not only at power-on. */
        atari8_pokey_step(&p,period+11u);
        CHECK(atari8_pokey_write(&p,9,0));
        if(delayed)atari8_pokey_step(&p,4);
        CHECK(atari8_pokey_level(&p)==15u*(volume?low+high:high));
        bool seen_low=false,seen_high=false;
        for(unsigned tick=0;tick<period*3u;++tick){
            unsigned level=atari8_pokey_level(&p);
            if(volume)CHECK(level==15u*(low+high));
            else {
                CHECK(level==15u*low||level==15u*high);
                seen_low|=level==15u*low;seen_high|=level==15u*high;
            }
            atari8_pokey_step(&p,1);++clocks;
        }
        if(!volume)CHECK(seen_low&&seen_high);
        ++cases;
    }
    printf("PASS: POKEY hardware STIMER polarity/mix: %u configurations, %llu clocks; all channel masks, cancellation/addition, volume-only, PAL/NTSC, both dividers and reset profiles\n",
        cases,(unsigned long long)clocks);
}

int main(void)
{
    test_linked_clock_pending_filter();
    test_linked_clock_preservation();
    test_linked_clock_pending();
    test_slow_selector_pending_edge();
    test_slow_selector_settled_init();
    test_short_init_15khz_phase();
    test_selector_revert_on_init();
    test_rmt_reset_silent_noise_phase();
    test_rmt_reset_fast_join();
    test_rmt_staggered_fast_join();
    test_fast_join_pending_filter();
    test_fast_join_counted_slow_pulse();
    test_fast_join_last_slow_pulse();
    for (unsigned f = 0; f < 256; ++f) {
        test_period(28, f, false);
        test_period(114, f, true);
    }
    for (unsigned f = 0; f < 256; ++f) {
        test_fast(0, f);
        test_fast(2, f);
    }
    const unsigned values[] = {0, 1, 255, 256, 257, 0x1234, 65535};
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        for (unsigned low = 0; low <= 2; low += 2) {
            test_link(low, values[i], 1);
            test_link(low, values[i], 28);
            test_link(low, values[i], 114);
        }
    }
    for (unsigned low = 0; low < 4; low += 2) {
        test_linked_low(low, 1);
        test_linked_low(low, 28);
        test_linked_low(low, 114);
    }
    test_linked_filter();
    test_irq_latches(28);
    test_irq_latches(114);
    test_irq_fast_and_linked();
    test_fast_irq_stimer_preemption();
    test_stimer_pipeline();
    test_slow_irq_pipeline();
    test_slow_audf_capture();
    test_filter(0);
    test_filter(1);
    test_polarity();
    test_headless_inputs();
    test_two_tone_break();
    test_async_idle();
    test_random(false);
    test_random(true);
    test_random_scanline();
    test_random_mode_switch();
    test_skctl_clocks(28);
    test_skctl_clocks(114);
    test_settled_init_batching();
    test_init_pending_pulse_batching();
    test_polynomials();
    test_short_pattern(0, "000111011001010", 15);
    test_short_pattern(1, "1000001110010001010111101101001", 31);
    test_waveforms();
    test_mixed_clocks();
    test_volume_and_rejection(); test_rejected_mode_transition();
    test_mute_phase();
    test_audctl_independent_channels();
    test_linked_transition_output();
    test_slow_linked_transition(0,28); test_slow_linked_transition(2,28);
    test_slow_linked_transition(0,114); test_slow_linked_transition(2,114);
    test_slow_linked_sequence(0,28); test_slow_linked_sequence(2,28);
    test_slow_linked_sequence(0,114); test_slow_linked_sequence(2,114);
    test_experimental_stimer_waveform();
    test_stimer_clock_reload(0); test_stimer_clock_reload(2);
    test_fast_reload_capture(0); test_fast_reload_capture(2);
    for (unsigned ch=0;ch<4;++ch) {
        test_slow_reload_capture(ch,28); test_slow_reload_capture(ch,114);
    }
    test_fast_linked_reload_capture(0); test_fast_linked_reload_capture(2);
    test_linked_minimum_reload_stimer(0); test_linked_minimum_reload_stimer(2);
    for (unsigned low=0;low<4u;low+=2u) {
        test_linked_slow_reload_capture(low,28);
        test_linked_slow_reload_capture(low,114);
    }
    test_fast_borrow_slow_edge(0); test_fast_borrow_slow_edge(2);
    test_clock_switch_phase(0); test_clock_switch_phase(2);
    test_join_pending_slow_high(0); test_join_pending_slow_high(2);
    test_join_last_slow_clock(0); test_join_last_slow_clock(2);
    test_fast_join_preserves_phase(0); test_fast_join_preserves_phase(2);
    test_fast_join_pending_low(0); test_fast_join_pending_low(2);
    test_fast_join_last_low(0); test_fast_join_last_low(2);
    test_join_last_low_during_high_borrow(0); test_join_last_low_during_high_borrow(2);
    test_join_high_count_during_slow_edge(0); test_join_high_count_during_slow_edge(2);
    test_join_high_count_last_low(0); test_join_high_count_last_low(2);
    test_join_overlapping_timer_borrows(0); test_join_overlapping_timer_borrows(2);
    test_join_simultaneous_borrows(0); test_join_simultaneous_borrows(2);
    test_join_delayed_stimer_overlap(0); test_join_delayed_stimer_overlap(2);
    test_fast_unjoin_preserves_phase(0); test_fast_unjoin_preserves_phase(2);
    test_fast_unjoin_pending_high(0); test_fast_unjoin_pending_high(2);
    test_fast_rapid_unjoin_pending_high(0); test_fast_rapid_unjoin_pending_high(2);
    test_fast_rejoin_pending_high(0); test_fast_rejoin_pending_high(2);
    test_fast_rejoin_after_low_event(0); test_fast_rejoin_after_low_event(2);
    test_stimer_captured_join_mode(0); test_stimer_captured_join_mode(2);
    test_stimer_pending_event_across_mode_changes(0); test_stimer_pending_event_across_mode_changes(2);
    test_stimer_pending_slow_high_join(0); test_stimer_pending_slow_high_join(2);
    test_stimer_unjoin_pending_high(0); test_stimer_unjoin_pending_high(2);
    test_stimer_slow_high_double_toggle(0); test_stimer_slow_high_double_toggle(2);
    test_repeated_stimer_slow_edge(0); test_repeated_stimer_slow_edge(2);
    test_fast_unjoin_overlapping_events(0); test_fast_unjoin_overlapping_events(2);
    test_unjoin_captures_pending_high_frequency(0); test_unjoin_captures_pending_high_frequency(2);
    test_fast_unjoin_masks_slow_edge(0); test_fast_unjoin_masks_slow_edge(2);
    test_fast_rejoin_masked_edge(0); test_fast_rejoin_masked_edge(2);
    test_unjoin_high_finish(0); test_unjoin_high_finish(2);
    test_fast_unjoin_pending_low(0); test_fast_unjoin_pending_low(2);
    test_fast_unjoin_last_low_event(0); test_fast_unjoin_last_low_event(2);
    test_join_stimer_preserves_low_event(0); test_join_stimer_preserves_low_event(2);
    test_join_stimer_waveform_reset_priority(0); test_join_stimer_waveform_reset_priority(2);
    test_stimer_canceled_borrow_switch(0); test_stimer_canceled_borrow_switch(2);
    test_fast_clock_transitions(0); test_fast_clock_transitions(2);
    test_fast_filter_old_pulse(false); test_fast_filter_old_pulse(true);
    test_fast_filter_four_clock_guard();
    test_fast_filter_switch_after_early_sample();
    test_fast_filter_early_once(false); test_fast_filter_early_once(true);
    test_fast_filter_borrow_after_switch(false); test_fast_filter_borrow_after_switch(true);
    test_filter_first_stable_clock();
    test_slow_filter_stimer_sample();
    test_independent_filter_routing();
    test_filter_second_pair_clock_independence();
    test_fast_first_filter_trace();
    test_fast_filter_interrupted_pulse();
    test_slow_filter_mode_guard();
    test_filter_disable_clock(0); test_filter_disable_clock(1);
    test_deferred_filter_mode_changes();
    test_simultaneous_filter(0); test_simultaneous_filter(1);
    for (unsigned low=0;low<2;++low) for (unsigned source=0;source<2;++source)
        test_deferred_filter_source(low,source);
    test_channels();
    test_stimer_polarity_mix();
    puts("PASS: experimental Atari8 POKEY");
    return 0;
}
