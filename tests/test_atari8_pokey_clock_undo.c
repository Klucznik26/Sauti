#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Independent C012294 fingerprints: every clock includes four raw outputs,
 * both filter latches, selected IRQST bits and weighted digital level.
 * Eight operational phases surround a terminal pulse. Input constants,
 * rather than native counters, determine the warm-up and 2048-clock window.
 * Each clock-only change is immediately reversed without an intervening
 * cycle; expected values come from the separate reference's same writes. */
static const uint64_t gold[256]={
UINT64_C(0x7022994368f7737d), UINT64_C(0x82a8082a31d07b10), UINT64_C(0xf679305d2c2d1a39), UINT64_C(0x276be46d470bb9f3),
UINT64_C(0x7ecf157dde1d2e9d), UINT64_C(0x93e34d6f3e8cc417), UINT64_C(0x56735d2de9fafb21), UINT64_C(0x8030d97b3e735766),
UINT64_C(0xb17b1259225319c7), UINT64_C(0xeca05144ea1ea395), UINT64_C(0x7c5fe40f1a884e77), UINT64_C(0x8d5dd66b186d9765),
UINT64_C(0x804aa6f15638dbe7), UINT64_C(0xd82c93e835c2b335), UINT64_C(0x0951403b47d35097), UINT64_C(0x84289111d567a985),
UINT64_C(0x06a0276c7ff9c5a5), UINT64_C(0xbd780de9402d46a0), UINT64_C(0xe498feb4bd9e7d75), UINT64_C(0x13e39ef4745344f8),
UINT64_C(0xd42ac774d65d3fbf), UINT64_C(0x1f7684c3d3a4da30), UINT64_C(0x26a1bb3848299eb7), UINT64_C(0xa30b1c9d37422f75),
UINT64_C(0x78532e9a7592e625), UINT64_C(0x563af68cc4138e25), UINT64_C(0x3a9b2fbb054b7625), UINT64_C(0xe445df7d9fefde25),
UINT64_C(0x983c61a6cc896867), UINT64_C(0x0f0d4e07f4d76d15), UINT64_C(0xe5b45df09173c557), UINT64_C(0xb05f8d199bed9c05),
UINT64_C(0xdb53ef8ce488bea9), UINT64_C(0x1636deb5a656f720), UINT64_C(0xbc395f9adea30311), UINT64_C(0x927d065c21d071d3),
UINT64_C(0x62a11fcd50a85e14), UINT64_C(0x1b74f2e04fc051b7), UINT64_C(0x4c8b036e9b1086e0), UINT64_C(0xc7c5a6f757d41478),
UINT64_C(0x6f7fc10cd1e2e8dc), UINT64_C(0xd30f49442cda2dc1), UINT64_C(0x8111021f39481f20), UINT64_C(0xd2a5bfaf0d569dd5),
UINT64_C(0x87f112a293b32954), UINT64_C(0x3995f3273bc0f879), UINT64_C(0xaedc25c93e962338), UINT64_C(0x6f13267a4be673ed),
UINT64_C(0x65bbc82d52c7f2bc), UINT64_C(0xe34d59fe98a1a006), UINT64_C(0x6cc850d1a0b3e548), UINT64_C(0xb6aa1f7b5e1fc8f2),
UINT64_C(0x082e22d01d7eb2a0), UINT64_C(0xdb93e44bf577aa36), UINT64_C(0xe945081987f62db1), UINT64_C(0xb7762c3bd654c52f),
UINT64_C(0xbeb699cabd5d8fe5), UINT64_C(0x930bffb4d36ddbe5), UINT64_C(0xb9e01d7f0ecdbde5), UINT64_C(0x3d238e14959eede5),
UINT64_C(0x11c2888891497468), UINT64_C(0x10c863a9a0e44ca1), UINT64_C(0x7807fbbe8636bf44), UINT64_C(0x5221f7b90060c34d),
UINT64_C(0xa34a13effaaec01b), UINT64_C(0x364799bd8ff83ffb), UINT64_C(0xb32ade8bf47a169b), UINT64_C(0x39c3077b523297fb),
UINT64_C(0xe2b33f06efff8adf), UINT64_C(0xd43824699a6122cb), UINT64_C(0x7976bc57476e3f6f), UINT64_C(0xf857c4df9c759dee),
UINT64_C(0xf8027bc2072675a5), UINT64_C(0xaa567d99ba3d52a5), UINT64_C(0x39d1726d5d1143a5), UINT64_C(0x125abb3f9e6d12a5),
UINT64_C(0x4d39abcd065305a5), UINT64_C(0x0dbe9940146302a5), UINT64_C(0x1619408ede7e65a5), UINT64_C(0x2e85efd1eb2492a5),
UINT64_C(0xeb594570ceba865f), UINT64_C(0x6883516dd0cd7dce), UINT64_C(0xf7dbf96743eaf6d3), UINT64_C(0x6d840f9a027b5aaa),
UINT64_C(0xfeede17d30a7fad9), UINT64_C(0xf605c64635d8da86), UINT64_C(0x672f5f573a95a34d), UINT64_C(0x3c1424548a4b89cd),
UINT64_C(0x82b86c974c4c85a5), UINT64_C(0xc9a609715f8782a5), UINT64_C(0xbd9c37d46c17e5a5), UINT64_C(0x73f0f2c4c53912a5),
UINT64_C(0x30b14713d09853a5), UINT64_C(0x77513e5747b3f2a5), UINT64_C(0xe91f0a484e8175a5), UINT64_C(0xbafe33c35e9ea2a5),
UINT64_C(0x2fa7e06a4f7c6b6f), UINT64_C(0xad9d78802f87b787), UINT64_C(0xeedba5bf4078c16f), UINT64_C(0x39267db361c554a7),
UINT64_C(0x89c5c6c769958130), UINT64_C(0x1875e736c562a79f), UINT64_C(0x585c0c27dd8bab78), UINT64_C(0x4d0a926cef8ed1fa),
UINT64_C(0xf4223284147f78c5), UINT64_C(0xa72bcfcb7b1a4b45), UINT64_C(0x2c9227324d57bdc5), UINT64_C(0x59fda6a064a341c5),
UINT64_C(0xce1ab5a496030245), UINT64_C(0xffdf8eea86c05545), UINT64_C(0xf95669b59feea445), UINT64_C(0x0c8422eabdc7e9c5),
UINT64_C(0x1befb189b1985800), UINT64_C(0x06545320c9fb8b12), UINT64_C(0x2cebcf26ecf81688), UINT64_C(0x159a95b7720935ba),
UINT64_C(0x133389734d4b5d95), UINT64_C(0xe0a4e9e3cc981a12), UINT64_C(0x94c8493d5a803d3d), UINT64_C(0x50db90dc81b3c46d),
UINT64_C(0xbb2f22ff7a06fc45), UINT64_C(0xf0425fd69b2c7b45), UINT64_C(0x60c6066e508b9c45), UINT64_C(0xa19e9119841341c5),
UINT64_C(0x1799fbf39bf3a045), UINT64_C(0x97c2671378547345), UINT64_C(0x0956c069e3c06d45), UINT64_C(0x106af21fd3456cc5),
UINT64_C(0x3a40dfd9ee1cf42c), UINT64_C(0x792e295d6a95a079), UINT64_C(0x093b6fc399694a34), UINT64_C(0x0093ee348b567df1),
UINT64_C(0x1c1e88ec8d6addf1), UINT64_C(0x251243ba1277eccd), UINT64_C(0x3f9bb8d73209b92d), UINT64_C(0x88a884ba9d7416d8),
UINT64_C(0x661c687ba926e851), UINT64_C(0xdcad488952d8b3d7), UINT64_C(0x4f809f23eb517cb9), UINT64_C(0x4c23318e07e76aff),
UINT64_C(0x929488bc48cdec61), UINT64_C(0xee533785552a08e7), UINT64_C(0xe98985c31978d309), UINT64_C(0x55bee0252d8f480f),
UINT64_C(0x7deae664f8891f8d), UINT64_C(0x5281aba57879ab4d), UINT64_C(0x6e3d7ee74e76502d), UINT64_C(0x0566610b558097fd),
UINT64_C(0xd19d64324b9b9d9b), UINT64_C(0x70bbb96a58b93105), UINT64_C(0xf0a67677fac138bb), UINT64_C(0x9c2dea11f47a190d),
UINT64_C(0x22b0a1fa5ea80cb5), UINT64_C(0x7011188fcac1f41c), UINT64_C(0x1b5c631b95105779), UINT64_C(0xecb7d42b8c534269),
UINT64_C(0xd9bde3e7b7d6211b), UINT64_C(0x5770fe7c481d60b9), UINT64_C(0x09733fd612f9922b), UINT64_C(0x4e5d1970b8a9d1c9),
UINT64_C(0xf7b13c90f8880722), UINT64_C(0xae75ff563fb3b671), UINT64_C(0xa4988b73d239dc06), UINT64_C(0x9b8076d1ca55e7a5),
UINT64_C(0xa5e97dd29c2a39a8), UINT64_C(0x52bc24696dd0dd7d), UINT64_C(0x7bb777f5ebd83998), UINT64_C(0x71bc43c27c249024),
UINT64_C(0x79a100a10911ef4d), UINT64_C(0x491968b2ad615509), UINT64_C(0x1ed23d8de1f57299), UINT64_C(0x6f3490c7a4ea9075),
UINT64_C(0x860c82b1808b64b5), UINT64_C(0xa52920863b677c91), UINT64_C(0xf5d23861600a3981), UINT64_C(0x66f4354cba0573dd),
UINT64_C(0x40f319c2d0c3d1bd), UINT64_C(0x945e8d07ba6ab6e5), UINT64_C(0x22139cbb1feb6c5d), UINT64_C(0xe9897cd734a6ff85),
UINT64_C(0xd178123983da5738), UINT64_C(0x40edd2cc02ed21cd), UINT64_C(0xaf31f4c9a75d7340), UINT64_C(0xf5957be7f805ed95),
UINT64_C(0x75eeaab58e51dd50), UINT64_C(0xf8169f6499e1215f), UINT64_C(0x9fcfa3e44fe25890), UINT64_C(0xaa6aea448794cb47),
UINT64_C(0xc3ae788a4ab516b5), UINT64_C(0xb2af62faad8d166b), UINT64_C(0xa13e994474212e79), UINT64_C(0xffd5fccd94ed675f),
UINT64_C(0x4e6a31ab8158f749), UINT64_C(0xfa757eeeae0d56b4), UINT64_C(0x66db71a90b2c1b8d), UINT64_C(0x9923f0b8f9bf610d),
UINT64_C(0x7d8c47c712714667), UINT64_C(0x8a6583cb7b81ecd9), UINT64_C(0x49856c74de106093), UINT64_C(0xbb84db27b28db62a),
UINT64_C(0xdf894191a12f0a17), UINT64_C(0xd619da9d9767746c), UINT64_C(0x7b4a481238d131fb), UINT64_C(0x38cb620e4fa1f675),
UINT64_C(0x3754b3e6adedd8fb), UINT64_C(0x19acb0c3349d6935), UINT64_C(0xaee4903744c58e7b), UINT64_C(0x296e90814e222c79),
UINT64_C(0xa4c146984d0ccbb1), UINT64_C(0x357f61806000afb9), UINT64_C(0x185dfc59ad65abe9), UINT64_C(0x6238368709d447d9),
UINT64_C(0x5303bf9bbdde9189), UINT64_C(0xe1c3dc48ecd0bff9), UINT64_C(0x4f6febaeac66faa9), UINT64_C(0x75c903cb7dff72a9),
UINT64_C(0x7964d7ae62770661), UINT64_C(0xb8d4f1bce8201b28), UINT64_C(0x4f222a934c05a378), UINT64_C(0xe44d73c5dec7f1a8),
UINT64_C(0xc61882cd1ffa28b8), UINT64_C(0x4bc2f69715357a68), UINT64_C(0xa909bc00e5e55db8), UINT64_C(0x2a5318894e3bcf7b),
UINT64_C(0x44b592efccf893eb), UINT64_C(0xfed0e44339ee2df2), UINT64_C(0x6df146586bc9193b), UINT64_C(0xf2d547bded9fbc1d),
UINT64_C(0xacd8cdc9f57db942), UINT64_C(0x846e1cb9b0b9dce5), UINT64_C(0xe8629d83d231acfa), UINT64_C(0xe69aba5fcd1f0881),
UINT64_C(0x1f6079ae22d889fc), UINT64_C(0x76c04cc216b25069), UINT64_C(0xae4f32b01a3e414c), UINT64_C(0x01b2d3f7c0bab6b0),
UINT64_C(0x9252125f290e639c), UINT64_C(0x7407a6bed46d1110), UINT64_C(0xc74d5b4576c8a5ec), UINT64_C(0x5cc2b892b923f03f),
UINT64_C(0x4eab5d0dea584c5f), UINT64_C(0x7a1975b40841ac3f), UINT64_C(0x6a8f8ad547d4f3c7), UINT64_C(0xe2f5ac326537578f),
UINT64_C(0x4949455d41ad0017), UINT64_C(0xd8623578ec374fff), UINT64_C(0x0c6c908ec8f97d07), UINT64_C(0x7dd0f6cdc8f5b46f),
UINT64_C(0x61c93afb128d45cb), UINT64_C(0xe80c58e6a3e524c2), UINT64_C(0x192c1e1a2d12be56), UINT64_C(0x2a7fc0bc6a125582),
UINT64_C(0xe963aff9df9eb5c6), UINT64_C(0x67f427e64348b182), UINT64_C(0x3a11c74d368fe2f6), UINT64_C(0xe6469672c7d8d549),
};

