#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Independent C012294 fingerprints include four raw outputs, both filter
 * latches and the digital weighted level on EVERY clock. No native state
 * supplied the expected values. Long relink traces cover initial counts
 * plus at least two subsequent high-byte reloads. This is not analog PCM. */
static const uint64_t steady_gold[64]={
UINT64_C(0x61d8c78570de7a91), UINT64_C(0xc91cecc956755385), UINT64_C(0x9ad2eaa53936d357), UINT64_C(0xc91cecc956755385),
UINT64_C(0x61d8c78570de7a91), UINT64_C(0xf3842d88d43791af), UINT64_C(0xa39a0ac2a078b545), UINT64_C(0xf3842d88d43791af),
UINT64_C(0x2cd638f59b7ce941), UINT64_C(0xcedf540f6db8c945), UINT64_C(0x44618694eb8ed5f3), UINT64_C(0xcedf540f6db8c945),
UINT64_C(0x2cd638f59b7ce941), UINT64_C(0x807ef83e30cdbf63), UINT64_C(0x17180ccb17a5b245), UINT64_C(0x807ef83e30cdbf63),
UINT64_C(0x73d1dbf56b5210ba), UINT64_C(0xbb6dc9b8e0239f8c), UINT64_C(0xde5b2c0ff2d5f799), UINT64_C(0xbb6dc9b8e0239f8c),
UINT64_C(0x7031f818cc479d73), UINT64_C(0x59e42a417d3ca79b), UINT64_C(0x217dd605b71a7cc2), UINT64_C(0x59e42a417d3ca79b),
UINT64_C(0xd2723f5379381071), UINT64_C(0x13235dbc0c734bfd), UINT64_C(0x329a8786327fe063), UINT64_C(0x13235dbc0c734bfd),
UINT64_C(0xe06af0ce92266c7d), UINT64_C(0xf27db5ddc8b33603), UINT64_C(0x5c5edaa497996273), UINT64_C(0xf27db5ddc8b33603),
UINT64_C(0xfeff40b5713c3d4e), UINT64_C(0xa82464327adf6dd2), UINT64_C(0x76414023b542df32), UINT64_C(0xa82464327adf6dd2),
UINT64_C(0x008c61431f6c88d2), UINT64_C(0xec6b31f39971ee06), UINT64_C(0x1cbeaf208c757fa2), UINT64_C(0xec6b31f39971ee06),
UINT64_C(0x3e5f698e1e3b4e6d), UINT64_C(0xfe123f3667f366c1), UINT64_C(0x25b4536c2fc9a3ef), UINT64_C(0xfe123f3667f366c1),
UINT64_C(0x4b04d159eeba2063), UINT64_C(0xed44527ecde0c615), UINT64_C(0x30c2b103447bf723), UINT64_C(0xed44527ecde0c615),
UINT64_C(0xf82fcbfe7dfaa8e4), UINT64_C(0x22167f2688cbefa6), UINT64_C(0x7a554eb6aba4be47), UINT64_C(0x22167f2688cbefa6),
UINT64_C(0x49e3616de2e7a510), UINT64_C(0x3257ad5ced2470a1), UINT64_C(0x4cd8343ca5e91d29), UINT64_C(0x3257ad5ced2470a1),
UINT64_C(0xcd64d142da0a2b58), UINT64_C(0xae47df41823ceb10), UINT64_C(0xd1ad6176909857eb), UINT64_C(0xae47df41823ceb10),
UINT64_C(0x853c0970a432f330), UINT64_C(0x03e9416258126045), UINT64_C(0x770b8ad9d81b94d7), UINT64_C(0x03e9416258126045),
};
static const uint64_t history_gold[64]={
UINT64_C(0x6f03b3b135537071), UINT64_C(0xb0518ef9e2e4d4d9), UINT64_C(0x52e176a559bc7bb5), UINT64_C(0xb0518ef9e2e4d4d9),
UINT64_C(0x6f03b3b135537071), UINT64_C(0x21b7af823c697fd1), UINT64_C(0x4852cf518b302dd5), UINT64_C(0x21b7af823c697fd1),
UINT64_C(0x5c322310575ee0eb), UINT64_C(0x5c322310575ee0eb), UINT64_C(0x2a45167c35c5c80b), UINT64_C(0x5c322310575ee0eb),
UINT64_C(0x5c322310575ee0eb), UINT64_C(0xf59371a4ef7f6a9b), UINT64_C(0xf596c4a4ef822d7b), UINT64_C(0xf59371a4ef7f6a9b),
UINT64_C(0x90f55513f86e577d), UINT64_C(0x6f8b6d4b36dc565a), UINT64_C(0x90f55513f86e577d), UINT64_C(0x6f8b6d4b36dc565a),
UINT64_C(0x90f55513f86e577d), UINT64_C(0x6f8b6d4b36dc565a), UINT64_C(0x90f55513f86e577d), UINT64_C(0x6f8b6d4b36dc565a),
UINT64_C(0xf5610f38a02152cf), UINT64_C(0x344e49b4a8ab6e20), UINT64_C(0xf5610f38a02152cf), UINT64_C(0x344e49b4a8ab6e20),
UINT64_C(0xf5610f38a02152cf), UINT64_C(0x344e49b4a8ab6e20), UINT64_C(0xf5610f38a02152cf), UINT64_C(0x344e49b4a8ab6e20),
UINT64_C(0xdf283307cc55a378), UINT64_C(0x591d2b6b1151c050), UINT64_C(0x591d2b6b1151c050), UINT64_C(0x591d2b6b1151c050),
UINT64_C(0xdf283307cc55a378), UINT64_C(0x591d2b6b1151c050), UINT64_C(0xfefaf2790df43545), UINT64_C(0x591d2b6b1151c050),
UINT64_C(0x55be39d7d0acca39), UINT64_C(0xa02e5f5052ad68d5), UINT64_C(0xa02e5f5052ad68d5), UINT64_C(0xa02e5f5052ad68d5),
UINT64_C(0x55be39d7d0acca39), UINT64_C(0xa02e5f5052ad68d5), UINT64_C(0xa0eda97a97f14b84), UINT64_C(0xa02e5f5052ad68d5),
UINT64_C(0x2f6426155f3e6995), UINT64_C(0x2f6426155f3e6995), UINT64_C(0x4eb55f412b4facd5), UINT64_C(0x2f6426155f3e6995),
UINT64_C(0x2f6426155f3e6995), UINT64_C(0x65ee938beb1802e5), UINT64_C(0x4d42195ac030b2e5), UINT64_C(0x65ee938beb1802e5),
UINT64_C(0xd48b7d37353604ad), UINT64_C(0xd48b7d37353604ad), UINT64_C(0x8042ac0378b7420d), UINT64_C(0xd48b7d37353604ad),
UINT64_C(0xd48b7d37353604ad), UINT64_C(0x82864fc5981da1ad), UINT64_C(0xac8629f3b6481ed5), UINT64_C(0x82864fc5981da1ad),
};
static const uint64_t stimer_gold[32]={
UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x3fe81d9d529bb046), UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x3fe81d9d529bb046),
UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x4729b4029d4636ca), UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x4729b4029d4636ca),
UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x2f618af7dd8f55f6), UINT64_C(0x850d2519632f4939), UINT64_C(0x2f618af7dd8f55f6),
UINT64_C(0xac5c5b4db80ba372), UINT64_C(0x99bc9579d6784495), UINT64_C(0xf5645ec36307439b), UINT64_C(0x99bc9579d6784495),
UINT64_C(0xe195ee45d48514dd), UINT64_C(0xe195ee45d48514dd), UINT64_C(0xe195ee45d48514dd), UINT64_C(0xe195ee45d48514dd),
UINT64_C(0xe195ee45d48514dd), UINT64_C(0x38d1e84c832b063d), UINT64_C(0x38d1e84c832b063d), UINT64_C(0x38d1e84c832b063d),
UINT64_C(0xe195ee45d48514dd), UINT64_C(0xe195ee45d48514dd), UINT64_C(0x7376b7d579418e3d), UINT64_C(0xe195ee45d48514dd),
UINT64_C(0xf8c4bd67f70e3389), UINT64_C(0x60eba3e2d0c37c35), UINT64_C(0x5b93f0e1a0f119f3), UINT64_C(0x60eba3e2d0c37c35),
};
static const uint64_t relink_gold[16]={
UINT64_C(0x3ec4452b1ba5cac3), UINT64_C(0xc4e4701f1bcbb3a9), UINT64_C(0xc536a741c92c301a), UINT64_C(0x892c62a2e99d561b),
UINT64_C(0x92462ba511188e4c), UINT64_C(0xeb383669dc5c182d), UINT64_C(0xc910f07a9ccbbbd5), UINT64_C(0xd515c671361d4ba3),
UINT64_C(0xa73e3d88cccb371d), UINT64_C(0x9dd9a0dad6d3413e), UINT64_C(0x9c29370a55f3f005), UINT64_C(0x225529ee3b375c2d),
UINT64_C(0x092dfe91e0f819b1), UINT64_C(0x51bbe7ec74c535da), UINT64_C(0xf9a5b5233f3ad6b5), UINT64_C(0xb57c8a834715f8b5),
};

