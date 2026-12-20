/* Legal-register POKEY unlink/relink diagnostic, not a passing audio gate.
 * Supply pinned C012294 externally; see atari8_pokey_reference_sources.json.
 * The raw vector includes every profile; stdout lists at most 160 failures.
 * Default/--strict returns 1 for mismatches; --diagnostic reports with 0. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "c012294.h"
#include "atari8_pokey_relink_anchors.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned value)
{ad_pokey_write(r,reg,value);if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value))exit(2);}
static unsigned difference(ad_pokey *r,const Atari8Pokey *p,unsigned mask)
{
 unsigned d=0,level=0;uint8_t irq;
 for(unsigned ch=0;ch<4;++ch){if(r->out[ch]!=p->output[ch])d|=1u;
  unsigned bit=r->out[ch]^(ch<2?r->highpass_latch[ch]:0);
  if((r->AUDC[ch]&16u)||bit)level+=r->AUDC[ch]&15u;}
 for(unsigned ch=0;ch<2;++ch)if(r->highpass_latch[ch]!=p->filter_latch[ch])d|=2u;
 if(!atari8_pokey_read(p,14,&irq))exit(2);
 if((irq^ad_pokey_read(r,R_IRQST))&mask)d|=4u;
 if(level!=atari8_pokey_level(p))d|=8u;
 return d;
}
static unsigned bits(unsigned f){return ((f&1u)?4u:0u)|((f&2u)?2u:0u);}
int main(int argc,char **argv)
{
 bool diagnostic=argc==3&&!strcmp(argv[1],"--diagnostic");
 if((argc!=2&&argc!=3)||(argc==3&&!diagnostic&&strcmp(argv[1],"--strict"))||
    (argc==2&&(!strcmp(argv[1],"--diagnostic")||!strcmp(argv[1],"--strict")))){
  fprintf(stderr,"Usage: %s [--strict|--diagnostic] NEW_MASK_FILE\n",argv[0]);return 2;
 }
 FILE *masks=fopen(argv[argc-1],"wbx");if(!masks){perror("mask file");return 2;}
 unsigned cases=0,bad=0,pre_bad=0,shown=0;uint64_t clocks=0;
 const unsigned modes[]={0,3,5,6};
 for(unsigned ai=0;ai<sizeof anchors/sizeof *anchors;++ai)for(unsigned mi=0;mi<4;++mi){
  const unsigned *c=anchors[ai];unsigned low=2*c[0],joined=(c[0]?0x28u:0x50u)|c[1],separate=(c[0]?0x20u:0x40u)|c[1];
  unsigned pre=2*((c[3]<<8)+c[2]+7u)+c[4];if(pre<5u)return 2;
  ad_pokey start;Atari8Pokey native;ad_pokey_init(&start,1773447,48000);atari8_pokey_reset(&native,false);native.experimental_stimer=true;
  wr(&start,&native,15,0);ad_pokey_advance(&start,64);atari8_pokey_step(&native,64);wr(&start,&native,8,joined);
  for(unsigned ch=0;ch<4;++ch){wr(&start,&native,2*ch,ch==low?c[2]:ch==low+1?c[3]:7u);wr(&start,&native,2*ch+1,(modes[mi]<<5)|15u);}wr(&start,&native,15,3);wr(&start,&native,9,0);wr(&start,&native,14,c[0]?4u:3u);
  unsigned initial_bad=0;
  for(unsigned t=0;t<pre-5u;++t){ad_pokey_advance(&start,1);atari8_pokey_step(&native,1);initial_bad|=difference(&start,&native,0);}
  for(unsigned age=0;age<6;++age)for(unsigned oldf=0;oldf<4;++oldf){
   ad_pokey prior=start;Atari8Pokey previous=native;unsigned premask=initial_bad;
   for(unsigned t=0;t<5u-age;++t){ad_pokey_advance(&prior,1);atari8_pokey_step(&previous,1);premask|=difference(&prior,&previous,0);}
   wr(&prior,&previous,8,joined|bits(oldf));
   for(unsigned t=0;t<age;++t){ad_pokey_advance(&prior,1);atari8_pokey_step(&previous,1);premask|=difference(&prior,&previous,0);}
   for(unsigned mutation=0;mutation<3;++mutation)for(unsigned newf=0;newf<4;++newf)for(unsigned post=0;post<4;++post)for(unsigned stimer=0;stimer<3;++stimer)for(unsigned route=0;route<4;++route){
    ad_pokey r=prior;Atari8Pokey p=previous;unsigned seen=0,first=0;
    if(mutation){wr(&r,&p,2*low,mutation==1u?255u-c[2]:c[2]);wr(&r,&p,2*(low+1),(c[3]+20u)&255u);}
    if(stimer==1u)wr(&r,&p,9,0);
    wr(&r,&p,8,separate|bits(newf));
    if(stimer==2u)wr(&r,&p,9,0);
    if(post==1u)wr(&r,&p,8,separate|6u);
    if(route==1u||route==2u)wr(&r,&p,8,joined|bits(newf));
    if(route==2u)wr(&r,&p,8,separate|bits(newf));
    for(unsigned t=0;t<64;++t){
     if(route==3u&&t==1u)wr(&r,&p,8,joined|bits(newf));
     if(route==3u&&t==2u)wr(&r,&p,8,separate|bits(newf));
     if(post==2u&&t==1u)wr(&r,&p,8,separate|6u);
     if(post==3u&&t==0u)wr(&r,&p,8,separate);
     if(post==3u&&t==1u)wr(&r,&p,8,separate|6u);
     ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);unsigned d=difference(&r,&p,c[0]?4u:3u);if(d&&!first)first=t+1u;seen|=d;++clocks;
    }
    if(fputc((int)(seen|(premask?16u:0u)),masks)==EOF)return 2;
    if(premask)++pre_bad;
    if(seen||premask){++bad;if(shown<160u){printf("BAD %u %u %u %u %u %u %u %u %u route=%u pre=%u mask=%u first=%u\n",ai,modes[mi],age,oldf,mutation,newf,post,stimer,c[4],route,premask,seen,first);++shown;}}
    ++cases;
   }
  }
 }
 if(fclose(masks))return 2;
 printf("SUMMARY cases=%u tail_clocks=%llu preamble_bad=%u bad=%u\n",cases,(unsigned long long)clocks,pre_bad,bad);return bad&&!diagnostic?1:0;
}