static void wr(Atari8Pokey *p,unsigned reg,unsigned v){CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v));}
static void warm(Atari8Pokey *p)
{
    atari8_pokey_reset(p,false);p->experimental_stimer=true;
    wr(p,15,0);atari8_pokey_step(p,64);wr(p,8,0x16);
    wr(p,0,0);wr(p,2,0);wr(p,1,0xaf);wr(p,3,0xaf);
    wr(p,15,3);wr(p,9,0);atari8_pokey_step(p,1085);
}
static void guards(void)
{
    Atari8Pokey p;
    warm(&p);wr(&p,8,0x56);wr(&p,0,31);wr(&p,8,0x16);
    CHECK(p.audf[0]==31u); /* An intervening frequency write must survive. */
    warm(&p);wr(&p,8,0x56);wr(&p,1,0x13);wr(&p,8,0x16);
    CHECK(p.audc[0]==0x13u);CHECK(atari8_pokey_level(&p)>=3u);
    warm(&p);wr(&p,8,0x56);wr(&p,14,2);wr(&p,8,0x16);CHECK(p.irq_enable==2u);
    warm(&p);wr(&p,8,0x56);wr(&p,9,0);wr(&p,8,0x16);CHECK(p.stimer_delay==4u);
    warm(&p);wr(&p,8,0x56);Atari8Pokey before=p;
    CHECK(!atari8_pokey_write(&p,14,0x80));CHECK(!memcmp(&before,&p,sizeof p));
    CHECK(!atari8_pokey_write(&p,16,0));CHECK(!memcmp(&before,&p,sizeof p));
    wr(&p,8,0x16); /* Rejected writes do not invalidate an exact inverse. */
    CHECK(!p.clock_undo_valid);
    warm(&p);wr(&p,8,0x56);before=p;
    atari8_pokey_step(&p,0);CHECK(!memcmp(&before,&p,sizeof p));
    atari8_pokey_step(&p,1);CHECK(!p.clock_undo_valid);
    warm(&p);wr(&p,8,0x56);before=p;
    atari8_pokey_reset(&p,false);CHECK(!p.clock_undo_valid);
    wr(&p,8,0x16);CHECK(p.initial_poly_delay); /* Reset state was not restored away. */
    p=before;p.experimental_slow_irq=true;wr(&p,8,0x16);CHECK(p.experimental_slow_irq);
    warm(&p);wr(&p,8,0x56);p.experimental_stimer=false;wr(&p,8,0x16);CHECK(!p.experimental_stimer);
    /* Copies own their prefix; operating one copy cannot alter the other. */
    warm(&p);wr(&p,8,0x56);before=p;wr(&p,8,0x16);wr(&before,8,0x16);
    for(unsigned t=0;t<512;++t){atari8_pokey_step(&p,1);atari8_pokey_step(&before,1);
        CHECK(atari8_pokey_level(&p)==atari8_pokey_level(&before));}
}
int main(void)
{
    guards();unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc){unsigned index=0;
        for(unsigned dir=0;dir<2;++dir)for(unsigned slow=0;slow<2;++slow)for(unsigned low=0;low<4;low+=2)
        for(unsigned freq=0;freq<2;++freq)for(unsigned high=0;high<2;++high)for(unsigned phase=0;phase<8;++phase){
            Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
            wr(&p,15,0);atari8_pokey_step(&p,64);
            unsigned ctl=(low?8u:16u)|slow|(low?2u:6u)|(dir?(low?0x20u:0x40u):0u),mask=low?4u:3u;
            wr(&p,8,ctl);for(unsigned ch=0;ch<4;++ch){wr(&p,2u*ch,ch==low?freq:ch==low+1u?high:7u);wr(&p,2u*ch+1u,0xaf);}
            wr(&p,15,3);wr(&p,9,0);
            unsigned period=slow?114u:28u,initial=slow?30u:3u,base=1000u+2u*((high<<8)+freq+1u)*period;
            unsigned wanted=(period-4u+phase)%period,pre=base+(wanted+period-(initial+base)%period)%period;
            atari8_pokey_step(&p,pre);wr(&p,14,0);wr(&p,14,mask);wr(&p,8,ctl^(low?0x20u:0x40u));
            atari8_pokey_step(&p,0); /* A zero-length step is not a clock. */
            wr(&p,8,ctl);
            uint64_t h=UINT64_C(14695981039346656037);
            for(unsigned t=0;t<2048;++t){
                atari8_pokey_step(&p,1);unsigned bits=0;uint8_t irq;
                for(unsigned ch=0;ch<4;++ch)bits|=(unsigned)p.output[ch]<<ch;
                bits|=(unsigned)p.filter_latch[0]<<4;bits|=(unsigned)p.filter_latch[1]<<5;
                CHECK(atari8_pokey_read(&p,14,&irq));bits|=(irq&mask)<<6;
                h^=bits;h*=UINT64_C(1099511628211);h^=atari8_pokey_level(&p);h*=UINT64_C(1099511628211);
            }
            CHECK(h==gold[index++]);++cases;
        }
        CHECK(index==256u);
    }
    printf("PASS: inverse linked clock writes without a cycle: %u golden PAL/NTSC profiles, both directions, raw outputs/latches/IRQ/digital level, 2048 clocks each\n",cases);
    return 0;
}
