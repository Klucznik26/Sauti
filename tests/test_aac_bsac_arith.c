#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void pack(uint8_t out[4],uint32_t value) {
    uint32_t v=value<<2;
    for (unsigned i=0;i<4;i++) out[i]=(uint8_t)(v>>(24u-i*8u));
}
static void boundary(uint32_t input,unsigned frequency,unsigned expected) {
    uint8_t bytes[4]; size_t pos=0; unsigned symbol=999;
    SautiAacBsacArith state;
    pack(bytes,input); sauti_aac_bsac_arith_init(&state);
    assert(sauti_aac_bsac_arith_binary(&state,bytes,30,&pos,frequency,&symbol)==1);
    assert(symbol==expected && pos==30 && state.value<state.range && state.pending<=14);
}
static void bounds(void) {
    uint8_t bytes[4]; uint16_t cdf[3]={12288,4096,0};
    const uint32_t values[]={0,268435455,268435456,805306367,805306368,1073741823};
    const unsigned symbols[]={2,2,1,1,0,0};
    for (unsigned i=0;i<6;i++) {
        SautiAacBsacArith state;
        size_t pos=0; unsigned symbol=999;
        sauti_aac_bsac_arith_init(&state); pack(bytes,values[i]);
        assert(sauti_aac_bsac_arith_symbol(&state,bytes,30,&pos,cdf,3,&symbol)==1);
        assert(symbol==symbols[i] && pos==30 && state.value<state.range);
    }
    boundary(0,8192,0); boundary(536870911,8192,0);
    boundary(536870912,8192,1); boundary(1073741823,8192,1);
    boundary(0,0,1); boundary(1073741823,0,1);
    boundary(0,16384,0); boundary(1073741823,16384,0);
    boundary(0,1,0); boundary(65535,1,0); boundary(65536,1,1);
    boundary(1073676287,16383,0); boundary(1073676288,16383,1);
    for (unsigned i=0;i<2;i++) {
        SautiAacBsacArith state;
        size_t pos=0; unsigned symbol=999;
        uint16_t zero_width[3]={16384,16384,0};
        sauti_aac_bsac_arith_init(&state); pack(bytes,i?1073741823u:0u);
        assert(sauti_aac_bsac_arith_symbol(&state,bytes,30,&pos,zero_width,3,&symbol)==1 && symbol==2);
    }
}
static void atomic_errors(void) {
    uint8_t bytes[8]={0};
    uint16_t valid[2]={8192,0}, rising[3]={8192,9000,0}, terminal[2]={8192,1}, large[2]={16385,0};
    SautiAacBsacArith state, before;
    unsigned symbol=999; size_t pos;
    sauti_aac_bsac_arith_init(&state); before=state;
#define UNCHANGED() assert(!memcmp(&state,&before,sizeof state) && pos==3 && symbol==999)
    for (size_t limit=0;limit<33;limit++) {
        pos=3;
        assert(!sauti_aac_bsac_arith_binary(&state,bytes,limit,&pos,8192,&symbol)); UNCHANGED();
        assert(!sauti_aac_bsac_arith_symbol(&state,bytes,limit,&pos,valid,2,&symbol)); UNCHANGED();
    }
    pos=3;
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,rising,3,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,terminal,2,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,large,2,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,valid,0,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,valid,513,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_binary(&state,bytes,64,&pos,16385,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_binary(&state,bytes,SIZE_MAX,&pos,8192,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_binary(&state,NULL,64,&pos,8192,&symbol)); UNCHANGED();
    assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,NULL,2,&symbol)); UNCHANGED();
    for (unsigned bad=0;bad<6;bad++) {
        sauti_aac_bsac_arith_init(&state);
        if (bad==0) state.range=0;
        if (bad==1) state.pending=31;
        if (bad==2) state.value=state.range;
        if (bad==3) state.pending=0; /* unnormalized range */
        if (bad==4) state.range=UINT32_MAX;
        if (bad==5) { state.range=2; state.pending=30; }
        before=state;
        assert(!sauti_aac_bsac_arith_symbol(&state,bytes,64,&pos,valid,2,&symbol)); UNCHANGED();
    }
#undef UNCHANGED
    sauti_aac_bsac_arith_init(&state); pos=3;
    assert(sauti_aac_bsac_arith_binary(&state,bytes,33,&pos,8192,&symbol)==1 && pos==33);
    /* pending=0: a symbol is decodable exactly at the input boundary. */
    assert(state.pending==0);
    assert(sauti_aac_bsac_arith_binary(&state,bytes,33,&pos,16384,&symbol)==1 && pos==33 && symbol==0);
}
static uint32_t next(uint32_t *s) { *s^=*s<<13; *s^=*s>>17; *s^=*s<<5; return *s; }
static void randomized(void) {
    uint32_t random=7;
    for (unsigned trial=0;trial<50000;trial++) {
        uint8_t bytes[4]; uint16_t cdf[64];
        unsigned symbol=999,count=next(&random)%64u+1u,expected=0;
        uint32_t input=next(&random)&1073741823u;
        size_t pos=0;
        SautiAacBsacArith state;
        for (unsigned i=0;i<count;i++) cdf[i]=(uint16_t)((count-1u-i)*16384u/count);
        while (input<((uint32_t)cdf[expected]<<16)) expected++;
        sauti_aac_bsac_arith_init(&state); pack(bytes,input);
        assert(sauti_aac_bsac_arith_symbol(&state,bytes,30,&pos,cdf,count,&symbol)==1);
        assert(symbol==expected && state.value<state.range && pos==30);
        {
            unsigned freq=next(&random)%16385u;
            expected=input>=((uint32_t)freq<<16);
            sauti_aac_bsac_arith_init(&state); pos=0;
            assert(sauti_aac_bsac_arith_binary(&state,bytes,30,&pos,freq,&symbol)==1);
            assert(symbol==expected && state.value<state.range);
        }
        /* Arbitrary caller state and bit limits must fail atomically or
         * produce a bounded interval without undefined arithmetic. */
        state.range=next(&random); state.value=next(&random); state.pending=next(&random)%40u;
        {
            SautiAacBsacArith saved=state;
            size_t limit=next(&random)%33u, cursor=next(&random)%34u, old_cursor=cursor;
            unsigned output=777;
            int r=sauti_aac_bsac_arith_binary(&state,bytes,limit,&cursor,next(&random)%20000u,&output);
            if (!r) assert(!memcmp(&saved,&state,sizeof state) && cursor==old_cursor && output==777);
            else assert(cursor<=limit && output<=1 && state.value<state.range);
        }
    }
}
int main(void) {
    bounds(); atomic_errors(); randomized();
    puts("native BSAC arithmetic: all passed"); return 0;
}
