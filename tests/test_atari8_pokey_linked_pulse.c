#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Independently generated C012294 output transitions. 24 register-driven
 * traces; no internal timer state is imported. First eight pair transitions
 * include the initial long countdown and subsequent coupled reloads. */
int main(void)
{
    static const struct {unsigned initial;struct {unsigned cycle,value;} edges[8];} gold[2][4][3]={
{
{
{2,{{232,3},{235,1},{246,0},{502,1},{505,3},{516,2},{772,3},{775,1}}},
{2,{{232,3},{235,1},{270,0},{526,1},{529,3},{564,2},{820,3},{823,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{232,3},{235,1},{246,0},{502,1},{505,3},{516,2},{772,3},{775,1}}},
{2,{{232,3},{235,1},{270,0},{526,1},{529,3},{564,2},{820,3},{823,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{232,3},{235,1},{246,0},{502,1},{505,3},{516,2},{772,3},{775,1}}},
{2,{{232,3},{235,1},{270,0},{526,1},{529,3},{564,2},{820,3},{823,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{232,3},{235,1},{246,0},{502,1},{505,3},{516,2},{772,3},{775,1}}},
{2,{{232,3},{235,1},{270,0},{526,1},{529,3},{564,2},{820,3},{823,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
}
},
{
{
{2,{{258,3},{261,1},{272,0},{528,1},{531,3},{542,2},{798,3},{801,1}}},
{2,{{258,3},{261,1},{296,0},{552,1},{555,3},{590,2},{846,3},{849,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{258,3},{261,1},{272,0},{528,1},{531,3},{542,2},{798,3},{801,1}}},
{2,{{258,3},{261,1},{296,0},{552,1},{555,3},{590,2},{846,3},{849,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{258,3},{261,1},{272,0},{528,1},{531,3},{542,2},{798,3},{801,1}}},
{2,{{258,3},{261,1},{296,0},{552,1},{555,3},{590,2},{846,3},{849,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
},
{
{2,{{258,3},{261,1},{272,0},{528,1},{531,3},{542,2},{798,3},{801,1}}},
{2,{{258,3},{261,1},{296,0},{552,1},{555,3},{590,2},{846,3},{849,1}}},
{2,{{4,3},{17,2},{273,3},{276,1},{287,0},{543,1},{546,3},{557,2}}}
}
}
};
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned low=0;low<4;low+=2)
    for(unsigned slow=0;slow<2;++slow)for(unsigned d=1;d<=4;++d)for(unsigned change=0;change<3;++change){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        CHECK(atari8_pokey_write(&p,15,0));atari8_pokey_step(&p,64);
        uint8_t ctl=(uint8_t)((low?8u:16u)|slow);
        CHECK(atari8_pokey_write(&p,8,ctl));CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),7));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+2u),1));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+1u),0xaf));
        CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low+3u),0xaf));
        CHECK(atari8_pokey_write(&p,15,3));CHECK(atari8_pokey_write(&p,9,0));
        unsigned period=slow?114u:28u,initial=slow?30u:3u;
        unsigned pre=1000u+(period-d-(initial+1000u)%period+period)%period;
        atari8_pokey_step(&p,pre);CHECK(p.counter[low]>1u);
        unsigned expected=gold[slow][d-1u][change].initial,edge=0;
        CHECK(((unsigned)p.output[low]|((unsigned)p.output[low+1u]<<1))==expected);
        CHECK(atari8_pokey_write(&p,8,(uint8_t)(ctl|(low?0x20u:0x40u))));
        for(unsigned t=1;t<=8192u&&edge<8u;++t){
            if(change==1u&&t==2u)CHECK(atari8_pokey_write(&p,(uint8_t)(2u*low),31));
            if(change==2u&&t==3u)CHECK(atari8_pokey_write(&p,9,0));
            atari8_pokey_step(&p,1);
            if(t==gold[slow][d-1u][change].edges[edge].cycle){expected=gold[slow][d-1u][change].edges[edge].value;++edge;}
            CHECK(((unsigned)p.output[low]|((unsigned)p.output[low+1u]<<1))==expected);
        }
        CHECK(edge==8u);++cases;
    }
    printf("PASS: linked slow-to-fast pulse preservation: %u golden PAL/NTSC pair/divider/distance/AUDF/STIMER traces\n",cases);
    return 0;
}
