/* Differential test: linked CMC kernels against the portable twin, plus
 * random modules through the whole engine. No external music or tables. */
#include "../src/decoders/retro/atari8/atari8_cmc_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
void reference_note(Atari8CmcVoice *,const uint8_t *,const Atari8CmcPitch *,uint8_t);
void reference_row(Atari8CmcVoice *,const uint8_t *,uint16_t,const Atari8CmcPitch *);
uint32_t reference_voice(Atari8CmcVoice *,const uint8_t *);
void reference_chip(Atari8CmcVoice *,const uint8_t *,uint8_t,uint8_t *);
uint8_t reference_level(uint8_t,uint8_t);
static uint32_t seed=1;
static uint8_t rnd(void) { seed=seed*1664525u+1013904223u; return (uint8_t)(seed>>24); }
static uint8_t memory[65536]; static Atari8CmcPitch pitch;
typedef struct { uint8_t before[16]; Atari8CmcVoice v[3]; uint8_t after[16]; } Guarded;
static void random_voice(Atari8CmcVoice *v)
{
    static const uint8_t states[4]={0,0,0x80,0x40};
    uint8_t *b=(uint8_t *)v;
    for (size_t i=0;i<sizeof *v;++i) b[i]=rnd();
    v->number&=63; v->envelope=(uint8_t)(v->envelope&0xf8u); v->state=states[rnd()&3];
    v->step=(rnd()&7) ? (uint8_t)(rnd()&15) : 255;
    if (rnd()&1) v->wait=0;
    if (rnd()&1) v->pattern&=63;
    if (!(rnd()&3)) v->fade=(uint8_t)(rnd()&3);
    if (!(rnd()&3)) v->volume=0; else v->volume&=15;
    if (!(rnd()&3)) v->second=(uint8_t)(v->first-(rnd()&1));
    if (!(rnd()&7)) v->second=255;
    if (rnd()&1) v->instrument[1]=(uint8_t)((v->instrument[1]&0xf8u)|1u);
}
int main(void)
{
    static Atari8CmcPlayer a,b; Guarded x,y; unsigned ended=0,played=0;
    for (unsigned l=0;l<16;++l) for (unsigned v=0;v<16;++v) CHECK(sauti_cmc_level((uint8_t)l,(uint8_t)v)==reference_level((uint8_t)l,(uint8_t)v));
    CHECK(sauti_cmc_level(15,9)==9 && sauti_cmc_level(0,15)==0 && sauti_cmc_level(12,10)==9 && sauti_cmc_level(8,15)==8);
    for (unsigned i=0;i<65536;++i) memory[i]=rnd();
    for (unsigned i=0;i<256;++i) { pitch.normal[i]=rnd(); pitch.bass[i]=(uint8_t)(i/3u); pitch.wide[i]=rnd(); }
    for (unsigned n=0;n<3000000u;++n) {
        uint8_t out[11],expected[11]; uint16_t address=(uint16_t)(rnd()<<8|rnd()); uint8_t *block=memory+(address&0x7fffu),k=rnd();
        memset(&x,0xa5,sizeof x); memset(out,0x5a,sizeof out); memset(expected,0x5a,sizeof expected);
        for (unsigned i=0;i<3;++i) random_voice(x.v+i);
        y=x;
        switch (n&3u) {
        case 0: sauti_cmc_note(x.v+1,block,&pitch,k&63); reference_note(y.v+1,block,&pitch,k&63); break;
        case 1: sauti_cmc_row(x.v+1,memory,(uint16_t)(address%0xfd00u),&pitch); reference_row(y.v+1,memory,(uint16_t)(address%0xfd00u),&pitch); break;
        case 2: CHECK(sauti_cmc_voice(x.v+1,block)==reference_voice(y.v+1,block)); break;
        default: sauti_cmc_chip(x.v,block,k&15,out+1); reference_chip(y.v,block,k&15,expected+1);
        }
        CHECK(!memcmp(&x,&y,sizeof x) && !memcmp(out,expected,sizeof out));
    }
    puts("PASS: CMC note, row, voice, chip and side volume kernels");
    /* Hostile modules: no fault, bounded calls, equal state after equal input. */
    for (unsigned n=0;n<3000u;++n) {
        static uint8_t module[0x1000]; size_t size=0x400u+(rnd()<<3); uint16_t address=(uint16_t)((n&1u) ? 65536u-size : 0x2000u);
        for (size_t i=0;i<size;++i) module[i]=(rnd()&3) ? (uint8_t)(rnd()&63) : rnd();
        module[0x13]=(uint8_t)(1+(rnd()&3)); if (rnd()&1) memset(module+0x54,(address>>8)+2,64);
        Atari8CmcResult opened=atari8_cmc_open(&a,module,size,address,(Atari8CmcVariant)(n%3u),rnd()&1u,&pitch);
        CHECK(opened==ATARI8_CMC_OK || opened==ATARI8_CMC_OUT_OF_RANGE);
        if (opened!=ATARI8_CMC_OK) continue;
        uint32_t calls,loop; ++played;
        CHECK(atari8_cmc_songs(&a,&b)>0 && atari8_cmc_songs(&a,&b)<=85); atari8_cmc_length(&a,&b,3000,&calls,&loop);
        b=a;
        for (unsigned i=0;i<1500u;++i) {
            bool more=atari8_cmc_tick(&a); CHECK(more==atari8_cmc_tick(&b));
            if (!more) { ++ended; break; }
        }
        CHECK(!memcmp(&a,&b,sizeof a) && !memcmp(a.memory+address,module,size));
    }
    CHECK(ended && played>1000); puts("PASS: CMC engine on random modules"); return 0;
}