static void init(Atari8Pokey *p,bool ntsc,unsigned ctl,const unsigned f[4],unsigned mode)
{
    atari8_pokey_reset(p,ntsc);p->experimental_stimer=true;
    CHECK(atari8_pokey_write(p,15,0));atari8_pokey_step(p,64);
    CHECK(atari8_pokey_write(p,8,(uint8_t)ctl));
    for(unsigned ch=0;ch<4;++ch){CHECK(atari8_pokey_write(p,(uint8_t)(2u*ch),(uint8_t)f[ch]));
        CHECK(atari8_pokey_write(p,(uint8_t)(2u*ch+1u),(uint8_t)(ch<2u?(mode<<5)|15u:0xaf)));}
    CHECK(atari8_pokey_write(p,15,3));CHECK(atari8_pokey_write(p,9,0));
}
static uint64_t fingerprint(Atari8Pokey *p,unsigned n)
{
    uint64_t h=UINT64_C(14695981039346656037);
    for(unsigned t=0;t<n;++t){
        atari8_pokey_step(p,1);unsigned bits=0;
        for(unsigned ch=0;ch<4;++ch)bits|=(unsigned)p->output[ch]<<ch;
        bits|=(unsigned)p->filter_latch[0]<<4;bits|=(unsigned)p->filter_latch[1]<<5;
        h^=bits;h*=UINT64_C(1099511628211);h^=atari8_pokey_level(p);h*=UINT64_C(1099511628211);
    }
    return h;
}
int main(void)
{
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc){
        unsigned i=0;
        for(unsigned slow=0;slow<2;++slow)for(unsigned src=0;src<2;++src)
        for(unsigned clk=0;clk<2;++clk)for(unsigned mode=0;mode<8;++mode){
            Atari8Pokey p;unsigned ctl=0x16u|slow|(src?0x40u:0u)|(clk?0x20u:0u),f[]={1,1,0,0};
            init(&p,ntsc!=0,ctl,f,mode);
            unsigned n=2u*(257u+(src?7u:1u))*(src?1u:slow?114u:28u)+512u;
            CHECK(fingerprint(&p,n)==steady_gold[i++]);++cases;clocks+=n;
        }
        i=0;
        for(unsigned slow=0;slow<2;++slow)for(unsigned join=0;join<2;++join)
        for(unsigned clk=0;clk<2;++clk)for(unsigned mode=0;mode<8;++mode){
            Atari8Pokey p;unsigned ctl=6u|slow|(join?0x10u:0u)|(clk?0x20u:0u),f[]={1,1,0,0};
            init(&p,ntsc!=0,ctl,f,mode);atari8_pokey_step(&p,1085);ctl^=0x10u;
            CHECK(atari8_pokey_write(&p,8,(uint8_t)ctl));
            CHECK(fingerprint(&p,32)==history_gold[i++]);++cases;clocks+=32;
        }
        i=0;
        for(unsigned slow=0;slow<2;++slow)for(unsigned src=0;src<2;++src)for(unsigned mode=0;mode<8;++mode){
            Atari8Pokey p;unsigned ctl=0x36u|slow|(src?0x40u:0u),f[]={1,1,0,0};
            init(&p,ntsc!=0,ctl,f,mode);atari8_pokey_step(&p,1027);
            CHECK(atari8_pokey_write(&p,9,0));
            CHECK(fingerprint(&p,128)==stimer_gold[i++]);++cases;clocks+=128;
        }
        i=0;
        for(unsigned slow=0;slow<2;++slow)for(unsigned pair=0;pair<2;++pair)
        for(unsigned join=0;join<2;++join)for(unsigned large=0;large<2;++large){
            Atari8Pokey p;unsigned lo=pair*2u,ctl=slow|(join?(pair?8u:16u):0u),f[]={7,7,7,7};
            f[lo]=large?7u:1u;f[lo+1u]=large?31u:1u;init(&p,ntsc!=0,ctl,f,5);
            atari8_pokey_step(&p,1085);ctl^=pair?8u:16u;CHECK(atari8_pokey_write(&p,8,(uint8_t)ctl));
            unsigned n=3u*(f[lo+1u]+1u)*256u*(slow?114u:28u)+64u;
            CHECK(fingerprint(&p,n)==relink_gold[i++]);++cases;clocks+=n;
        }
    }
    printf("PASS: joined-source filters/slow relink: %u golden PAL/NTSC profiles, %llu clocks; raw outputs/latches/digital levels, steady, source join history, STIMER and full relink tails\n",cases,(unsigned long long)clocks);
    return 0;
}
