/* Independent fast-linked filter/STIMER comparison against pinned C012294.
 * Raw outputs and both filter latches are compared on every master clock,
 * including register-driven Init/STIMER preambles and repeated strobes.
 * No injected phases/counters. This does not accept analog PCM or IRQ timing.
 * --strict fails any case; --diagnostic retains every failing case. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v){ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,reg,v))exit(2);}
static unsigned difference(ad_pokey *r,const Atari8Pokey *p){unsigned d=0;
 for(unsigned ch=0;ch<4;++ch)if(r->out[ch]!=p->output[ch])d|=1u;
 for(unsigned ch=0;ch<2;++ch)if(r->highpass_latch[ch]!=p->filter_latch[ch])d|=2u;
 return d;
}
/* Expected fingerprints depend only on C012294 outputs, never native state. */
static uint64_t fingerprint(uint64_t h,const ad_pokey *p){
 unsigned bits=0;for(unsigned ch=0;ch<4;++ch)bits|=p->out[ch]<<ch;
 bits|=p->highpass_latch[0]<<4;bits|=p->highpass_latch[1]<<5;
 return (h^bits)*UINT64_C(1099511628211);
}
int main(int argc,char **argv){
 bool strict=argc==2&&!strcmp(argv[1],"--strict");
 bool golden=argc==2&&!strcmp(argv[1],"--golden");
 if(argc!=2||(!strict&&!golden&&strcmp(argv[1],"--diagnostic")))return 2;
unsigned frequencies[]={0,1,7,31,255};int repeats[]={-1,0,1,3};unsigned cases=0,bad=0,pref=0;unsigned long long clocks=0;
 for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)for(unsigned mode=0;mode<8;++mode)for(unsigned fi=0;fi<5;++fi)for(unsigned high=0;high<2;++high){
 ad_pokey base_r;Atari8Pokey base_p;ad_pokey_init(&base_r,1773447,48000);atari8_pokey_reset(&base_p,0);base_p.experimental_stimer=1;
 wr(&base_r,&base_p,15,0);ad_pokey_advance(&base_r,64);atari8_pokey_step(&base_p,64);unsigned low=pair*2,ctl=(pair?0x28u:0x50u)|slow|6u;
 wr(&base_r,&base_p,8,ctl);for(unsigned ch=0;ch<4;++ch){wr(&base_r,&base_p,2*ch,ch==low?frequencies[fi]:ch==low+1?high:7);wr(&base_r,&base_p,2*ch+1,(mode<<5)|15);}
 wr(&base_r,&base_p,15,3);wr(&base_r,&base_p,9,0);unsigned prebad=0;uint64_t h=UINT64_C(14695981039346656037);
 for(unsigned pre=0;pre<1140;++pre){ad_pokey_advance(&base_r,1);atari8_pokey_step(&base_p,1);prebad|=difference(&base_r,&base_p);h=fingerprint(h,&base_r);if(pre<1026)continue;
 for(unsigned ri=0;ri<4;++ri){ad_pokey r=base_r;Atari8Pokey p=base_p;unsigned mask=prebad?4:0,first=0;wr(&r,&p,9,0);
 for(unsigned t=0;t<64;++t){if(repeats[ri]>=0&&t==(unsigned)repeats[ri])wr(&r,&p,9,0);ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);h=fingerprint(h,&r);unsigned d=difference(&r,&p);if(d&&!first)first=t+1;mask|=d;++clocks;}
 if(prebad)++pref;
 if(mask){++bad;if(!golden)printf("BAD %u %u %u %u %u %u %u mask=%u first=%u\n",pair,slow,mode,fi,high,pre-1026,ri,mask,first);}++cases;
 }}
 if(golden)printf("UINT64_C(0x%016llx),\n",(unsigned long long)h);
 }
 if(!golden)printf("SUMMARY: cases=%u clocks=%llu preamble_bad=%u bad=%u\n",cases,clocks,pref,bad);
 return strict&&bad?1:0;}
