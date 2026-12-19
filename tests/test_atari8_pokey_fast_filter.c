/* Independent C012294 fingerprints for fast-linked high-pass/STIMER timing.
 * No foreign source is needed for this regression. All state is established
 * through register writes and clocks; includes preambles and repeated strobes. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_fast_filter_goldens.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while(0)

static void wr(Atari8Pokey *p,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value));
}

static uint64_t fingerprint(uint64_t hash,const Atari8Pokey *p)
{
    unsigned bits=0;
    for(unsigned ch=0;ch<4;++ch) bits|=p->output[ch]<<ch;
    bits|=p->filter_latch[0]<<4;
    bits|=p->filter_latch[1]<<5;
    return (hash^bits)*UINT64_C(1099511628211);
}

int main(void)
{
    const unsigned frequencies[]={0,1,7,31,255};
    const int repeats[]={-1,0,1,3};
    unsigned cases=0,groups=0;
    uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc) {
        unsigned index=0;
        for(unsigned pair=0;pair<2;++pair)
        for(unsigned slow=0;slow<2;++slow)
        for(unsigned mode=0;mode<8;++mode)
        for(unsigned fi=0;fi<5;++fi)
        for(unsigned high=0;high<2;++high) {
            Atari8Pokey base;
            atari8_pokey_reset(&base,ntsc!=0);
            base.experimental_stimer=true;
            wr(&base,15,0);
            atari8_pokey_step(&base,64);
            unsigned low=pair*2,ctl=(pair?0x28u:0x50u)|slow|6u;
            wr(&base,8,ctl);
            for(unsigned ch=0;ch<4;++ch) {
                wr(&base,2*ch,ch==low?frequencies[fi]:ch==low+1?high:7);
                wr(&base,2*ch+1,(mode<<5)|15);
            }
            wr(&base,15,3);
            wr(&base,9,0);
            uint64_t hash=UINT64_C(14695981039346656037);
            for(unsigned pre=0;pre<1140;++pre) {
                atari8_pokey_step(&base,1);
                ++clocks;
                hash=fingerprint(hash,&base);
                if(pre<1026) continue;
                for(unsigned ri=0;ri<4;++ri) {
                    Atari8Pokey p=base;
                    wr(&p,9,0);
                    for(unsigned t=0;t<64;++t) {
                        if(repeats[ri]>=0&&t==(unsigned)repeats[ri]) wr(&p,9,0);
                        atari8_pokey_step(&p,1);
                        ++clocks;
                        hash=fingerprint(hash,&p);
                    }
                    ++cases;
                }
            }
            if(hash!=fast_filter_goldens[index]) {
                fprintf(stderr,"FAIL fast-filter group=%u ntsc=%u actual=%016llx expected=%016llx\n",
                    index,ntsc,(unsigned long long)hash,(unsigned long long)fast_filter_goldens[index]);
                return 1;
            }
            ++index;
            ++groups;
        }
        CHECK(index==320);
    }
    printf("PASS: fast-linked filter/STIMER: %u PAL/NTSC groups, %u repeated-strobe cases, %llu clocks including preambles; raw outputs and both latches, C012294-only fingerprints\n",
        groups,cases,(unsigned long long)clocks);
    return 0;
}
