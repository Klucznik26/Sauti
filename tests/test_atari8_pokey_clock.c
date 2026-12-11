#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(EXIT_FAILURE); } } while(0)

/* Independent C012294 edges: AUDF changes after the fast timer has
 * sampled its old value, followed by a clock-only AUDCTL write. */
static void test_fast_slow_captured_audf(void)
{
    static const unsigned freq[]={0,1,7,31,255},pre[]={3,3,2,8,162};
    static const struct { unsigned initial,edge[8]; } gold[2][5]={
{
{1,{1,6,874,1742,2610,3478,4346,5214}},
{0,{1,34,902,1770,2638,3506,4374,5242}},
{1,{1,203,1071,1939,2807,3675,4543,5411}},
{1,{1,897,1765,2633,3501,4369,5237,6105}},
{1,{1,7155,8023,8891,9759,10627,11495,12363}}
},
{
{1,{1,95,3629,7163,10697,14231,17765,21299}},
{0,{1,209,3743,7277,10811,14345,17879,21413}},
{1,{1,894,4428,7962,11496,15030,18564,22098}},
{1,{1,3624,7158,10692,14226,17760,21294,24828}},
{1,{1,29120,32654,36188,39722,43256,46790,50324}}
}
    };
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned pair=0;pair<2;++pair)
    for(unsigned slow=0;slow<2;++slow)for(unsigned f=0;f<5;++f)
    for(unsigned timing=0;timing<2;++timing){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        unsigned ch=pair*2u;uint8_t ctl=(uint8_t)((pair?0x20u:0x40u)|slow);
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        CHECK(atari8_pokey_write(&p,8,ctl));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),(uint8_t)freq[f]));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch+1u),0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,100u+pre[f]);
        CHECK(p.counter[ch]==1u&&p.fast_reload_valid[ch]);
        p.experimental_stimer=timing!=0;
        unsigned expected=gold[slow][f].initial,event=0;
        CHECK(p.output[ch]==expected);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*ch),30));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        for(unsigned t=1;t<=gold[slow][f].edge[7];++t){
            atari8_pokey_step(&p,1);
            if(event<8u&&t==gold[slow][f].edge[event]){expected^=1u;++event;}
            CHECK(p.output[ch]==expected);
            CHECK(atari8_pokey_level(&p)==15u*(expected^(pair?0u:1u)));
        }
        CHECK(event==8u);++cases;
    }
    printf("PASS: fast->slow captured AUDF: %u golden PAL/NTSC waveform/digital-level traces\n",cases);
}

/* C012294 traces for simultaneous divider selection and filter enabling.
 * Bits 0/1/2: raw source, raw filter clock, filter latch. */
static void test_mux_filter_enable(void)
{
    static const char *gold[2][2][2][8]={
{
{
{"44403333333333333333333333333333","47777777777777777777777777777777","44775555555555555555555555555555","44431111111111111111111111111111","44401111111111111111111111111111","44403333333333333333333333333333","44403333333333333333333333333333","44403333333333333333333333333333"},
{"44403333333333333333333333333333","47777777777777777777777777777777","44775555555555555555555555555555","44431111111111111111111111111111","44401111111111111111111111111111","44403333333333333333333333333333","44403333333333333333333333333333","44403333333333333333333333333333"}
},
{
{"55555555555555555555555555555555","57777777777777777777777777777777","55777777777777777777777777777777","55577777777777777777777777777777","55557777777777777777777777777777","55555777777777777777777777777777","55555557777777777777777777777777","55555555577777777777777777777777"},
{"55555555555555555555555555555555","57777777777777777777777777777777","55777777777777777777777777777777","55577777777777777777777777777777","55557777777777777777777777777777","55555777777777777777777777777777","55555557777777777777777777777777","55555555577777777777777777777777"}
}
},
{
{
{"55556666666666666666666666666666","57777777777777777777777777777777","55774444444444444444444444444444","55574444444444444444444444444444","55554444444444444444444444444444","55556777777777777777777777777777","55556667777777777777777777777777","55556666677777777777777777777777"},
{"55556666666666666666666666666666","57777777777777777777777777777777","55774444444444444444444444444444","55574444444444444444444444444444","55554444444444444444444444444444","55556777777777777777777777777777","55556667777777777777777777777777","55556666677777777777777777777777"}
},
{
{"55555555555555555555555555555555","57777777777777777777777777777777","55777777777777777777777777777777","55577777777777777777777777777777","55557777777777777777777777777777","55555777777777777777777777777777","55555557777777777777777777777777","55555555577777777777777777777777"},
{"55555555555555555555555555555555","57777777777777777777777777777777","55777777777777777777777777777777","55577777777777777777777777777777","55557777777777777777777777777777","55555777777777777777777777777777","55555557777777777777777777777777","55555555577777777777777777777777"}
}
}
    };
    static const int reset_at[]={-1,0,1,2,3,4,6,8};
    static const unsigned freq[]={0,204};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned filter=0;filter<2;++filter)
    for(unsigned slow=0;slow<2;++slow)for(unsigned f=0;f<2;++f)
    for(unsigned reset=0;reset<8;++reset){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        unsigned source=filter,high=filter+2u;
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)slow));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*source+1u),0x8f));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*high+1u),0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));
        atari8_pokey_step(&p,1000);
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*source),(uint8_t)freq[f]));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*high),(uint8_t)freq[f]));
        CHECK(atari8_pokey_write(&p,8,(uint8_t)((slow^1u)|(filter?2u:4u))));
        for(unsigned t=0;t<32;++t){
            if((int)t==reset_at[reset])CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,1);
            unsigned observed=p.output[source]|(p.output[high]<<1)|(p.filter_latch[filter]<<2);
            unsigned expected=(unsigned)(gold[filter][slow][f][reset][t]-'0');
            CHECK(observed==expected);
            CHECK(atari8_pokey_level(&p)==15u*(((expected^(expected>>2))&1u)+((expected>>1)&1u)));
        }++cases;
    }
    printf("PASS: mux filter enabling: %u golden PAL/NTSC source/clock/latch/level traces\n",cases);
}

int main(void)
{
    test_mux_filter_enable();
    test_fast_slow_captured_audf();
    return 0;
}
