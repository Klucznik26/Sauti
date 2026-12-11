#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Independent C012294 fingerprints: every clock includes four raw outputs,
 * both filter latches, selected IRQST bits and weighted digital level.
 * Eight operational phases surround a terminal pulse. Input constants,
 * rather than native counters, determine the warm-up and 2048-clock window. */
static const uint64_t gold[256]={
UINT64_C(0x19ae8aec121f5f8f), UINT64_C(0x4e1200cfb7b8e7b5), UINT64_C(0x9c6f1c2753b2b4af), UINT64_C(0xead1d7317e24f9e0),
UINT64_C(0x657e3b26e595b077), UINT64_C(0x66e09dca1b7d6778), UINT64_C(0x5913797093cbec3f), UINT64_C(0xef927876771ca331),
UINT64_C(0x6548acb647ed9073), UINT64_C(0x6b037a0453372ec0), UINT64_C(0x948f7e6e8a75cdb7), UINT64_C(0x811944fe0b339354),
UINT64_C(0xba087cb9ae0e0abb), UINT64_C(0xa7bd4f3ec8329948), UINT64_C(0x0fe05e7251d63c7f), UINT64_C(0x432b5a7c6c4920dc),
UINT64_C(0x8ea05709e52f0d3d), UINT64_C(0x689dcf6dcf69548d), UINT64_C(0x32642175c6389c9d), UINT64_C(0xc0812cdce6d8ff6d),
UINT64_C(0x65763730485967ab), UINT64_C(0x2cc996ae40025ab9), UINT64_C(0xc7312828b70b7557), UINT64_C(0x414d0deb3caffa51),
UINT64_C(0xba1766fe3dd69ca3), UINT64_C(0xd1ec3fb7bae3374a), UINT64_C(0x1af28bf49f84110b), UINT64_C(0xe19f32b3307b4b26),
UINT64_C(0xe692f0aad10c7755), UINT64_C(0x2505c356d1c85ce2), UINT64_C(0x9a5c183968919ef9), UINT64_C(0xcd90c1b1ac9087fe),
UINT64_C(0xf790cab5cf2c5838), UINT64_C(0x107f914c2dd5fdad), UINT64_C(0x2a12f2e80a08f5a8), UINT64_C(0xfa36f3ac323e0e74),
UINT64_C(0xa7181808b43a4645), UINT64_C(0xca634f45d4a3d2b0), UINT64_C(0x6be86a11c26f1ab9), UINT64_C(0x1c71c646fef0e414),
UINT64_C(0x7d469d22b23bf5d6), UINT64_C(0xa381356311df1aed), UINT64_C(0xf9acfa914bcdc81e), UINT64_C(0xc09b594b2d5f0ea5),
UINT64_C(0x00795b9a4f0af086), UINT64_C(0x0a300611a6e6ae3d), UINT64_C(0x28dd8e821683010e), UINT64_C(0x92597891f5157b95),
UINT64_C(0x8b7dbe0580563ca5), UINT64_C(0x8cb3411324fd757d), UINT64_C(0xa223f77a38828585), UINT64_C(0x71cad7787bc464bd),
UINT64_C(0xd6372e6c288831c8), UINT64_C(0x86cfe25f66f01f39), UINT64_C(0xae75637aca462bd1), UINT64_C(0x49f300aca8578832),
UINT64_C(0x8af3ded04f1dd12c), UINT64_C(0xaeb091b82edb8e60), UINT64_C(0xaae5c2243a5d5d3a), UINT64_C(0x384b87d71ba617dc),
UINT64_C(0x89f0ff85a23d734f), UINT64_C(0x0ce996647ffd4984), UINT64_C(0x9310d5f6e4d5420f), UINT64_C(0xf583b3901455255c),
UINT64_C(0xf5cae5b0253de847), UINT64_C(0x05c4104258cea6dc), UINT64_C(0xf3eec919bb80dc83), UINT64_C(0xb59eae07947dc6f5),
UINT64_C(0xd5999cf69fcfc983), UINT64_C(0x546b04783e660f09), UINT64_C(0x04c912ab6b86bacf), UINT64_C(0x6bcc22dad9eb1c8c),
UINT64_C(0x6c132f03ee5fb54f), UINT64_C(0x79147809c37ebeb2), UINT64_C(0x37380a083424d5d7), UINT64_C(0xeb6690a391adb83a),
UINT64_C(0x35c4954a8d8fae7f), UINT64_C(0xaf417969c87369a2), UINT64_C(0x5011bfad164cde87), UINT64_C(0xc0e6b2d69f679aaa),
UINT64_C(0xa5a906d56e3cf3cb), UINT64_C(0xfb7de0aaedf99a0c), UINT64_C(0x3cb4644762a802fb), UINT64_C(0x7eecd193724cb304),
UINT64_C(0x5a9cf3e1e4296c25), UINT64_C(0x1a92e1821e842ab8), UINT64_C(0x8dbb885616909de1), UINT64_C(0xf479798f39a47bfc),
UINT64_C(0x2c7b85ac62c50b8f), UINT64_C(0x3a86d93b5a0fce8f), UINT64_C(0xbdc51dcf0690238f), UINT64_C(0x54907058ed4bb20f),
UINT64_C(0x63c9d8c1088ada0f), UINT64_C(0xe34193f4e814be8f), UINT64_C(0x9d8e643f1b69888f), UINT64_C(0x65c5e04df360322e),
UINT64_C(0x9be75b8e292c9309), UINT64_C(0x9bbe651410f95b6a), UINT64_C(0x7c1911e155a378b1), UINT64_C(0x795bd6ea044dc74f),
UINT64_C(0x09ee1a95829659ea), UINT64_C(0x278d598f0dc73337), UINT64_C(0xcb778abe1a9f586a), UINT64_C(0x30d2689d90db90d4),
UINT64_C(0x0783edfd91475be2), UINT64_C(0x753d78f1da6a7384), UINT64_C(0x5320e4ca63361496), UINT64_C(0xbbbda8ee29562c78),
UINT64_C(0xc8449548a7d5aeda), UINT64_C(0xe9b9553382e1bebc), UINT64_C(0xdec50af6da212d4e), UINT64_C(0x33b8f5c7f2e61c50),
UINT64_C(0xca92f19ed3c7c811), UINT64_C(0x960a448fb0c002c9), UINT64_C(0x37be6665db734df1), UINT64_C(0xa9f1615e224501e9),
UINT64_C(0x234639151a25ae51), UINT64_C(0x63744bf36c9ce6e9), UINT64_C(0xa90606c7c0f8ec51), UINT64_C(0x07f2aae2d636635f),
UINT64_C(0xe43666e3774e08da), UINT64_C(0x7f6d3173f655b19a), UINT64_C(0x0afb69b71dd56c5a), UINT64_C(0xa0e0f10af842521a),
UINT64_C(0xe347ba6ebf68df5a), UINT64_C(0xf2e0f9df9956709a), UINT64_C(0x1ee5309d96c80a5a), UINT64_C(0x63d5f64ae6256e9a),
UINT64_C(0x3e989fca7a39d62e), UINT64_C(0xd63edcac329a113e), UINT64_C(0x46ba2efe1b53c7de), UINT64_C(0xbaf9950e4a98c0dd),
UINT64_C(0x2a35b49d0aa50011), UINT64_C(0xf8471fea7f92ff16), UINT64_C(0xd6ab8ce16c28c531), UINT64_C(0x10c660fa282c1486),
UINT64_C(0x25a0534837ea1d7b), UINT64_C(0xc01f01cee8c580b0), UINT64_C(0x6e316a5e83a356e7), UINT64_C(0x2092ae80525c8fec),
UINT64_C(0x20fc78da59cc0133), UINT64_C(0x2ba7eed758a144c8), UINT64_C(0x51872088a998771f), UINT64_C(0x675ecf5854c4f564),
UINT64_C(0xb7379d18dd1e62e5), UINT64_C(0xad9797eafdffdb0d), UINT64_C(0xed1c2711957f50d5), UINT64_C(0x405be8745b26bc09),
UINT64_C(0x59018ac871fe7503), UINT64_C(0xf335c1ea150dbca9), UINT64_C(0x709180fda2712733), UINT64_C(0xe3d09cd3166720a1),
UINT64_C(0x5a470ddacc36a389), UINT64_C(0x607a98f407665d78), UINT64_C(0x3a9b2fbb054b7625), UINT64_C(0xe445df7d9fefde25),
UINT64_C(0x983c61a6cc896867), UINT64_C(0x0f0d4e07f4d76d15), UINT64_C(0xe5b45df09173c557), UINT64_C(0xb05f8d199bed9c05),
UINT64_C(0x9797f920065e2e73), UINT64_C(0xb9646eaa40acac13), UINT64_C(0x628cb06e7a224717), UINT64_C(0xd1e249956ad5290a),
UINT64_C(0xc85093c36dab20f9), UINT64_C(0x6a5b47cf106e105b), UINT64_C(0x0dc82a4e378a23e9), UINT64_C(0x02446c53397c7c5b),
UINT64_C(0x6f7fc10cd1e2e8dc), UINT64_C(0xd30f49442cda2dc1), UINT64_C(0x8111021f39481f20), UINT64_C(0xd2a5bfaf0d569dd5),
UINT64_C(0x87f112a293b32954), UINT64_C(0x3995f3273bc0f879), UINT64_C(0xaedc25c93e962338), UINT64_C(0x6f13267a4be673ed),
UINT64_C(0x339b139d8ef64803), UINT64_C(0xa933ffc9d3d3057e), UINT64_C(0x3c224cbc7690e3cf), UINT64_C(0xce4c667ec46c62d2),
UINT64_C(0xf2e794d587f401b1), UINT64_C(0xc8ed2b92766aa2e6), UINT64_C(0x89d730a5a5847775), UINT64_C(0xcf1d80e85afcb16a),
UINT64_C(0xbeb699cabd5d8fe5), UINT64_C(0x930bffb4d36ddbe5), UINT64_C(0xb9e01d7f0ecdbde5), UINT64_C(0x3d238e14959eede5),
UINT64_C(0x11c2888891497468), UINT64_C(0x10c863a9a0e44ca1), UINT64_C(0x7807fbbe8636bf44), UINT64_C(0x5221f7b90060c34d),
UINT64_C(0x1ff921473edfe1ef), UINT64_C(0x49ac0508b3a0daf5), UINT64_C(0x2af085672b17f623), UINT64_C(0x01f623eb89693591),
UINT64_C(0x89b019080b5ab275), UINT64_C(0xd338e4802cbd3f0d), UINT64_C(0xbc84a155b2299829), UINT64_C(0x9ade28258b24dae6),
UINT64_C(0x04e1cccaa690f775), UINT64_C(0x333ac3e6da369d30), UINT64_C(0x81b5f9cad4366d61), UINT64_C(0xdea19cf0182ea7e1),
UINT64_C(0x55ce529f8fe436b5), UINT64_C(0x4cd95f6c9c6add91), UINT64_C(0x4c73787f6869ada5), UINT64_C(0x983e3a097b3baea5),
UINT64_C(0xe15c000077107b86), UINT64_C(0x6f26a7f19886124d), UINT64_C(0x439b6e71b274828d), UINT64_C(0xe36a1ba734a58db3),
UINT64_C(0xfc07e29d5486eb78), UINT64_C(0x8df3c9d84b88a15b), UINT64_C(0xa62db3ae99ba3800), UINT64_C(0xfae130d706aef65f),
UINT64_C(0xa5b9882da2b4cd4c), UINT64_C(0xfe8485c9edf2e69a), UINT64_C(0x51542ffabb704ba3), UINT64_C(0xb61aaaf89b1e809a),
UINT64_C(0x7ee20cd20d2cd481), UINT64_C(0x6e2e683288539e66), UINT64_C(0x8310e3161e76c925), UINT64_C(0x36a0d9e73703bbb8),
UINT64_C(0x5b68768e65ab7b77), UINT64_C(0x5ffc3c230a3f8047), UINT64_C(0xa045faa3d3f67c3f), UINT64_C(0x8005dd41dc63e80f),
UINT64_C(0x9604ec2b20b18b1e), UINT64_C(0x4de551639ed6b9e7), UINT64_C(0x8bfd89f24eeb382e), UINT64_C(0x970dd1d6cc763019),
UINT64_C(0xcbb0e6bb85cccb86), UINT64_C(0x382e48476c7d2f0c), UINT64_C(0x0ca96e3e5e370c2e), UINT64_C(0xb7549c56e8089aae),
UINT64_C(0x65ae15698b6b46ad), UINT64_C(0xabeb4bce45065716), UINT64_C(0x3ca33f80664c04c5), UINT64_C(0xe78d58bfd0bac385),
UINT64_C(0x3541d1907d187a72), UINT64_C(0xf39d8878f3adcccd), UINT64_C(0xb3b48803539295aa), UINT64_C(0x6c0f27fb5707c5c6),
UINT64_C(0x4622c67ac169d22c), UINT64_C(0xe1bcee20f2ba798e), UINT64_C(0x876e22398ce1010c), UINT64_C(0x3b63003fec55fd35),
UINT64_C(0x3c91cc3ad2ca9ab3), UINT64_C(0x0d1ffeebc21ca79d), UINT64_C(0x3eeb3730eec7d62e), UINT64_C(0x11bac0c96c650cae),
UINT64_C(0x81e347aa8cfe0cad), UINT64_C(0x4be0d1774c6cd316), UINT64_C(0x57be59dd9e6ab0c5), UINT64_C(0x91e028a298a82985),
};

static void wr(Atari8Pokey *p,unsigned reg,unsigned v){CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v));}
int main(void)
{
    unsigned cases=0;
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
    printf("PASS: linked clock propagation: %u golden PAL/NTSC profiles, both directions, raw outputs/latches/IRQ/digital level, 2048 clocks each\n",cases);
    return 0;
}
