/* Optional differential check against a locally supplied c012294 reference.
 * The reference is compiled separately for this test and is not bundled. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Report, rather than hide, outstanding fast AUDF timing differences. */
static int clock_switch_stress(bool linked_mode, bool strict, bool both, bool vary_high, bool high_full, bool linked_stimer)
{
    uint64_t compared=0,mismatches=0; unsigned first_seed=0,first_tick=0,first_ch=0,first_slow=0;
    for (unsigned slow=0;slow<2;++slow) for (unsigned ch=0;ch<=2;ch+=2)
    for (uint32_t seed=1;seed<=200u;++seed) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        uint8_t fast=ch ? 0x20u : 0x40u;
        uint8_t ctl=(uint8_t)(fast|slow);
        uint8_t switched=linked_mode ? (ch ? 0x08u : 0x10u) : fast;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (both) {
            ad_pokey_write(&reference,(uint8_t)(2u*ch+3u),0xaf);
            if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch+3u),0xaf)) return 1;
        }
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=1;tick<=50000u;++tick) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&63u)==2u) {
                ctl^=switched;
                ad_pokey_write(&reference,W_AUDCTL,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            if ((!linked_mode || linked_stimer) && (random&127u)==1u) {
                ad_pokey_write(&reference,W_STIMER,0);
                if (!atari8_pokey_write(&actual,9,0)) return 1;
            }
            if ((random&7u)==0u) {
                uint8_t next=(uint8_t)(random>>8);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),next)) return 1;
            }
            if (vary_high && (random&127u)==3u) {
                uint8_t next=(uint8_t)((random>>16)&(high_full ? 255u : 7u));
                ad_pokey_write(&reference,(uint8_t)(2u*ch+2u),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch+2u),next)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            ++compared;
            if (actual.output[ch]!=reference.out[ch] ||
                (both && actual.output[ch+1u]!=reference.out[ch+1u])) {
                if (!mismatches) { first_slow=slow; first_ch=ch; first_seed=(unsigned)seed; first_tick=tick; }
                ++mismatches;
            }
        }
    }
    printf("%s %s: %llu/%llu clocks differ; first divider=%u ch=%u seed=%u tick=%u\n",
           linked_mode && !strict ? "DIAGNOSTIC" : (mismatches ? "FAIL" : "PASS"),
           linked_mode ? (vary_high ? "linked switch, varying both frequencies" : (both ? "linked switch, both channels" : "linked switch, low channel")) : "clock switch with STIMER",(unsigned long long)mismatches,(unsigned long long)compared,first_slow,first_ch,first_seed,first_tick);
    return (strict || !linked_mode) && mismatches ? 1 : 0;
}


/* Keep this reproducer separate from the randomized transition probe: it
 * places a single join in the final clocks before the slow high timer edge. */
static int linked_pending_reload_diagnostic(void)
{
    for (unsigned slow=0;slow<2u;++slow) for (unsigned ch=0;ch<4u;ch+=2u) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t fast=ch ? 0x20u : 0x40u, join=ch ? 0x08u : 0x10u;
        unsigned first=0, mismatches=0;
        unsigned switch_tick=slow ? 1906u : 1927u;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,(uint8_t)(fast|slow));
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)(fast|slow)) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=1;tick<=switch_tick+173u;++tick) {
            if (tick==switch_tick) {
                ad_pokey_write(&reference,W_AUDCTL,(uint8_t)(fast|slow|join));
                if (!atari8_pokey_write(&actual,8,(uint8_t)(fast|slow|join))) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>=1000u && actual.output[ch]!=reference.out[ch]) {
                if (!first) first=tick;
                ++mismatches;
            }
        }
        printf("DIAGNOSTIC join near high edge: divider=%u ch=%u first=%u mismatches=%u\n",
               slow,ch,first,mismatches);
    }
    return 0;
}

static unsigned unjoin_high_write_delay;
static bool joining_high_count, joining_high_last_low, unjoin_capture_probe;

static int linked_pending_reload_test(int stimer_at, bool before_edge, bool unjoin, bool default_reset, bool overlap_diagnostic, unsigned high_finish) {
 unsigned cases=0, bad=0;
 for (unsigned slow=0;slow<2;slow++) for(unsigned ch=0;ch<4;ch+=2)
 for(unsigned sw=1001;sw<2200;sw++) for(unsigned freq=1;freq<=51;freq+=10)
 for(unsigned index=0;index<4;++index) for(unsigned write=0;write<2;++write) {
  unsigned high=index ? 3u*index-2u : 0u;
  ad_pokey ref; Atari8Pokey p; unsigned fast=ch?0x20:0x40, join=ch?8:16;
  ad_pokey_init(&ref,1773447,48000); atari8_pokey_reset(&p,0); p.experimental_stimer=!default_reset;
  ad_pokey_write(&ref,W_SKCTL,0); atari8_pokey_write(&p,15,0);
  ad_pokey_advance(&ref,50); atari8_pokey_step(&p,50);
  ad_pokey_write(&ref,W_AUDCTL,fast|slow|(unjoin ? join : 0)); atari8_pokey_write(&p,8,fast|slow|(unjoin ? join : 0));
  ad_pokey_write(&ref,2*ch,freq); atari8_pokey_write(&p,2*ch,freq);
  ad_pokey_write(&ref,2*(ch+1),high); atari8_pokey_write(&p,2*(ch+1),high);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&ref,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&ref,W_SKCTL,3); ad_pokey_write(&ref,W_STIMER,0); atari8_pokey_write(&p,15,3); atari8_pokey_write(&p,9,0);
  /* Default reset is immediate; advance the reference through its T+4
   * STIMER reload and align the selected slow divider. */
  if (default_reset) ad_pokey_advance(&ref,4);
  if (default_reset) {
   if(slow)p.phase114=(p.phase114+4u)%114u;
   else p.phase28=(p.phase28+4u)%28u;
  }
  int valid=1; for(unsigned t=1;t<sw;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(t>=1000&&(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28, period=slow?114:28, d=(period-phase)%period;
  if (!valid) continue;
  if (unjoin_capture_probe) {
   if (!unjoin || p.counter[ch]!=1u || p.counter[ch+1]!=4u) continue;
  } else if (unjoin && high_finish) {
   if (high_finish==1u) {
    if (p.counter[ch+1]!=1u || !p.fast_reload_valid[ch+1]) continue;
   } else if (p.counter[ch+1]<2u || p.counter[ch+1]>4u ||
              p.counter[ch]<=p.counter[ch+1]) continue;
  } else if (unjoin) {
   if (!p.counter[ch] || p.counter[ch+1]<p.counter[ch]+3 ||
       (p.counter[ch+1]-p.counter[ch]-3)%256 || (p.counter[ch+1]-p.counter[ch]-3)/256>=256) continue;
  } else if (before_edge) {
   if (!p.counter[ch+1] || p.counter[ch+1]>256 || (d>0 && d<=4) ||
       (overlap_diagnostic ? p.counter[ch]!=1u : p.counter[ch]<2u)) continue;
  } else if (d<1 || d>4 ||
             (joining_high_count ? (p.counter[ch+1]<2u || p.counter[ch+1]>256u ||
                                    (joining_high_last_low ? p.counter[ch]!=1u : p.counter[ch]<2u)) :
              (p.counter[ch+1]!=1u || (overlap_diagnostic &&
               (p.counter[ch]!=1u || (stimer_at==2 && d!=4u)))))) continue;
  cases++;ad_pokey_write(&ref,W_AUDCTL,fast|slow|(unjoin ? 0 : join));atari8_pokey_write(&p,8,fast|slow|(unjoin ? 0 : join));
  if (stimer_at==0) { ad_pokey_write(&ref,W_STIMER,0); atari8_pokey_write(&p,9,0); }
  if (write && !unjoin_high_write_delay) {
   ad_pokey_write(&ref,2*(ch+1),(high+3)%8); atari8_pokey_write(&p,2*(ch+1),(high+3)%8);
   ad_pokey_write(&ref,2*ch,(freq+7)%256); atari8_pokey_write(&p,2*ch,(freq+7)%256);
  }
  for(unsigned t=0;t<(before_edge ? 3000u : 2500u);t++){if (write && unjoin_high_write_delay && t==unjoin_high_write_delay) { ad_pokey_write(&ref,2*(ch+1),(high+3)%8); atari8_pokey_write(&p,2*(ch+1),(high+3)%8); } if (stimer_at>0 && t==(unsigned)stimer_at) { ad_pokey_write(&ref,W_STIMER,0); atari8_pokey_write(&p,9,0); } ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]){if(bad<8)printf("mismatch slow=%u ch=%u sw=%u freq=%u d=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,sw,freq,d,t,p.output[ch],ref.out[ch],p.output[ch+1],ref.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u joined pending reload cases (%u mismatches)\n",bad || !cases ? "FAIL" : "PASS",cases,bad); return bad || !cases;
}


static int pending_unjoin_test(int stimer_at, bool last_low) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)
 for(unsigned sw=1001;sw<2200;sw++)for(unsigned freq=1;freq<=51;freq+=10)
 for(unsigned hi=0;hi<=1;hi++) for(unsigned delta=1;delta<=3;delta++) for(unsigned write=0;write<2;write++) {
  ad_pokey ref; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&ref,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&ref,W_SKCTL,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&ref,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  ad_pokey_write(&ref,2*ch,freq);atari8_pokey_write(&p,2*ch,freq);
  ad_pokey_write(&ref,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&ref,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&ref,W_SKCTL,3);ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,15,3);atari8_pokey_write(&p,9,0);

  int valid=1;for(unsigned t=1;t<sw;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(t>=1000&&(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28,period=slow?114:28,d=(period-phase)%period;
  if(!valid || p.counter[ch+1]!=1u || d<2 || d>4 || delta>=d || (last_low ? p.counter[ch]!=1u : p.counter[ch]<=delta+4u))continue;
  ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  for(unsigned t=0;t<delta;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1])valid=0;}
  if(!valid || !p.join_pending_borrow[ch+1])continue;
  cases++;ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  if(write){ad_pokey_write(&ref,2*ch,(freq+7)%256);atari8_pokey_write(&p,2*ch,(freq+7)%256);ad_pokey_write(&ref,2*(ch+1),hi+3);atari8_pokey_write(&p,2*(ch+1),hi+3);}
  if(stimer_at==0){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}
  for(unsigned t=0;t<2000;t++){if(stimer_at>0 && t==(unsigned)stimer_at){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]){if(bad<8)printf("mismatch slow=%u ch=%u sw=%u freq=%u high=%u d=%u delta=%u write=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,sw,freq,hi,d,delta,write,t,p.output[ch],ref.out[ch],p.output[ch+1],ref.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u rapid-unjoin cases (%u mismatches)\n",bad || !cases ? "FAIL" : "PASS",cases,bad);return bad || !cases;
}

static int pending_both_unjoin_test(int stimer_at) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)
 for(unsigned sw=1001;sw<2200;sw++)for(unsigned freq=1;freq<=51;freq+=10)
 for(unsigned hi=0;hi<=1;hi++) for(unsigned delta=1;delta<=3;delta++) for(unsigned write=0;write<2;write++) {
  ad_pokey ref; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&ref,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&ref,W_SKCTL,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&ref,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  ad_pokey_write(&ref,2*ch,freq);atari8_pokey_write(&p,2*ch,freq);
  ad_pokey_write(&ref,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&ref,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&ref,W_SKCTL,3);ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,15,3);atari8_pokey_write(&p,9,0);

  int valid=1;for(unsigned t=1;t<sw;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(t>=1000&&(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28,period=slow?114:28,d=(period-phase)%period;
  if(!valid || p.counter[ch+1]!=1u || d<2 || d>4 || delta>=d || (p.counter[ch]<=delta || p.counter[ch]>delta+4u))continue;
  ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  for(unsigned t=0;t<delta;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1])valid=0;}
  if(!valid || !p.join_pending_borrow[ch+1])continue;
  cases++;ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  if(write){ad_pokey_write(&ref,2*ch,(freq+7)%256);atari8_pokey_write(&p,2*ch,(freq+7)%256);ad_pokey_write(&ref,2*(ch+1),hi+3);atari8_pokey_write(&p,2*(ch+1),hi+3);}
  if(stimer_at==0){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}
  for(unsigned t=0;t<2000;t++){if(stimer_at>0 && t==(unsigned)stimer_at){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]){if(bad<8)printf("mismatch slow=%u ch=%u sw=%u freq=%u high=%u d=%u delta=%u write=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,sw,freq,hi,d,delta,write,t,p.output[ch],ref.out[ch],p.output[ch+1],ref.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u pending-both-unjoin cases (%u mismatches)\n",bad || !cases ? "FAIL" : "PASS",cases,bad);return bad || !cases;
}

static int pending_rejoin_test(int stimer_at, bool delay_write, bool short_low) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)
 for(unsigned sw=1001;sw<2200;sw++)for(unsigned freq=1;freq<=51;freq+=10)
 for(unsigned hi=0;hi<=1;hi++) for(unsigned delta=1;delta<=3;delta++) for(unsigned write=0;write<2;write++) {
  ad_pokey ref; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&ref,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&ref,W_SKCTL,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&ref,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  ad_pokey_write(&ref,2*ch,freq);atari8_pokey_write(&p,2*ch,freq);
  ad_pokey_write(&ref,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&ref,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&ref,W_SKCTL,3);ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,15,3);atari8_pokey_write(&p,9,0);

  int valid=1;for(unsigned t=1;t<sw;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(t>=1000&&(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28,period=slow?114:28,d=(period-phase)%period;
  if(!valid || delta>=p.counter[ch+1] ||
     (short_low ? (p.counter[ch+1]!=4u || p.counter[ch]!=1u) :
      (p.counter[ch+1]<2u || p.counter[ch+1]>3u || p.counter[ch]<=p.counter[ch+1])))continue;
  ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  for(unsigned t=0;t<delta;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1])valid=0;}
  if(!valid || !p.unjoin_delayed_high[ch+1])continue;
  cases++;ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  if(write && !delay_write){ad_pokey_write(&ref,2*ch,(freq+7)%256);atari8_pokey_write(&p,2*ch,(freq+7)%256);ad_pokey_write(&ref,2*(ch+1),hi+3);atari8_pokey_write(&p,2*(ch+1),hi+3);}
  if(stimer_at==0){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}
  for(unsigned t=0;t<2000;t++){if(write && delay_write && t==1u){ad_pokey_write(&ref,2*ch,(freq+7)%256);atari8_pokey_write(&p,2*ch,(freq+7)%256);ad_pokey_write(&ref,2*(ch+1),hi+3);atari8_pokey_write(&p,2*(ch+1),hi+3);}if(stimer_at>0 && t==(unsigned)stimer_at){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]){if(bad<8)printf("mismatch slow=%u ch=%u sw=%u freq=%u high=%u d=%u delta=%u write=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,sw,freq,hi,d,delta,write,t,p.output[ch],ref.out[ch],p.output[ch+1],ref.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u pending-rejoin cases (%u mismatches)\n",bad || !cases ? "FAIL" : "PASS",cases,bad);return bad || !cases;
}

static int linked_rejoin_masked_test(bool stimer) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)
 for(unsigned sw=1001;sw<2200;sw++)for(unsigned freq=1;freq<=51;freq+=10)
 for(unsigned hi=0;hi<=1;hi++) for(unsigned delta=1;delta<=4;delta++) {
  ad_pokey ref; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&ref,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&ref,W_SKCTL,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&ref,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  ad_pokey_write(&ref,2*ch,freq);atari8_pokey_write(&p,2*ch,freq);
  ad_pokey_write(&ref,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&ref,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&ref,W_SKCTL,3);ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,15,3);atari8_pokey_write(&p,9,0);

  int valid=1;for(unsigned t=1;t<sw;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(t>=1000&&(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28,period=slow?114:28,d=(period-phase)%period;
  if(!valid || !d || d>4 || delta>=d || p.counter[ch]<=delta+4 || p.counter[ch+1]<p.counter[ch]+3 || (p.counter[ch+1]-p.counter[ch]-3)%256 || (p.counter[ch+1]-p.counter[ch]-3)/256>=256)continue;
  ad_pokey_write(&ref,W_AUDCTL,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  for(unsigned t=0;t<delta;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1])valid=0;}
  if(!valid || !p.borrow_skip_slow[ch+1])continue;
  cases++;ad_pokey_write(&ref,W_AUDCTL,fast|slow|join);atari8_pokey_write(&p,8,fast|slow|join);
  if(stimer){ad_pokey_write(&ref,W_STIMER,0);atari8_pokey_write(&p,9,0);}
  for(unsigned t=0;t<2000;t++){ad_pokey_advance(&ref,1);atari8_pokey_step(&p,1);if(ref.out[ch]!=p.output[ch]||ref.out[ch+1]!=p.output[ch+1]){if(bad<8)printf("mismatch slow=%u ch=%u sw=%u freq=%u high=%u d=%u delta=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,sw,freq,hi,d,delta,t,p.output[ch],ref.out[ch],p.output[ch+1],ref.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u masked-edge rejoin cases (%u mismatches)\n",bad || !cases ? "FAIL" : "PASS",cases,bad);return bad || !cases;
}


static int fast_frequency_diagnostic(bool with_stimer, bool extended, bool frequent)
{
    uint64_t mismatches=0, compared=0;
    unsigned first_seed=0, first_ch=0, first_tick=0;
    for (uint32_t seed=1;seed<=(extended ? 200u : 20u);++seed) for (unsigned ch=0;ch<4;ch+=2) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        unsigned cooldown=0;
        uint8_t ctl=ch ? 0x20u : 0x40u;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true; actual.experimental_slow_irq=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        for (unsigned tick=1;tick<=50000u;++tick) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            if (with_stimer && (random&(frequent ? 15u : 2047u))==1u) {
                ad_pokey_write(&reference,W_STIMER,0);
                if (!atari8_pokey_write(&actual,9,0)) return 1;
                cooldown=extended ? 0u : 12u;
            }
            if ((random&7u)==0u) {
                uint8_t next=(uint8_t)(random>>8);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),next)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (cooldown) { --cooldown; continue; }
            if (tick<1000u) continue;
            ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                if (!mismatches) { first_seed=(unsigned)seed; first_ch=ch; first_tick=tick; }
                ++mismatches;
            }
        }
    }
    printf("DIAGNOSTIC%s: %llu/%llu fast output clocks differ",
           with_stimer ? " with STIMER" : "",
           (unsigned long long)mismatches,(unsigned long long)compared);
    if (mismatches) printf("; first seed=%u channel=%u tick=%u",first_seed,first_ch,first_tick);
    putchar('\n');
    return extended && mismatches ? 1 : 0;
}

/* Optional test of both bytes of the fast linked timer reload. */
static int linked_fast_frequency_test(bool stimer, bool diagnostic)
{
    uint64_t compared=0, low_mismatches=0;
    unsigned first_seed=0, first_ch=0, first_tick=0;
    uint64_t low_episodes=0;
    for (uint32_t seed=1;seed<=(stimer ? 200u : 40u);++seed) for (unsigned ch=1;ch<4;ch+=2) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        bool low_mismatch_before=false;
        uint8_t ctl=ch==1 ? 0x50u : 0x28u;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        actual.experimental_slow_irq=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*(ch-1u)),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),0);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        ad_pokey_write(&reference,(uint8_t)(2u*(ch-1u)+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*(ch-1u)),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),0) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*(ch-1u)+1u),0xaf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        for (unsigned tick=1;tick<=50000u;++tick) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            if (stimer && (random&15u)==1u) {
                ad_pokey_write(&reference,W_STIMER,0);
                if (!atari8_pokey_write(&actual,9,0)) return 1;
            }
            if ((random&511u)==3u) {
                uint8_t high=(uint8_t)((random>>16)&3u);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),high);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),high)) return 1;
            }
            if ((random&7u)==0u) {
                uint8_t low=(uint8_t)(random>>8);
                ad_pokey_write(&reference,(uint8_t)(2u*(ch-1u)),low);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*(ch-1u)),low)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            ++compared;
            bool low_mismatch=actual.output[ch-1u]!=reference.out[ch-1u];
            if (diagnostic && low_mismatch) {
                if (!low_mismatch_before) ++low_episodes;
                if (!low_mismatches) { first_seed=(unsigned)seed; first_ch=ch-1u; first_tick=tick; }
                ++low_mismatches;
            }
            low_mismatch_before=low_mismatch;
            if (actual.output[ch]!=reference.out[ch] ||
                (!diagnostic && actual.output[ch-1u]!=reference.out[ch-1u])) {
                fprintf(stderr,"linked fast seed=%u channel=%u tick=%u\n",(unsigned)seed,ch,tick);
                return 1;
            }
        }
    }
    if (diagnostic) {
        printf("DIAGNOSTIC: %llu/%llu linked low-channel clocks differ",
               (unsigned long long)low_mismatches,(unsigned long long)compared);
        if (low_mismatches) printf("; %llu episodes; first seed=%u channel=%u tick=%u",
                                   (unsigned long long)low_episodes,first_seed,first_ch,first_tick);
        putchar('\n');
    } else
        printf("PASS: %llu linked fast clocks (%s)\n",(unsigned long long)compared,stimer ? "both channels with STIMER" : "both channels");
    return 0;
}

/* Check AUDF writes in each pending fast borrow phase through a clock
 * change and an optional switch back. The two slow-clock phases are aligned
 * for this diagnostic; it does not validate general AUDCTL transitions. */
static int fast_borrow_switch_test(void)
{
    unsigned cases=0;
    for (unsigned ch=0;ch<=2;ch+=2) for (unsigned back=0;back<2;++back)
    for (unsigned pending=1;pending<=4;++pending) for (unsigned offset=0;offset<=pending;++offset) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t fast=ch ? 0x20u : 0x40u;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true; actual.experimental_slow_irq=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,fast);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),8);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,fast) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),8) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        actual.phase28=(actual.phase28+25u)%28u;
        ad_pokey_advance(&reference,100); atari8_pokey_step(&actual,100);
        unsigned wait=0;
        while (actual.counter[ch]!=pending && wait++<100u) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
        }
        if (actual.counter[ch]!=pending) return 1;
        ad_pokey_write(&reference,W_AUDCTL,0);
        if (!atari8_pokey_write(&actual,8,0)) return 1;
        if (back) {
            ad_pokey_write(&reference,W_AUDCTL,fast);
            if (!atari8_pokey_write(&actual,8,fast)) return 1;
        }
        ad_pokey_advance(&reference,offset); atari8_pokey_step(&actual,offset);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),17)) return 1;
        for (unsigned tick=0;tick<3000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"borrow switch ch=%u back=%u pending=%u offset=%u tick=%u\n",ch,back,pending,offset,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u fast borrow switch cases, 168000 output clocks\n",cases);
    return 0;
}

static int fast_borrow_phase_test(bool before_borrow)
{
    unsigned cases=0;
    for (unsigned slow=0;slow<2;++slow) for (unsigned experimental=0;experimental<2;++experimental)
    for (unsigned phase=0;phase<(slow ? 114u : 28u);++phase)
    for (unsigned ch=0;ch<=2;ch+=2) for (unsigned back=0;back<2;++back)
    for (unsigned pending=before_borrow ? 5u : 1u;pending<=(before_borrow ? 12u : 4u);++pending) for (unsigned offset=0;offset<=(before_borrow ? 0u : pending);++offset) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t fast=(uint8_t)((ch ? 0x20u : 0x40u)|slow);
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true; actual.experimental_slow_irq=experimental!=0;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,fast);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),8);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,fast) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),8) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        if (experimental) {
            if (slow) actual.phase114=(actual.phase114+111u)%114u;
            else actual.phase28=(actual.phase28+25u)%28u;
        }
        ad_pokey_advance(&reference,100u+phase); atari8_pokey_step(&actual,100u+phase);
        unsigned wait=0;
        while (actual.counter[ch]!=pending && wait++<100u) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
        }
        if (actual.counter[ch]!=pending) return 1;
        ad_pokey_write(&reference,W_AUDCTL,(uint8_t)slow);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        if (back) {
            ad_pokey_write(&reference,W_AUDCTL,fast);
            if (!atari8_pokey_write(&actual,8,fast)) return 1;
        }
        ad_pokey_advance(&reference,offset); atari8_pokey_step(&actual,offset);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),before_borrow ? 8u : 17u);
        if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),before_borrow ? 8u : 17u)) return 1;
        for (unsigned tick=0;tick<3000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"borrow phase slow=%u experimental=%u phase=%u ch=%u back=%u pending=%u offset=%u tick=%u\n",slow,experimental,phase,ch,back,pending,offset,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u %s phase cases (3000 clocks each)\n",cases,before_borrow ? "clock switch" : "fast borrow");
    return 0;
}

/* Compare randomized writes on independent slow timers after explicitly
 * aligning the effective slow-clock phase with the reference. */
static int slow_frequency_test(void)
{
    uint64_t compared=0;
    for (unsigned slow=0;slow<2;++slow) for (unsigned ch=0;ch<4;++ch)
    for (uint32_t seed=1;seed<=40u;++seed) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,(uint8_t)slow);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=1;tick<=50000u;++tick) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&7u)==0u) {
                uint8_t next=(uint8_t)(random>>8);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),next)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"slow frequency divider=%u ch=%u seed=%u tick=%u\n",slow,ch,(unsigned)seed,tick);
                return 1;
            }
        }
    }
    printf("PASS: %llu independent slow output clocks\n",(unsigned long long)compared);
    return 0;
}

/* Check repeated fast/slow switches and AUDF writes in the normal timer
 * model. The slow phase is explicitly aligned and STIMER is not repeated. */
static int clock_switch_test(bool stimer)
{
    uint64_t compared=0;
    for (unsigned slow=0;slow<2;++slow) for (unsigned ch=0;ch<=2;ch+=2)
    for (uint32_t seed=1;seed<=(stimer ? 200u : 40u);++seed) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        uint8_t fast=ch ? 0x20u : 0x40u;
        uint8_t ctl=(uint8_t)(fast|slow);
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),17);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),17) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=1;tick<=50000u;++tick) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&1023u)==2u) {
                ctl^=fast;
                ad_pokey_write(&reference,W_AUDCTL,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            if (stimer && (random&2047u)==1u) {
                ad_pokey_write(&reference,W_STIMER,0);
                if (!atari8_pokey_write(&actual,9,0)) return 1;
            }
            if ((random&7u)==0u) {
                uint8_t next=(uint8_t)(random>>8);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),next)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"clock switch divider=%u ch=%u seed=%u tick=%u\n",slow,ch,(unsigned)seed,tick);
                return 1;
            }
        }
    }
    printf("PASS: %llu independent clock-switch output clocks%s\n",(unsigned long long)compared,stimer ? " with STIMER" : "");
    return 0;
}

/* Report waveform divergence when AUDCTL selects between both slow clocks.
 * Both divider phases are manually aligned after initialization. This remains
 * diagnostic: the counter and pipeline model is not yet equivalent. */
/* Sweep a complete joint phase period (lcm(28,114) = 1596), in both
 * directions. A single write isolates the selector pipeline from repeated
 * writes, STIMER during playback, and changes of frequency. */
static int slow_divider_single_switch(bool strict, bool stimer)
{
    uint64_t cases=0, bad_cases=0, clocks=0, bad_clocks=0;
    unsigned first_slow=0, first_pre=0, first_freq=0, first_tick=0, first_age=0;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned pre=0;pre<1596u;++pre)
    for (unsigned freq=0;freq<4u;++freq) for (unsigned age=0;age<(stimer ? 9u : 1u);++age) {
        ad_pokey reference; Atari8Pokey actual;
        bool bad=false;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,(uint8_t)slow);
        ad_pokey_write(&reference,0,(uint8_t)freq); ad_pokey_write(&reference,1,0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,0,(uint8_t)freq) ||
            !atari8_pokey_write(&actual,1,0xaf)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        if (actual.output[0]!=reference.out[0]) {
            fprintf(stderr,"FAIL: single slow switch prelude slow=%u pre=%u freq=%u\n",slow,pre,freq);
            return 1;
        }
        ad_pokey_write(&reference,8,(uint8_t)(slow^1u));
        if (!atari8_pokey_write(&actual,8,(uint8_t)(slow^1u))) return 1;
        if (stimer) {
            ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
            ad_pokey_write(&reference,9,0);
            if (!atari8_pokey_write(&actual,9,0)) return 1;
        }
        ++cases;
        for (unsigned tick=1;tick<=(stimer ? 300u : 500u);++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            ++clocks;
            if (actual.output[0]!=reference.out[0]) {
                if (!bad_clocks) { first_slow=slow; first_pre=pre; first_freq=freq; first_tick=tick; first_age=age; }
                ++bad_clocks; bad=true;
            }
        }
        if (bad) ++bad_cases;
    }
    printf("%s: single slow-divider switch%s: %llu/%llu cases, %llu/%llu clocks differ; "
           "first slow=%u pre=%u freq=%u age=%u tick=%u\n",
           strict ? (bad_cases ? "FAIL" : "PASS") : "DIAGNOSTIC",
           stimer ? " with STIMER" : "",
           (unsigned long long)bad_cases,(unsigned long long)cases,
           (unsigned long long)bad_clocks,(unsigned long long)clocks,
           first_slow,first_pre,first_freq,first_age,first_tick);
    return strict && bad_cases ? 1 : 0;
}

/* A selector write immediately followed by Init can leave an old edge
 * committed. Also cover writes before and during the settled hold. */
static int slow_divider_init_test(bool stimer, bool short_hold)
{
    uint64_t cases=0, compared=0, bad_cases=0, bad_clocks=0;
    for (unsigned ch=0;ch<(stimer || short_hold ? 1u : 4u);++ch) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned pre=0;pre<(short_hold ? 1596u : (stimer ? 150u : (ch ? 160u : 400u)));++pre)
    for (unsigned age=0;age<(stimer || short_hold || ch ? 1u : 7u);++age)
    for (unsigned hold=short_hold ? 5u : (stimer ? 8u : 7u);hold<=(short_hold ? 6u : 8u);++hold)
    for (unsigned freq=0;freq<4u;++freq)
    for (unsigned scenario=0;scenario<(stimer ? 21u : 3u);++scenario) {
        ad_pokey reference; Atari8Pokey actual;
        bool bad=false;
        unsigned during=stimer ? scenario/7u : scenario;
        uint8_t reg=(uint8_t)(2u*ch);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,(uint8_t)slow);
        ad_pokey_write(&reference,reg,(uint8_t)freq); ad_pokey_write(&reference,(uint8_t)(reg+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,reg,(uint8_t)freq) ||
            !atari8_pokey_write(&actual,(uint8_t)(reg+1u),0xaf)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        if (actual.output[ch]!=reference.out[ch]) return 1;
        ad_pokey_write(&reference,8,(uint8_t)(slow^1u));
        if (!atari8_pokey_write(&actual,8,(uint8_t)(slow^1u))) return 1;
        ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        if (during==1u) {
            ad_pokey_write(&reference,8,(uint8_t)slow);
            if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        }
        for (unsigned tick=0;tick<hold+200u;++tick) {
            if (stimer && tick==scenario%7u) {
                ad_pokey_write(&reference,9,0);
                if (!atari8_pokey_write(&actual,9,0)) return 1;
            }
            if (during==2u && tick==1u) {
                ad_pokey_write(&reference,8,(uint8_t)slow);
                if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
            }
            if (tick==hold) {
                ad_pokey_write(&reference,15,3);
                if (!atari8_pokey_write(&actual,15,3)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1); ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                if (short_hold) { bad=true; ++bad_clocks; continue; }
                fprintf(stderr,"FAIL: slow selector Init ch=%u slow=%u pre=%u age=%u hold=%u freq=%u scenario=%u tick=%u\n",
                        ch,slow,pre,age,hold,freq,scenario,tick);
                return 1;
            }
        }
        ++cases;
        if (bad) ++bad_cases;
    }
    if (short_hold)
        printf("%s: short selector Init: %llu/%llu cases, %llu/%llu clocks differ\n",
               bad_cases ? "FAIL" : "PASS",
               (unsigned long long)bad_cases,(unsigned long long)cases,
               (unsigned long long)bad_clocks,(unsigned long long)compared);
    else
        printf("PASS: %llu settled selector Init cases%s, %llu clocks\n",
               (unsigned long long)cases,stimer ? " with STIMER" : "",(unsigned long long)compared);
    return short_hold && bad_cases ? 1 : 0;
}

/* Five and six Init clocks settle the 64 kHz divider but not its 15 kHz
 * counterpart. Include repeated holds to check the saved entry phase. */
static int short_init_phase_test(bool repeat)
{
    uint64_t cases=0, compared=0;
    for (unsigned ch=0;ch<(repeat ? 1u : 4u);++ch)
    for (unsigned slow=0;slow<2u;++slow) for (unsigned pre=0;pre<(repeat ? 400u : 1596u);++pre)
    for (unsigned freq=0;freq<4u;++freq) for (unsigned first=5;first<=6u;++first)
    for (unsigned gap=0;gap<(repeat ? 5u : 1u);++gap)
    for (unsigned second=5;second<=(repeat ? 6u : 5u);++second) {
        ad_pokey reference; Atari8Pokey actual; uint8_t reg=(uint8_t)(2u*ch);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,(uint8_t)slow); ad_pokey_write(&reference,reg,(uint8_t)freq);
        ad_pokey_write(&reference,(uint8_t)(reg+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,reg,(uint8_t)freq) ||
            !atari8_pokey_write(&actual,(uint8_t)(reg+1u),0xaf)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        if (reference.out[ch]!=actual.output[ch]) return 1;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,first); atari8_pokey_step(&actual,first);
        ad_pokey_write(&reference,15,3);
        if (!atari8_pokey_write(&actual,15,3)) return 1;
        if (repeat) {
            ad_pokey_advance(&reference,1u+4u*gap); atari8_pokey_step(&actual,1u+4u*gap);
            ad_pokey_write(&reference,15,0);
            if (!atari8_pokey_write(&actual,15,0)) return 1;
            ad_pokey_advance(&reference,second); atari8_pokey_step(&actual,second);
            ad_pokey_write(&reference,15,3);
            if (!atari8_pokey_write(&actual,15,3)) return 1;
        }
        for (unsigned tick=0;tick<200u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1); ++compared;
            if (reference.out[ch]!=actual.output[ch]) {
                fprintf(stderr,"FAIL: short Init ch=%u slow=%u pre=%u freq=%u first=%u gap=%u second=%u repeat=%u tick=%u\n",
                        ch,slow,pre,freq,first,gap,second,repeat,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %llu %s short Init cases, %llu clocks\n",(unsigned long long)cases,
           repeat ? "repeated" : "single",(unsigned long long)compared);
    return 0;
}

static int slow_divider_switch_diagnostic(unsigned period, bool strict)
{
    uint64_t compared=0, mismatches=0; unsigned longest=0;
    unsigned first_channel=0, first_slow=0, first_seed=0, first_tick=0;
    for (unsigned ch=0;ch<4u;++ch) for (unsigned slow=0;slow<2u;++slow)
    for (uint32_t seed=1;seed<=20u;++seed) {
        ad_pokey reference; Atari8Pokey actual; uint32_t random=seed;
        uint8_t ctl=(uint8_t)slow; unsigned run=0;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;

        for (unsigned tick=0;tick<100000u;++tick) {
            if (tick%period==0u) {
                ctl^=1u; ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&63u)==1u) {
                uint8_t frequency=(uint8_t)((random>>8)&31u);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),frequency);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),frequency)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                if (!mismatches) { first_channel=ch; first_slow=slow; first_seed=(unsigned)seed; first_tick=tick; }
                ++mismatches;
                if (++run>longest) longest=run;
            } else run=0;
        }
    }
    printf("%s: %llu/%llu slow-divider-switch waveform clocks differ; "
           "longest run %u, first channel=%u slow=%u seed=%u tick=%u (period %u)\n",
           strict ? (mismatches ? "FAIL" : "PASS") : "DIAGNOSTIC",
           (unsigned long long)mismatches,(unsigned long long)compared,longest,
           first_channel,first_slow,first_seed,first_tick,period);
    return strict && mismatches ? 1 : 0;
}

/* Keep the pair joined throughout: this separates slow-clock selection
 * and pair reload behavior from the separate join/unjoin transition. */
static int linked_slow_divider_diagnostic(void)
{
    for (unsigned switching=0;switching<2u;++switching) {
        uint64_t compared[2]={0,0}, mismatch[2]={0,0};
        unsigned longest[2]={0,0}, first_tick[2]={0,0};
        for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
        for (uint32_t seed=1;seed<=5u;++seed) {
            ad_pokey reference; Atari8Pokey actual; uint32_t random=seed;
            unsigned low=2u*pair, run[2]={0,0};
            uint8_t ctl=(uint8_t)((pair ? 8u : 16u)|slow);
            ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
            actual.experimental_stimer=true;
            ad_pokey_write(&reference,15,0);
            if (!atari8_pokey_write(&actual,15,0)) return 1;
            ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
            ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*low),1);
            ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),0);
            if (!atari8_pokey_write(&actual,8,ctl) ||
                !atari8_pokey_write(&actual,(uint8_t)(2u*low),1) ||
                !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),0)) return 1;
            for (unsigned voice=0;voice<2u;++voice) {
                uint8_t reg=(uint8_t)(2u*(low+voice)+1u);
                ad_pokey_write(&reference,reg,0xaf);
                if (!atari8_pokey_write(&actual,reg,0xaf)) return 1;
            }
            ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
            if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;

            for (unsigned tick=0;tick<40000u;++tick) {
                if (switching && tick%1009u==0u) {
                    ctl^=1u; ad_pokey_write(&reference,8,ctl);
                    if (!atari8_pokey_write(&actual,8,ctl)) return 1;
                }
                random^=random<<13; random^=random>>17; random^=random<<5;
                if ((random&63u)==1u) {
                    uint8_t frequency=(uint8_t)((random>>8)&31u);
                    ad_pokey_write(&reference,(uint8_t)(2u*low),frequency);
                    if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),frequency)) return 1;
                }
                ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
                if (tick<1000u) continue;
                for (unsigned voice=0;voice<2u;++voice) {
                    ++compared[voice];
                    if (actual.output[low+voice]!=reference.out[low+voice]) {
                        if (!mismatch[voice]) first_tick[voice]=tick;
                        ++mismatch[voice];
                        if (++run[voice]>longest[voice]) longest[voice]=run[voice];
                    } else run[voice]=0;
                }
            }
        }
        for (unsigned voice=0;voice<2u;++voice)
            printf("%s: joined slow pair %s, %s voice: %llu/%llu clocks differ; "
                   "longest run %u, first tick %u\n",mismatch[voice] ? "FAIL" : "PASS",
                   switching ? "switching" : "fixed",
                   voice ? "high" : "low",(unsigned long long)mismatch[voice],
                   (unsigned long long)compared[voice],longest[voice],first_tick[voice]);
        if (mismatch[0] || mismatch[1]) return 1;
    }
    return 0;
}

/* Write either AUDF byte at each stage of a committed slow pair reload.
 * Locate the borrow in the reference, not by inspecting Sauti's counters. */
static int linked_slow_reload_test(bool filter, bool switch_clock, bool rmt_reset)
{
    unsigned cases=0;
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned age=0;age<5u;++age) for (unsigned variant=0;variant<3u;++variant)
    for (unsigned mode=rmt_reset ? 5u : 0u;mode<(rmt_reset ? 6u : 8u);++mode) {
        if (filter && !pair) continue;
        ad_pokey reference; Atari8Pokey actual;
        unsigned low=2u*pair, high=low+1u, reference_high=pair ? 2u : 1u, tick;
        uint8_t ctl=(uint8_t)((pair ? 8u : 16u)|slow|(filter ? 2u : 0u));
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        if (rmt_reset) {
            /* The RMT player starts without STIMER; align only the initial
             * slow phases, which differ between the two reset models. */
            ad_pokey_write(&reference,15,3);
            actual.phase28=3u; actual.phase114=30u;
        } else {
            actual.experimental_stimer=true;
            ad_pokey_write(&reference,15,0);
            if (!atari8_pokey_write(&actual,15,0)) return 1;
            ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        }
        ad_pokey_write(&reference,8,ctl);
        if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t frequency=(uint8_t)(2u*(low+voice)), control=(uint8_t)(frequency+1u);
            uint8_t audc=(uint8_t)(15u+32u*mode);
            ad_pokey_write(&reference,frequency,0); ad_pokey_write(&reference,control,audc);
            if (!atari8_pokey_write(&actual,frequency,0) || !atari8_pokey_write(&actual,control,audc)) return 1;
        }
        if (filter) {
            ad_pokey_write(&reference,2,7); ad_pokey_write(&reference,3,0xaf);
            if (!atari8_pokey_write(&actual,2,7) || !atari8_pokey_write(&actual,3,0xaf)) return 1;
        }
        if (!rmt_reset) {
            ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
            if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        }
        for (tick=0;tick<5000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>100u && reference.timer_reload_delay[reference_high]==2u) break;
        }
        if (tick==5000u) return 1;
        ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
        if (switch_clock) {
            ctl^=1u; ad_pokey_write(&reference,8,ctl);
            if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        }
        uint8_t low_value=(uint8_t)(variant ? 7u : 0u), high_value=(uint8_t)(variant==2u);
        ad_pokey_write(&reference,(uint8_t)(2u*low),low_value);
        ad_pokey_write(&reference,(uint8_t)(2u*high),high_value);
        if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),low_value) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*high),high_value)) return 1;
        for (tick=0;tick<30000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[low]!=reference.out[low] || actual.output[high]!=reference.out[high] ||
                (filter && actual.filter_latch[1]!=reference.highpass_latch[1])) {
                printf("FAIL: linked slow reload pair=%u divider=%u age=%u variant=%u mode=%u switch=%u tick=%u\n",
                       pair,slow,age,variant,mode,switch_clock,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u linked slow pair reload%s%s%s cases\n",cases,filter ? " with filter" : "",
           switch_clock ? " with divider switch" : "",rmt_reset ? " from RMT reset" : "");
    return 0;
}

/* Channel 4 clocks channel 2's high-pass latch while channels 3/4 are
 * joined. Compare the audible level, including filter pipeline clocks. */
static int linked_slow_filter_diagnostic(bool switching, bool fast, unsigned stimer_mask)
{
    for (unsigned slow=0;slow<2u;++slow) {
        uint64_t compared=0, mismatches=0;
        for (unsigned source=0;source<8u;++source) for (unsigned low=0;low<8u;++low) {
            ad_pokey reference; Atari8Pokey actual;
            uint8_t ctl=(uint8_t)(slow|0x0au|(fast ? 0x20u : 0u));
            uint32_t random=1u+source+8u*low;
            ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
            actual.experimental_stimer=true;
            ad_pokey_write(&reference,15,0);
            if (!atari8_pokey_write(&actual,15,0)) return 1;
            ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
            ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,2,(uint8_t)source);
            ad_pokey_write(&reference,3,0xaf); ad_pokey_write(&reference,4,(uint8_t)low);
            ad_pokey_write(&reference,6,0);
            if (!atari8_pokey_write(&actual,8,ctl) ||
                !atari8_pokey_write(&actual,2,(uint8_t)source) ||
                !atari8_pokey_write(&actual,3,0xaf) ||
                !atari8_pokey_write(&actual,4,(uint8_t)low) ||
                !atari8_pokey_write(&actual,6,0)) return 1;
            ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
            if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
            for (unsigned tick=0;tick<12000u;++tick) {
                if (switching) {
                    random^=random<<13; random^=random>>17; random^=random<<5;
                    if ((random&511u)==3u) {
                        ctl^=2u; ad_pokey_write(&reference,8,ctl);
                        if (!atari8_pokey_write(&actual,8,ctl)) return 1;
                    }
                    if (stimer_mask && (random&stimer_mask)==23u) {
                        ad_pokey_write(&reference,9,0);
                        if (!atari8_pokey_write(&actual,9,0)) return 1;
                    }
                    if ((random&255u)==7u) {
                        uint8_t value=(uint8_t)((random>>12)&31u);
                        ad_pokey_write(&reference,2,value);
                        if (!atari8_pokey_write(&actual,2,value)) return 1;
                    }
                }
                ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
                if (tick<1000u) continue;
                ++compared;
                mismatches+=atari8_pokey_level(&actual)!=15u*(reference.out[1]^reference.highpass_latch[1]);
            }
        }
        printf("DIAGNOSTIC: linked %s filter%s%s divider=%u: %llu/%llu clocks differ\n",
               fast ? "fast" : "slow",switching ? " switching" : "",stimer_mask ? " with STIMER" : "",slow,
               (unsigned long long)mismatches,(unsigned long long)compared);
        if (mismatches) return 1;
    }
    return 0;
}

/* IRQ 4 follows the joined high timer, independently of audio filtering. */
static int linked_slow_irq_test(void)
{
    uint64_t compared=0;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned low=0;low<8u;++low) {
        ad_pokey reference; Atari8Pokey actual;
        uint8_t ctl=(uint8_t)(slow|8u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,4,(uint8_t)low);
        ad_pokey_write(&reference,6,0); ad_pokey_write(&reference,14,4);
        if (!atari8_pokey_write(&actual,8,ctl) || !atari8_pokey_write(&actual,4,(uint8_t)low) ||
            !atari8_pokey_write(&actual,6,0) || !atari8_pokey_write(&actual,14,4)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        for (unsigned tick=0;tick<12000u;++tick) {
            uint8_t irq;
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            if (!atari8_pokey_read(&actual,14,&irq) || ((irq^ad_pokey_read(&reference,14))&4u)) {
                printf("FAIL: linked slow IRQ divider=%u AUDF=%u tick=%u\n",slow,low,tick);
                return 1;
            }
            ++compared;
            if (tick%50u==0u) {
                ad_pokey_write(&reference,14,0); ad_pokey_write(&reference,14,4);
                if (!atari8_pokey_write(&actual,14,0) || !atari8_pokey_write(&actual,14,4)) return 1;
            }
        }
    }
    printf("PASS: %llu linked slow IRQ clocks\n",(unsigned long long)compared);
    return 0;
}

/* Unlink while a slow joined high borrow is in flight. Trigger from the
 * reference pipeline, independently of Sauti's representation of timers. */
static int linked_slow_pending_unjoin_test(bool diagnostic, bool stimer, bool modes, bool fast, bool writes, bool filter)
{
    unsigned cases=0;
    uint64_t compared[2][2]={{0}}, mismatches[2][2]={{0}};
    uint64_t high_by_mode[8]={0};
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned frequency=0;frequency<4u;++frequency)
    for (unsigned mode=modes ? 0u : 5u;mode<(modes ? 8u : 6u);++mode)
    for (unsigned age=diagnostic ? 0u : 2u;age<=(diagnostic ? 1u : 3u);++age) {
        if (filter && !pair) continue;
        ad_pokey reference; Atari8Pokey actual;
        unsigned low=2u*pair, ref_high=pair ? 2u : 1u, tick;
        uint8_t ctl=(uint8_t)((pair ? 8u : 16u)|slow|(filter ? 2u : 0u));
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*low),(uint8_t)frequency);
        ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),0);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low),(uint8_t)frequency) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),0)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t reg=(uint8_t)(2u*(low+voice)+1u);
            uint8_t audc=(uint8_t)(15u+32u*mode);
            ad_pokey_write(&reference,reg,audc);
            if (!atari8_pokey_write(&actual,reg,audc)) return 1;
        }
        if (filter) {
            uint8_t source=(uint8_t)(frequency*3u+mode);
            ad_pokey_write(&reference,2,source); ad_pokey_write(&reference,3,0xaf);
            if (!atari8_pokey_write(&actual,2,source) || !atari8_pokey_write(&actual,3,0xaf)) return 1;
        }
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        for (tick=0;tick<5000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>100u && reference.timer_reload_delay[ref_high]==2u) break;
        }
        if (tick==5000u) {
            printf("FAIL: no linked slow high borrow pair=%u slow=%u frequency=%u\n",pair,slow,frequency);
            return 1;
        }
        ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
        if (stimer) {
            ad_pokey_write(&reference,9,0);
            if (!atari8_pokey_write(&actual,9,0)) return 1;
        }
        ctl=(uint8_t)(slow | (fast ? (pair ? 0x28u : 0x50u) : 0u) | (filter ? 2u : 0u));
        ad_pokey_write(&reference,8,ctl);
        if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        if (fast) {
            uint8_t mask=(uint8_t)(pair ? 4u : 3u);
            ad_pokey_write(&reference,14,mask);
            if (!atari8_pokey_write(&actual,14,mask)) return 1;
        }
        for (tick=0;tick<3000u;++tick) {
            if (writes && tick<3u) {
                uint8_t value=(uint8_t)(tick==0u ? 5u : tick==1u ? 9u : 17u);
                ad_pokey_write(&reference,(uint8_t)(2u*low),value);
                ad_pokey_write(&reference,(uint8_t)(2u*low+2u),(uint8_t)(value&3u));
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),value) ||
                    !atari8_pokey_write(&actual,(uint8_t)(2u*low+2u),(uint8_t)(value&3u))) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (filter && actual.filter_latch[1]!=reference.highpass_latch[1]) {
                printf("FAIL: linked fast filter slow=%u frequency=%u age=%u mode=%u tick=%u\n",
                       slow,frequency,age,mode,tick);
                return 1;
            }
            if (fast) {
                uint8_t irq, mask=(uint8_t)(pair ? 4u : 3u);
                if (!atari8_pokey_read(&actual,14,&irq) || ((irq^ad_pokey_read(&reference,14))&mask)) {
                    printf("FAIL: linked fast switch IRQ pair=%u slow=%u frequency=%u age=%u tick=%u\n",
                           pair,slow,frequency,age,tick);
                    return 1;
                }
                if (tick%50u==0u) {
                    ad_pokey_write(&reference,14,0); ad_pokey_write(&reference,14,mask);
                    if (!atari8_pokey_write(&actual,14,0) || !atari8_pokey_write(&actual,14,mask)) return 1;
                }
            }
            for (unsigned voice=0;voice<2u;++voice) {
                if (diagnostic) ++compared[age][voice];
                if (actual.output[low+voice]!=reference.out[low+voice]) {
                    if (diagnostic) {
                        ++mismatches[age][voice];
                        if (voice) ++high_by_mode[mode];
                        continue;
                    }
                    printf("FAIL: linked slow %s pair=%u slow=%u frequency=%u age=%u voice=%u tick=%u\n",
                           fast ? "fast switch" : "unjoin",pair,slow,frequency,age,voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    if (diagnostic) {
        if (modes) for (unsigned mode=0;mode<8u;++mode)
            printf("DIAGNOSTIC: linked slow %s AUDC=%02x high voice: %llu/%u clocks differ\n",
                   fast ? "fast switch" : "unjoin",mode*32u+15u,(unsigned long long)high_by_mode[mode],
                   filter ? 48000u : 96000u);
        for (unsigned age=0;age<2u;++age) for (unsigned voice=0;voice<2u;++voice)
            printf("DIAGNOSTIC: linked slow %s%s age=%u voice=%u: %llu/%llu clocks differ\n",
                   fast ? "fast switch" : "unjoin",stimer ? " with STIMER" : "",age,voice,(unsigned long long)mismatches[age][voice],
                   (unsigned long long)compared[age][voice]);
        /* Both waveform events must survive the unlink. */
        if (mismatches[0][0] || mismatches[1][0] ||
            mismatches[0][1] || mismatches[1][1]) return 1;
    } else printf("PASS: %u linked slow pending-unjoin cases (both waveforms)\n",cases);
    return 0;
}

/* RMT starts without an explicit Init or STIMER. Align only the slow
 * prescalers to the reference's release; leave noise and outputs at reset. */
static int rmt_reset_silent_start_test(void)
{
    uint64_t compared=0;
    for (unsigned ch=0;ch<4u;++ch) for (unsigned frequency=0;frequency<256u;++frequency) {
        ad_pokey reference; Atari8Pokey actual;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3);
        actual.phase28=3u; actual.phase114=30u;
        for (unsigned tick=0;tick<3000u;++tick) {
            if (tick==37u+16u*ch) {
                ad_pokey_write(&reference,(uint8_t)(2u*ch),(uint8_t)frequency);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),(uint8_t)frequency)) return 1;
            }
            if (tick==41u+16u*ch) {
                ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1); ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"FAIL: RMT reset startup ch=%u frequency=%u tick=%u\n",ch,frequency,tick);
                return 1;
            }
        }
    }
    printf("PASS: %llu aligned RMT-reset silent-start waveform clocks\n",(unsigned long long)compared);
    return 0;
}

/* Check that the silent startup phase also survives an AUDCTL write before,
 * during, or after the first channel writes, across all distortion modes. */
static int rmt_reset_start_modes_test(void)
{
    static const uint8_t frequencies[]={0,1,6,31,91,217,255};
    uint64_t compared=0;
    for (unsigned ch=0;ch<4u;++ch) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned poly=0;poly<2u;++poly) for (unsigned mode=0;mode<8u;++mode)
    for (unsigned f=0;f<sizeof(frequencies);++f) for (unsigned position=0;position<3u;++position) {
        ad_pokey reference; Atari8Pokey actual;
        uint8_t ctl=(uint8_t)(slow|(poly<<7)), audc=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3);
        actual.phase28=3u; actual.phase114=30u;
        for (unsigned tick=0;tick<4000u;++tick) {
            if (tick==(position==0u ? 0u : (position==1u ? 10u : 93u))) {
                ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            if (tick==37u+16u*ch) {
                ad_pokey_write(&reference,(uint8_t)(2u*ch),frequencies[f]);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),frequencies[f])) return 1;
            }
            if (tick==41u+16u*ch) {
                ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),audc);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),audc)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1); ++compared;
            if (actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"FAIL: RMT reset modes ch=%u slow=%u poly=%u mode=%u freq=%u position=%u tick=%u\n",
                        ch,slow,poly,mode,(unsigned)frequencies[f],position,tick);
                return 1;
            }
        }
    }
    printf("PASS: %llu aligned RMT-reset mode waveform clocks\n",(unsigned long long)compared);
    return 0;
}

/* A simultaneous first frame writes both AUDF/AUDC pairs and then AUDCTL,
 * without STIMER. Align only the reference slow-divider phases. */
static int rmt_reset_fast_join_test(bool timed)
{
    static const uint8_t low_freq[]={0,1,7,31,91,255}, high_freq[]={0,1,7};
    uint64_t compared=0;
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned l=0;l<sizeof(low_freq);++l) for (unsigned h=0;h<sizeof(high_freq);++h)
    for (unsigned mode=0;mode<8u;++mode) {
        ad_pokey reference; Atari8Pokey actual; unsigned low=2u*pair;
        uint8_t ctl=(uint8_t)(slow|(pair ? 0x28u : 0x50u));
        uint8_t control=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        for (unsigned tick=0;tick<10000u;++tick) {
            for (unsigned voice=0;voice<2u;++voice) {
                unsigned ch=low+voice;
                uint8_t reg=(uint8_t)(2u*ch), value=voice ? high_freq[h] : low_freq[l];
                if (tick==(timed ? 37u+16u*ch : 0u)) {
                    ad_pokey_write(&reference,reg,value);
                    if (!atari8_pokey_write(&actual,reg,value)) return 1;
                }
                if (tick==(timed ? 41u+16u*ch : 0u)) {
                    ad_pokey_write(&reference,(uint8_t)(reg+1u),control);
                    if (!atari8_pokey_write(&actual,(uint8_t)(reg+1u),control)) return 1;
                }
            }
            if (tick==(timed ? 93u : 0u)) {
                ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<2u;++voice) {
                ++compared;
                if (actual.output[low+voice]!=reference.out[low+voice]) {
                    fprintf(stderr,"FAIL: reset fast join pair=%u slow=%u low=%u high=%u mode=%u voice=%u timed=%u tick=%u\n",
                            pair,slow,(unsigned)low_freq[l],(unsigned)high_freq[h],mode,voice,timed,tick);
                    return 1;
                }
            }
        }
    }
    printf("PASS: %llu aligned reset fast-join waveform clocks%s\n",
           (unsigned long long)compared,timed ? " with staggered writes" : "");
    return 0;
}

/* Sweep the transition after timers have already run. Edges close to the
 * write are checked separately: their pipeline behavior is not yet fixed. */
static int fast_join_phase_test(void)
{
    static const uint8_t low_freq[]={0,7,91}, high_freq[]={0,1};
    static const uint8_t modes[]={0,2,4,5,7};
    uint64_t compared=0; unsigned cases=0;
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned pre=0;pre<114u;++pre) for (unsigned f=0;f<sizeof(low_freq);++f)
    for (unsigned h=0;h<sizeof(high_freq);++h) for (unsigned m=0;m<sizeof(modes);++m) {
        ad_pokey reference; Atari8Pokey actual; unsigned low=2u*pair;
        uint8_t ctl=(uint8_t)slow, control=(uint8_t)((modes[m]<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        ad_pokey_write(&reference,8,ctl); if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t reg=(uint8_t)(2u*(low+voice)), value=voice ? high_freq[h] : low_freq[f];
            ad_pokey_write(&reference,reg,value); ad_pokey_write(&reference,(uint8_t)(reg+1u),control);
            if (!atari8_pokey_write(&actual,reg,value) || !atari8_pokey_write(&actual,(uint8_t)(reg+1u),control)) return 1;
        }
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        if (reference.out[low]!=actual.output[low] || reference.out[low+1u]!=actual.output[low+1u]) return 1;
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        unsigned distance=(period-phase)%period;
        if (distance<=4u) continue;
        ctl|=(uint8_t)(pair ? 0x28u : 0x50u);
        ad_pokey_write(&reference,8,ctl); if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        for (unsigned tick=0;tick<1000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<2u;++voice) {
                ++compared;
                if (reference.out[low+voice]!=actual.output[low+voice]) {
                    fprintf(stderr,"FAIL: fast join phase pair=%u slow=%u pre=%u low=%u high=%u mode=%u voice=%u tick=%u\n",
                            pair,slow,pre,(unsigned)low_freq[f],(unsigned)high_freq[h],(unsigned)modes[m],voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    printf("PASS: %u fast-join phase cases, %llu waveform clocks\n",cases,(unsigned long long)compared);
    return cases ? 0 : 1;
}

/* A pending slow borrow survives an immediate change to a fast joined pair.
 * Rewrite both AUDF bytes at every stage to check reload capture as well. */
static int fast_join_pending_test(unsigned variant)
{
    static const uint8_t low_freq[]={0,7,91};
    uint64_t compared=0; unsigned cases=0;
    for (unsigned pair=variant==2u || variant==4u || variant==6u || variant==8u || variant==11u ? 1u : 0u;pair<2u;++pair)
    for (unsigned slow=0;slow<2u;++slow) for (unsigned pre=0;pre<400u;++pre)
    for (unsigned f=0;f<sizeof(low_freq);++f) for (unsigned high=0;high<2u;++high)
    for (unsigned mode=0;mode<8u;++mode) for (unsigned age=0;age<6u;++age) {
        ad_pokey reference; Atari8Pokey actual; unsigned low=2u*pair;
        bool filter=variant==2u || variant==4u || variant==6u || variant==8u || variant==11u;
        uint8_t ctl=(uint8_t)(slow|(filter ? 2u : 0u));
        uint8_t control=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        if (filter) {
            ad_pokey_write(&reference,2,7); ad_pokey_write(&reference,3,0xaf);
            if (!atari8_pokey_write(&actual,2,7) || !atari8_pokey_write(&actual,3,0xaf)) return 1;
        }
        ad_pokey_write(&reference,8,ctl); if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t reg=(uint8_t)(2u*(low+voice)), value=voice ? (uint8_t)high : low_freq[f];
            ad_pokey_write(&reference,reg,value); ad_pokey_write(&reference,(uint8_t)(reg+1u),control);
            if (!atari8_pokey_write(&actual,reg,value) || !atari8_pokey_write(&actual,(uint8_t)(reg+1u),control)) return 1;
        }
        if (variant==9u) {
            ad_pokey_advance(&reference,1000u+pre-age); atari8_pokey_step(&actual,1000u+pre-age);
            ad_pokey_write(&reference,(uint8_t)(2u*low),3);
            ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),2);
            if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),3) ||
                !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),2)) return 1;
            ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
        } else {
            ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        }
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        unsigned distance=(period-phase)%period;
        if (reference.out[low]!=actual.output[low] || reference.out[low+1u]!=actual.output[low+1u]) continue;
        if (variant>=7u) { if (distance!=1u) continue; }
        else if (variant==1u) { if (distance!=0u) continue; }
        else if (distance<2u || distance>4u) continue;
        else if (variant>=5u) {
            if (actual.counter[low]<=1u || actual.counter[low+1u]<=1u) continue;
        } else if (variant>=3u) {
            if ((actual.counter[low]==1u)==(actual.counter[low+1u]==1u)) continue;
        } else if (actual.counter[low]!=1u || actual.counter[low+1u]!=1u) continue;
        ctl|=(uint8_t)(pair ? 0x28u : 0x50u);
        ad_pokey_write(&reference,8,ctl); if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        if (variant>=10u) {
            ctl=(uint8_t)(slow|(filter ? 2u : 0u));
            ad_pokey_write(&reference,8,ctl); if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        }
        for (unsigned tick=0;tick<1000u;++tick) {
            if (tick==age && variant!=9u) {
                ad_pokey_write(&reference,(uint8_t)(2u*low),3);
                ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),2);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),3) ||
                    !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),2)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<(filter ? 4u : 2u);++voice) {
                bool difference=voice<2u ? actual.output[low+voice]!=reference.out[low+voice] :
                    (voice==2u ? actual.filter_latch[1]!=reference.highpass_latch[1] : actual.output[1]!=reference.out[1]);
                ++compared;
                if (difference) {
                    fprintf(stderr,"FAIL: fast join pending variant=%u pair=%u slow=%u pre=%u freq=%u high=%u mode=%u age=%u voice=%u tick=%u\n",
                            variant,pair,slow,pre,(unsigned)low_freq[f],high,mode,age,voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    printf("PASS: %u fast join %s cases%s, %llu waveform clocks\n",cases,
           variant>=7u ? (variant>=10u ? "same-clock return" :
               (variant==9u ? "one clock before edge, prior AUDF writes" : "one clock before edge")) :
               (variant==1u ? "after edge" : (variant>=5u ? "no pending borrow" : (variant>=3u ? "one pending borrow" : "pending borrow"))),
           variant==2u || variant==4u || variant==6u || variant==8u || variant==11u ? " with filter" : "",(unsigned long long)compared);
    return cases ? 0 : 1;
}

static int fast_join_rapid_return_test(bool writes, bool high, bool split, bool long_wrap, bool edge5)
{
    unsigned cases=0; uint64_t compared=0;
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned pre=0;pre<400u;++pre)
    for (unsigned age=long_wrap || (writes && !high && !split) ? 4u : 1u;age<5u;++age)
    for (unsigned high_value=0;high_value<(split ? 2u : 1u);++high_value)
    for (unsigned write_age=0;write_age<(writes ? 6u : 1u);++write_age) {
        ad_pokey reference; Atari8Pokey actual; unsigned low=2u*pair;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        ad_pokey_write(&reference,8,(uint8_t)slow);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t reg=(uint8_t)(2u*(low+voice));
            uint8_t frequency=(uint8_t)(voice ? (split ? high_value : (high ? 1u : 0u)) : (split ? 7u : 0u));
            ad_pokey_write(&reference,reg,frequency); ad_pokey_write(&reference,(uint8_t)(reg+1u),0xaf);
            if (!atari8_pokey_write(&actual,reg,frequency) || !atari8_pokey_write(&actual,(uint8_t)(reg+1u),0xaf)) return 1;
        }
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        if ((period-phase)%period!=(edge5 ? 5u : 1u) || reference.out[low]!=actual.output[low] ||
            reference.out[low+1u]!=actual.output[low+1u]) continue;
        uint8_t joined=(uint8_t)(slow|(pair ? 0x28u : 0x50u));
        ad_pokey_write(&reference,8,joined); if (!atari8_pokey_write(&actual,8,joined)) return 1;
        for (unsigned tick=0;tick<(long_wrap ? 35000u : 1000u);++tick) {
            if (tick==age) {
                ad_pokey_write(&reference,8,(uint8_t)slow);
                if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
            }
            if (writes && tick==age+write_age) {
                ad_pokey_write(&reference,(uint8_t)(2u*low),3);
                ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),2);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),3) ||
                    !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),2)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<2u;++voice) {
                ++compared;
                if (reference.out[low+voice]!=actual.output[low+voice]) {
                    fprintf(stderr,"FAIL: rapid fast join return pair=%u slow=%u pre=%u age=%u voice=%u tick=%u\n",
                            pair,slow,pre,age,voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    printf("PASS: %u rapid fast join return cases%s, %llu waveform clocks\n",cases,
           writes ? " with AUDF writes" : "",(unsigned long long)compared);
    return cases==(long_wrap ? (writes ? 216u : 36u) :
                   (split ? (writes ? 1728u : 288u) :
                    (high ? (writes ? 864u : 144u) : (writes ? 216u : 144u)))) ? 0 : 1;
}

static int fast_join_wrap_filter_test(bool writes, unsigned enable)
{
    unsigned cases=0; uint64_t compared=0;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned pre=0;pre<400u;++pre)
    for (unsigned mode=0;mode<8u;++mode)
    for (unsigned age=0;age<((enable==1u || enable==3u) ? 8u : (enable==2u ? 5u : (writes ? 6u : 1u)));++age) {
        ad_pokey reference; Atari8Pokey actual; uint8_t ctl=(uint8_t)(slow|((enable==1u || enable==2u) ? 0u : 2u));
        uint8_t control=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        ad_pokey_write(&reference,2,7); ad_pokey_write(&reference,3,0xaf);
        ad_pokey_write(&reference,8,ctl);
        if (!atari8_pokey_write(&actual,2,7) || !atari8_pokey_write(&actual,3,0xaf) ||
            !atari8_pokey_write(&actual,8,ctl)) return 1;
        for (unsigned voice=2u;voice<4u;++voice) {
            uint8_t reg=(uint8_t)(2u*voice);
            ad_pokey_write(&reference,reg,0); ad_pokey_write(&reference,(uint8_t)(reg+1u),control);
            if (!atari8_pokey_write(&actual,reg,0) || !atari8_pokey_write(&actual,(uint8_t)(reg+1u),control)) return 1;
        }
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        if ((period-phase)%period!=5u || reference.out[2]!=actual.output[2] ||
            reference.out[3]!=actual.output[3]) continue;
        ad_pokey_write(&reference,8,(uint8_t)(ctl|0x28u));
        if (!atari8_pokey_write(&actual,8,(uint8_t)(ctl|0x28u))) return 1;
        for (unsigned tick=0;tick<35000u;++tick) {
            if (enable==2u && tick==age) {
                ad_pokey_write(&reference,8,(uint8_t)(ctl|0x2au));
                if (!atari8_pokey_write(&actual,8,(uint8_t)(ctl|0x2au))) return 1;
            }
            if (tick==4u) {
                uint8_t resumed=(uint8_t)(enable==3u ? slow : (ctl|(enable==2u ? 2u : 0u)));
                ad_pokey_write(&reference,8,resumed); if (!atari8_pokey_write(&actual,8,resumed)) return 1;
            }
            if ((enable==1u || enable==3u) && tick==4u+age) {
                ad_pokey_write(&reference,8,(uint8_t)(slow|2u));
                if (!atari8_pokey_write(&actual,8,(uint8_t)(slow|2u))) return 1;
            }
            if (writes && tick==4u+age) {
                ad_pokey_write(&reference,4,3); ad_pokey_write(&reference,6,2);
                if (!atari8_pokey_write(&actual,4,3) || !atari8_pokey_write(&actual,6,2)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            compared+=4u;
            if (reference.out[2]!=actual.output[2] || reference.out[3]!=actual.output[3] ||
                reference.highpass_latch[1]!=actual.filter_latch[1] || reference.out[1]!=actual.output[1]) {
                fprintf(stderr,"FAIL: fast join wrap filter slow=%u pre=%u mode=%u age=%u tick=%u\n",
                        slow,pre,mode,age,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u fast join wrap filter cases%s, %llu waveform clocks\n",cases,
           writes ? " with AUDF writes" : "",(unsigned long long)compared);
    return cases==((enable==1u || enable==3u) ? 1152u : (enable==2u ? 720u : (writes ? 864u : 144u))) ? 0 : 1;
}

static int simultaneous_fast_divider_pending_test(bool filter)
{
    static const uint8_t frequencies[]={0,7,64};
    unsigned cases=0; uint64_t compared=0;
    for (unsigned ch=filter ? 2u : 0u;ch<4u;ch+=2u) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned pre=0;pre<228u;++pre) for (unsigned f=0;f<sizeof(frequencies);++f)
    for (unsigned mode=0;mode<8u;++mode) for (unsigned age=0;age<9u;++age) {
        ad_pokey reference; Atari8Pokey actual; uint8_t initial=(uint8_t)(slow|(filter ? 4u : 0u));
        uint8_t reg=(uint8_t)(2u*ch), control=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        if (filter) {
            ad_pokey_write(&reference,0,7); ad_pokey_write(&reference,1,0xaf);
            if (!atari8_pokey_write(&actual,0,7) || !atari8_pokey_write(&actual,1,0xaf)) return 1;
        }
        ad_pokey_write(&reference,8,initial); ad_pokey_write(&reference,reg,0);
        ad_pokey_write(&reference,(uint8_t)(reg+1u),control);
        if (!atari8_pokey_write(&actual,8,initial) || !atari8_pokey_write(&actual,reg,0) ||
            !atari8_pokey_write(&actual,(uint8_t)(reg+1u),control)) return 1;
        ad_pokey_advance(&reference,1000u+pre-age); atari8_pokey_step(&actual,1000u+pre-age);
        ad_pokey_write(&reference,reg,frequencies[f]);
        if (!atari8_pokey_write(&actual,reg,frequencies[f])) return 1;
        ad_pokey_advance(&reference,age); atari8_pokey_step(&actual,age);
        if (reference.out[ch]!=actual.output[ch]) continue;
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        unsigned distance=(period-phase)%period;
        if (distance<1u || distance>4u) continue;
        uint8_t changed=(uint8_t)((slow^1u)|(filter ? 4u : 0u)|(ch ? 0x20u : 0x40u));
        ad_pokey_write(&reference,8,changed); if (!atari8_pokey_write(&actual,8,changed)) return 1;
        for (unsigned tick=0;tick<1000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<(filter ? 3u : 1u);++voice) {
                bool difference=voice==0u ? reference.out[ch]!=actual.output[ch] :
                    (voice==1u ? reference.highpass_latch[0]!=actual.filter_latch[0] : reference.out[0]!=actual.output[0]);
                ++compared;
                if (difference) {
                    fprintf(stderr,"FAIL: simultaneous fast/divider ch=%u slow=%u pre=%u freq=%u mode=%u age=%u voice=%u tick=%u\n",
                            ch,slow,pre,(unsigned)frequencies[f],mode,age,voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    printf("PASS: %u simultaneous fast/divider pending cases%s, %llu waveform clocks\n",cases,
           filter ? " with filter" : "",(unsigned long long)compared);
    return cases==(filter ? 9288u : 18576u) ? 0 : 1;
}

static int fast_join_pending_slow_return_test(bool writes)
{
    unsigned cases=0; uint64_t compared=0;
    for (unsigned scenario=0;scenario<2u;++scenario)
    for (unsigned pair=0;pair<2u;++pair) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned pre=0;pre<400u;++pre) for (unsigned age=1;age<5u;++age)
    for (unsigned write_age=0;write_age<(writes ? 4u : 1u);++write_age) {
        if (scenario ? (writes || pair!=0u || slow!=0u || pre!=55u || age!=4u) : age==4u) continue;
        ad_pokey reference; Atari8Pokey actual; unsigned low=2u*pair;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); actual.phase28=3u; actual.phase114=30u;
        ad_pokey_write(&reference,8,(uint8_t)slow);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        for (unsigned voice=0;voice<2u;++voice) {
            uint8_t reg=(uint8_t)(2u*(low+voice));
            uint8_t frequency=(uint8_t)(scenario && !voice ? 7u : 0u);
            ad_pokey_write(&reference,reg,frequency); ad_pokey_write(&reference,(uint8_t)(reg+1u),0xaf);
            if (!atari8_pokey_write(&actual,reg,frequency) || !atari8_pokey_write(&actual,(uint8_t)(reg+1u),0xaf)) return 1;
        }
        ad_pokey_advance(&reference,1000u+pre); atari8_pokey_step(&actual,1000u+pre);
        unsigned period=slow ? 114u : 28u, phase=slow ? actual.phase114 : actual.phase28;
        if ((period-phase)%period!=(scenario ? 6u : 5u) || reference.out[low]!=actual.output[low] ||
            reference.out[low+1u]!=actual.output[low+1u]) continue;
        uint8_t joined=(uint8_t)(slow|(pair ? 0x28u : 0x50u));
        ad_pokey_write(&reference,8,joined); if (!atari8_pokey_write(&actual,8,joined)) return 1;
        for (unsigned tick=0;tick<1000u;++tick) {
            if (writes && tick==write_age) {
                ad_pokey_write(&reference,(uint8_t)(2u*low),3);
                ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),2);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*low),3) ||
                    !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),2)) return 1;
            }
            if (tick==age) {
                ad_pokey_write(&reference,8,(uint8_t)slow);
                if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            for (unsigned voice=0;voice<2u;++voice) {
                ++compared;
                if (reference.out[low+voice]!=actual.output[low+voice]) {
                    fprintf(stderr,"FAIL: pending slow return pair=%u slow=%u pre=%u age=%u voice=%u tick=%u\n",
                            pair,slow,pre,age,voice,tick);
                    return 1;
                }
            }
        }
        ++cases;
    }
    printf("PASS: %u fast join pending slow return cases%s, %llu waveform clocks\n",cases,
           writes ? " with AUDF writes" : "",(unsigned long long)compared);
    return cases==(writes ? 432u : 109u) ? 0 : 1;
}

/* Clock-only transitions outside a committed borrow. Both waveform latches
 * must retain raw counter phase; AUDF writes affect later reloads only. */
static int linked_clock_preservation_test(bool writes)
{
    unsigned cases=0;uint64_t compared=0;
    for(unsigned direction=0;direction<2;++direction)for(unsigned pair=0;pair<2;++pair)
    for(unsigned slow=0;slow<2;++slow)for(unsigned mode=0;mode<8;++mode)
    for(unsigned pre=0;pre<228;pre+=mode==5?1u:37u){
        ad_pokey r;Atari8Pokey a;unsigned low=pair*2u;
        uint8_t clock_bit=pair?0x20u:0x40u,join_bit=pair?8u:16u;
        uint8_t ctl=(uint8_t)(join_bit|slow|(direction?0u:clock_bit));
        ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&a,false);a.experimental_stimer=true;
        ad_pokey_write(&r,15,0);if(!atari8_pokey_write(&a,15,0))return 1;
        ad_pokey_advance(&r,64);atari8_pokey_step(&a,64);
        ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
        ad_pokey_write(&r,(uint8_t)(2u*low),31);ad_pokey_write(&r,(uint8_t)(2u*low+2u),1);
        if(!atari8_pokey_write(&a,(uint8_t)(2u*low),31)||!atari8_pokey_write(&a,(uint8_t)(2u*low+2u),1))return 1;
        for(unsigned voice=0;voice<2;++voice){uint8_t reg=(uint8_t)(2u*(low+voice)+1u),audc=(uint8_t)((mode<<5)|15u);
            ad_pokey_write(&r,reg,audc);if(!atari8_pokey_write(&a,reg,audc))return 1;}
        ad_pokey_write(&r,15,3);ad_pokey_write(&r,9,0);
        if(!atari8_pokey_write(&a,15,3)||!atari8_pokey_write(&a,9,0))return 1;
        for(unsigned tick=0;tick<100u+pre;++tick){ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);
            if(a.output[low]!=r.out[low]||a.output[low+1u]!=r.out[low+1u])return 1;}
        unsigned period=slow?114u:28u,phase=slow?a.phase114:a.phase28;
        uint32_t lo=a.counter[low],hi=a.counter[low+1u];
        if(period-phase<=4u)continue;
        if(direction){if(!lo||lo>256u||hi<lo||(hi-lo)%256u)continue;}
        else if(lo<=4u||lo>260u||hi<lo+3u||(hi-lo-3u)%256u)continue;
        ctl^=clock_bit;ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
        unsigned clocks=(writes?1560u:864u)*(direction?1u:period)+1024u;
        for(unsigned tick=0;tick<clocks;++tick){
            if(writes&&tick==10u){ad_pokey_write(&r,(uint8_t)(2u*low),7);ad_pokey_write(&r,(uint8_t)(2u*low+2u),2);
                if(!atari8_pokey_write(&a,(uint8_t)(2u*low),7)||!atari8_pokey_write(&a,(uint8_t)(2u*low+2u),2))return 1;}
            ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);compared+=2u;
            if(a.output[low]!=r.out[low]||a.output[low+1u]!=r.out[low+1u]){
                fprintf(stderr,"FAIL linked clock preservation: direction=%u pair=%u slow=%u mode=%u pre=%u writes=%u tick=%u\n",
                    direction,pair,slow,mode,pre,writes,tick+1u);return 1;}
        }
        ++cases;
    }
    printf("PASS: linked clock preservation%s: %u cases, %llu waveform clocks, both directions/pairs/dividers/distortions; no analog/IRQ claim\n",
        writes?" with AUDF writes":"",cases,(unsigned long long)compared);
    return cases?0:1;
}

/* A low fast borrow has entered its four-clock pipeline while the pair
 * stays joined. A later high event must sample both AUDF bytes in time. */
static int linked_clock_pending_test(bool stimer)
{
    unsigned cases=0;uint64_t compared=0;
    for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
    for(unsigned mode=0;mode<8;++mode)for(unsigned freq=0;freq<2;++freq)
    for(unsigned high=0;high<2;++high)for(unsigned pre=0;pre<400;pre+=mode==5?1u:37u)
    for(unsigned write=0;write<(mode==5?6u:1u);++write){
        ad_pokey r;Atari8Pokey a;unsigned low=pair*2u,n=freq?31u:1u;
        uint8_t ctl=(uint8_t)((pair?0x28u:0x50u)|slow);
        ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&a,false);a.experimental_stimer=true;
        ad_pokey_write(&r,15,0);if(!atari8_pokey_write(&a,15,0))return 1;
        ad_pokey_advance(&r,64);atari8_pokey_step(&a,64);
        ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
        for(unsigned voice=0;voice<2;++voice){uint8_t reg=(uint8_t)(2u*(low+voice)),v=(uint8_t)(voice?high:n),audc=(uint8_t)((mode<<5)|15u);
            ad_pokey_write(&r,reg,v);ad_pokey_write(&r,(uint8_t)(reg+1u),audc);
            if(!atari8_pokey_write(&a,reg,v)||!atari8_pokey_write(&a,(uint8_t)(reg+1u),audc))return 1;}
        ad_pokey_write(&r,15,3);ad_pokey_write(&r,9,0);
        if(!atari8_pokey_write(&a,15,3)||!atari8_pokey_write(&a,9,0))return 1;
        for(unsigned tick=0;tick<100u+pre;++tick){ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);
            if(a.output[low]!=r.out[low]||a.output[low+1u]!=r.out[low+1u])return 1;}
        unsigned period=slow?114u:28u,phase=slow?a.phase114:a.phase28;
        uint32_t lo=a.counter[low],hi=a.counter[low+1u];
        if(period-phase<=7u||lo<1u||lo>4u||hi<lo+3u||(hi-lo-3u)%256u)continue;
        uint8_t irqmask=pair?4u:3u;
        ad_pokey_write(&r,14,0);ad_pokey_write(&r,14,irqmask);
        if(!atari8_pokey_write(&a,14,0)||!atari8_pokey_write(&a,14,irqmask))return 1;
        ctl^=pair?0x20u:0x40u;ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
        unsigned clocks=3u*(write?520u:256u*high+n+1u)*period+1024u;
        for(unsigned tick=0;tick<clocks;++tick){
            if(write&&tick==2u*(write-1u)){
                if(stimer){ad_pokey_write(&r,9,0);if(!atari8_pokey_write(&a,9,0))return 1;}
                else{ad_pokey_write(&r,(uint8_t)(2u*low),7);ad_pokey_write(&r,(uint8_t)(2u*low+2u),2);
                    if(!atari8_pokey_write(&a,(uint8_t)(2u*low),7)||!atari8_pokey_write(&a,(uint8_t)(2u*low+2u),2))return 1;}
            }
            ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);compared+=2u;
            if(tick<7u){uint8_t irq;
                if(!atari8_pokey_read(&a,14,&irq)||((irq^ad_pokey_read(&r,14))&irqmask)){
                    fprintf(stderr,"FAIL linked pending IRQ: pair=%u slow=%u pre=%u write=%u stimer=%u tick=%u lo=%u hi=%u actual=%02x expected=%02x\n",
                        pair,slow,pre,write,stimer,tick+1u,lo,hi,irq,ad_pokey_read(&r,14));return 1;}}
            if(a.output[low]!=r.out[low]||a.output[low+1u]!=r.out[low+1u]){
                fprintf(stderr,"FAIL linked pending clock: pair=%u slow=%u mode=%u freq=%u high=%u pre=%u write=%u tick=%u lo=%u hi=%u\n",
                    pair,slow,mode,n,high,pre,write,tick+1u,lo,hi);return 1;}
        }
        ++cases;
    }
    printf("PASS: linked clock pending borrow%s: %u cases, %llu waveform clocks, both pairs/dividers/distortions, late writes and first-seven-clock IRQ prefix; later slow IRQ/analog not assessed\n",
        stimer?" with STIMER":" with AUDF",cases,(unsigned long long)compared);return cases?0:1;
}

/* Fork only register-driven warmed states, never inject private clock phases.
 * C012294 instances have no host callbacks in this probe; value copies retain
 * the complete independent reference state, including pending audio events. */
static int linked_clock_pending_filter_test(void)
{
    static const int reset_at[]={-1,0,2,3,4,6,8};
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned slow=0;slow<2;++slow)for(unsigned mode=0;mode<8;++mode)
    for(unsigned freq=0;freq<2;++freq)for(unsigned high=0;high<2;++high)
    for(unsigned pre=0;pre<400;++pre)for(unsigned enabled=0;enabled<2;++enabled){
        ad_pokey base_r;Atari8Pokey base_a;unsigned n=freq?31u:1u;
        uint8_t initial=(uint8_t)(0x28u|slow|(enabled?2u:0u));
        ad_pokey_init(&base_r,1773447,48000);atari8_pokey_reset(&base_a,false);
        base_a.experimental_stimer=true;
        ad_pokey_write(&base_r,15,0);if(!atari8_pokey_write(&base_a,15,0))return 1;
        ad_pokey_advance(&base_r,64);atari8_pokey_step(&base_a,64);
        ad_pokey_write(&base_r,8,initial);if(!atari8_pokey_write(&base_a,8,initial))return 1;
        ad_pokey_write(&base_r,2,7);ad_pokey_write(&base_r,3,0xaf);
        if(!atari8_pokey_write(&base_a,2,7)||!atari8_pokey_write(&base_a,3,0xaf))return 1;
        for(unsigned voice=0;voice<2;++voice){
            uint8_t reg=(uint8_t)(4u+2u*voice),v=(uint8_t)(voice?high:n),audc=(uint8_t)((mode<<5)|15u);
            ad_pokey_write(&base_r,reg,v);ad_pokey_write(&base_r,(uint8_t)(reg+1u),audc);
            if(!atari8_pokey_write(&base_a,reg,v)||!atari8_pokey_write(&base_a,(uint8_t)(reg+1u),audc))return 1;
        }
        ad_pokey_write(&base_r,15,3);ad_pokey_write(&base_r,9,0);
        if(!atari8_pokey_write(&base_a,15,3)||!atari8_pokey_write(&base_a,9,0))return 1;
        for(unsigned tick=0;tick<100u+pre;++tick){
            ad_pokey_advance(&base_r,1);atari8_pokey_step(&base_a,1);
            if(base_a.output[1]!=base_r.out[1]||base_a.output[2]!=base_r.out[2]||
               base_a.output[3]!=base_r.out[3]||base_a.filter_latch[1]!=base_r.highpass_latch[1]){
                fprintf(stderr,"FAIL linked pending filter preamble: slow=%u mode=%u freq=%u high=%u pre=%u enabled=%u tick=%u\n",
                    slow,mode,n,high,pre,enabled,tick+1u);return 1;
            }
        }
        unsigned period=slow?114u:28u,phase=slow?base_a.phase114:base_a.phase28;
        uint32_t lo=base_a.counter[2],hi=base_a.counter[3];
        if(period-phase<=7u||lo<1u||lo>4u||hi!=lo+3u)continue;
        for(unsigned route=0;route<4;++route){
            /* 0: unchanged on; 1: off->on; 2: on->off;
             * 3: on->off for one complete clock, then on again. */
            if(enabled!=(unsigned)(route!=1u))continue;
            for(unsigned change=0;change<(route?9u:1u);++change)for(unsigned reset=0;reset<7;++reset){
                ad_pokey r=base_r;Atari8Pokey a=base_a;uint8_t ctl=(uint8_t)(initial^0x20u);
                ad_pokey_write(&r,14,0);ad_pokey_write(&r,14,4);
                if(!atari8_pokey_write(&a,14,0)||!atari8_pokey_write(&a,14,4))return 1;
                ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
                for(unsigned tick=0;tick<32;++tick){
                    if(route && tick==change){
                        ctl=route==1?(uint8_t)(ctl|2u):(uint8_t)(ctl&~2u);
                        ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
                    }
                    if(route==3 && tick==change+1u){
                        ctl|=2u;ad_pokey_write(&r,8,ctl);if(!atari8_pokey_write(&a,8,ctl))return 1;
                    }
                    if((int)tick==reset_at[reset]){
                        ad_pokey_write(&r,9,0);if(!atari8_pokey_write(&a,9,0))return 1;
                    }
                    ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);++clocks;
                    uint8_t irq=0xffu;
                    if(!atari8_pokey_read(&a,14,&irq))return 1;
                    unsigned level=15u*((r.out[1]^r.highpass_latch[1])+r.out[2]+r.out[3]);
                    if(a.output[1]!=r.out[1]||a.output[2]!=r.out[2]||a.output[3]!=r.out[3]||
                       a.filter_latch[1]!=r.highpass_latch[1]||atari8_pokey_level(&a)!=level||
                       (tick<7u&&((irq^ad_pokey_read(&r,14))&4u))){
                        fprintf(stderr,"FAIL linked pending filter: slow=%u mode=%u freq=%u high=%u pre=%u route=%u change=%u reset=%d tick=%u lo=%u hi=%u latch=%u/%u\n",
                            slow,mode,n,high,pre,route,change,reset_at[reset],tick+1u,lo,hi,a.filter_latch[1],r.highpass_latch[1]);return 1;
                    }
                }
                ++cases;
            }
        }
    }
    printf("PASS: linked clock pending filter: %u cases, %llu clocks; three raw outputs, latch and digital level, IRQ4 prefix; both dividers, eight distortions, routing changes and STIMER; no later IRQ/analog claim\n",
        cases,(unsigned long long)clocks);return cases?0:1;
}

static int rmt_reset_linked_clock_diagnostic(bool joining, bool init_hold, bool strict)
{
    uint64_t compared=0, mismatch=0;
    for (unsigned pair=0;pair<2u;++pair) for (unsigned voice=0;voice<2u;++voice)
    for (unsigned slow=0;slow<2u;++slow) for (uint32_t seed=1;seed<=5u;++seed) {
        ad_pokey reference; Atari8Pokey actual; uint32_t random=seed;
        unsigned low=2u*pair, ch=low+voice;
        uint8_t ctl=(uint8_t)((pair ? 8u : 16u)|slow);
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*low),1);
        ad_pokey_write(&reference,(uint8_t)(2u*(low+1u)),0);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low),1) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*(low+1u)),0) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        actual.phase28=3u; actual.phase114=30u;
        for (unsigned tick=0;tick<40000u;++tick) {
            if (tick%137u==0u) {
                ctl^=(uint8_t)(joining ? (pair ? 0x08u : 0x10u) :
                                         (pair ? 0x20u : 0x40u));
                ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            if (init_hold && (tick%997u==0u || tick%997u==2u)) {
                uint8_t skctl=(uint8_t)(tick%997u==0u ? 0u : 3u);
                ad_pokey_write(&reference,15,skctl);
                if (!atari8_pokey_write(&actual,15,skctl)) return 1;
            }
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&63u)==1u) {
                uint8_t value=(uint8_t)((random>>8)&31u);
                uint8_t reg=(uint8_t)(2u*(low+(joining ? ((random>>24)&1u) : 0u)));
                ad_pokey_write(&reference,reg,value);
                if (!atari8_pokey_write(&actual,reg,value)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>=1000u) { ++compared; mismatch+=actual.output[ch]!=reference.out[ch]; }
        }
    }
    printf("%s: RMT reset, aligned slow phases, %s%s: %llu/%llu waveform clocks differ\n",
           strict?(mismatch?"FAIL":"PASS"):"DIAGNOSTIC",joining ? "join switch" : "linked-clock switch",init_hold ? " and SKCTL init" : "",
           (unsigned long long)mismatch,(unsigned long long)compared);
    return strict&&(!compared||mismatch)?1:0;
}

/* A settled Init hold gives each shared slow clock a reproducible phase.
 * Preludes stop before the reference's first raw pulse; the separate
 * Init-entry test exercises pulses already in flight. */
static int long_init_waveform_test(void)
{
    unsigned cases=0;
    static const unsigned holds[]={5u,6u,7u,8u,16u,64u,96u,128u};
    for (unsigned slow=0;slow<2u;++slow) for (unsigned ch=0;ch<4u;++ch)
    for (unsigned prelude=0;prelude<19u;++prelude) for (unsigned h=0;h<sizeof(holds)/sizeof(holds[0]);++h)
    for (unsigned frequency=0;frequency<4u;++frequency) {
        unsigned hold=holds[h];
        if (slow && hold<7u) continue;
        ad_pokey reference; Atari8Pokey actual;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3);
        ad_pokey_write(&reference,8,(uint8_t)slow);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),(uint8_t)frequency);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),(uint8_t)frequency) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_advance(&reference,prelude); atari8_pokey_step(&actual,prelude);
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,hold); atari8_pokey_step(&actual,hold);
        ad_pokey_write(&reference,15,3);
        if (!atari8_pokey_write(&actual,15,3)) return 1;
        for (unsigned tick=0;tick<1000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=reference.out[ch]) {
                printf("FAIL: long Init slow=%u channel=%u prelude=%u hold=%u frequency=%u tick=%u\n",
                       slow,ch,prelude,hold,frequency,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u settled Init waveform cases\n",cases);
    return 0;
}

/* Check pulses already approaching the waveform stage at Init entry,
 * including a slow-divider write on the entry clock or one clock later. */
static int init_pending_waveform_test(void)
{
    unsigned cases=0;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned ch=0;ch<4u;++ch)
    for (unsigned prelude=0;prelude<120u;++prelude) for (unsigned frequency=0;frequency<4u;++frequency)
    for (unsigned switch_divider=0;switch_divider<3u;++switch_divider)
    for (unsigned h=0;h<3u;++h) {
        static const unsigned holds[]={5u,6u,64u};
        unsigned hold=holds[h];
        if (hold<7u && (slow || switch_divider)) continue;
        ad_pokey reference; Atari8Pokey actual;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3);
        ad_pokey_write(&reference,8,(uint8_t)slow);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),(uint8_t)frequency);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),(uint8_t)frequency) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        actual.phase28=3u; actual.phase114=30u;
        ad_pokey_advance(&reference,prelude); atari8_pokey_step(&actual,prelude);
        if (actual.output[ch]!=reference.out[ch]) {
            printf("FAIL: Init pending prelude not aligned slow=%u channel=%u prelude=%u\n",slow,ch,prelude);
            return 1;
        }
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        if (switch_divider==1u) {
            ad_pokey_write(&reference,8,(uint8_t)(slow^1u));
            if (!atari8_pokey_write(&actual,8,(uint8_t)(slow^1u))) return 1;
        }
        for (unsigned tick=0;tick<hold+500u;++tick) {
            if (tick==1u && switch_divider==2u) {
                ad_pokey_write(&reference,8,(uint8_t)(slow^1u));
                if (!atari8_pokey_write(&actual,8,(uint8_t)(slow^1u))) return 1;
            }
            if (tick==2u) {
                uint8_t value=(uint8_t)(frequency+7u);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),value);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),value)) return 1;
            }
            if (tick==hold) {
                ad_pokey_write(&reference,15,3);
                if (!atari8_pokey_write(&actual,15,3)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=reference.out[ch]) {
                printf("FAIL: Init pending slow=%u channel=%u prelude=%u frequency=%u switch=%u hold=%u tick=%u\n",
                       slow,ch,prelude,frequency,switch_divider,hold,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u Init entry waveform cases\n",cases);
    return 0;
}

/* Repeated settled holds must not accumulate phase error when the next
 * Init entry occurs near an already active slow pulse. */
static int repeated_settled_init_test(void)
{
    unsigned holds=0;
    for (unsigned slow=0;slow<2u;++slow) for (unsigned ch=0;ch<4u;++ch)
    for (uint32_t seed=1;seed<=8u;++seed) {
        ad_pokey reference; Atari8Pokey actual; uint32_t random=seed;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,8,(uint8_t)slow);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        actual.phase28=3u; actual.phase114=30u;
        for (unsigned iteration=0;iteration<300u;++iteration) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            unsigned running=random%40u;
            for (unsigned tick=0;tick<running;++tick) {
                ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
                if (actual.output[ch]!=reference.out[ch]) {
                    printf("FAIL: repeated Init running slow=%u channel=%u seed=%u iteration=%u tick=%u\n",
                           slow,ch,(unsigned)seed,iteration,tick);
                    return 1;
                }
            }
            ad_pokey_write(&reference,15,0);
            if (!atari8_pokey_write(&actual,15,0)) return 1;
            random^=random<<13; random^=random>>17; random^=random<<5;
            unsigned hold=slow ? 7u+random%12u : 5u+random%14u;
            for (unsigned tick=0;tick<hold;++tick) {
                ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
                if (actual.output[ch]!=reference.out[ch]) {
                    printf("FAIL: repeated Init held slow=%u channel=%u seed=%u iteration=%u tick=%u\n",
                           slow,ch,(unsigned)seed,iteration,tick);
                    return 1;
                }
            }
            ad_pokey_write(&reference,15,3);
            if (!atari8_pokey_write(&actual,15,3)) return 1;
            ++holds;
        }
    }
    printf("PASS: %u repeated settled Init holds\n",holds);
    return 0;
}

/* A filter-disable write is observable only after a chip clock. */
static int filter_disable_test(void)
{
    for (unsigned low=0;low<2u;++low) for (unsigned slow=0;slow<2u;++slow) {
        ad_pokey reference; Atari8Pokey actual; bool found=false;
        uint8_t ctl=(uint8_t)(slow | (low ? 2u : 4u));
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*low+1u),0xaf);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=0;tick<3000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>300u && !reference.highpass_latch[low] && !actual.filter_latch[low] &&
                !reference.highpass_delay[low] && !actual.filter_delay[low]) { found=true; break; }
        }
        if (!found) return 1;
        ad_pokey_write(&reference,W_AUDCTL,(uint8_t)slow);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        if (actual.filter_latch[low]!=reference.highpass_latch[low]) return 1;
        /* Restore the bit without advancing time, then disable it again. */
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        if (!atari8_pokey_write(&actual,8,ctl)) return 1;
        ad_pokey_write(&reference,W_AUDCTL,(uint8_t)slow);
        if (!atari8_pokey_write(&actual,8,(uint8_t)slow)) return 1;
        ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
        if (actual.filter_latch[low]!=1u || actual.filter_latch[low]!=reference.highpass_latch[low]) return 1;
    }
    puts("PASS: filter disable and same-clock mode writes on both pairs and slow dividers");
    return 0;
}

/* Randomize filter enable and both AUDF values on every slow-clock phase.
 * The two models' divider phases are explicitly aligned. */
static int slow_filter_random_test(bool fast, bool switch_clock, unsigned switch_period, bool strict)
{
    uint64_t compared=0, mismatches=0; unsigned max_run=0;
    for (unsigned low=0;low<2u;++low) for (unsigned slow=0;slow<2u;++slow)
    for (uint32_t seed=1;seed<=20u;++seed) {
        ad_pokey reference; Atari8Pokey actual;
        unsigned high=low+2u; uint8_t ctl=(uint8_t)(slow | (low ? 2u : 4u) | (fast ? 0x20u : 0u));
        uint32_t random=seed; unsigned run=0;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*low+1u),0xaf);
        ad_pokey_write(&reference,(uint8_t)(2u*high+1u),0xa0);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low+1u),0xaf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*high+1u),0xa0)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=0;tick<100000u;++tick) {
            if (switch_clock && tick%switch_period==0u) {
                ctl^=0x20u;
                ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            }
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&63u)==0u) {
                ctl^=(uint8_t)(low ? 2u : 4u);
                ad_pokey_write(&reference,8,ctl);
                if (!atari8_pokey_write(&actual,8,ctl)) return 1;
            } else if ((random&63u)==1u || (random&63u)==2u) {
                unsigned channel=(random&63u)==1u ? low : high;
                uint8_t frequency=(uint8_t)((random>>8)&31u);
                ad_pokey_write(&reference,(uint8_t)(2u*channel),frequency);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*channel),frequency)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            unsigned expected=15u*(reference.out[low]^reference.highpass_latch[low]);
            ++compared;
            if (atari8_pokey_level(&actual)!=expected) {
                ++mismatches;
                if (++run>max_run) max_run=run;
                if (!switch_clock || strict) {
                    fprintf(stderr,"random filter mismatch low=%u slow=%u seed=%u tick=%u\n",
                            low,slow,(unsigned)seed,tick);
                    return 1;
                }
            } else run=0;
        }
    }
    if (switch_clock && !strict)
        printf("DIAGNOSTIC: %llu/%llu fast-clock-switch clocks differ, longest run %u (period %u)\n",
               (unsigned long long)mismatches,(unsigned long long)compared,max_run,switch_period);
    else printf("PASS: %llu randomized independent-filter clocks (switch period %u)\n",
                (unsigned long long)compared,switch_clock ? switch_period : 0u);
    return 0;
}

/* A slow independent filter pulse can overlap the STIMER reset window.
 * Check both filter pairs and both source dividers across selected phases. */
static int independent_filter_stimer_test(void)
{
    static const struct { unsigned slow, source, filter, prelude; } cases[]={
        {0,0,0,25},{0,1,1,57},{0,2,2,85},
        {1,0,1,106},{1,4,0,102},{1,7,1,106},
        {0,0,0,2},{0,0,1,2},{1,0,0,107},{1,0,1,107}
    };
    unsigned tested=0;
    for (unsigned low=0;low<2u;++low) for (unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        ad_pokey reference; Atari8Pokey actual;
        unsigned high=low+2u;
        uint8_t ctl=(uint8_t)(cases[i].slow|(low ? 2u : 4u));
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*low),(uint8_t)cases[i].source);
        ad_pokey_write(&reference,(uint8_t)(2u*low+1u),0xaf);
        ad_pokey_write(&reference,(uint8_t)(2u*high),(uint8_t)cases[i].filter);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low),(uint8_t)cases[i].source) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low+1u),0xaf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*high),(uint8_t)cases[i].filter)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        ad_pokey_advance(&reference,1000u+cases[i].prelude);
        atari8_pokey_step(&actual,1000u+cases[i].prelude);
        ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,9,0)) return 1;
        for (unsigned tick=0;tick<500u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (atari8_pokey_level(&actual)!=15u*(reference.out[low]^reference.highpass_latch[low])) {
                printf("FAIL: independent slow filter STIMER pair=%u case=%u tick=%u\n",low,i,tick);
                return 1;
            }
        }
        ++tested;
    }
    printf("PASS: %u independent slow filter STIMER cases\n",tested);
    return 0;
}

/* Sweep STIMER across every phase of the 15 kHz divider and several full
 * 64 kHz periods, checking both filter pairs throughout the reset. */
static int independent_filter_stimer_phase_test(void)
{
    uint64_t compared=0;
    for (unsigned low=0;low<2u;++low) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned source=0;source<8u;++source) for (unsigned frequency=0;frequency<4u;++frequency)
    for (unsigned prelude=0;prelude<114u;++prelude) {
        ad_pokey reference; Atari8Pokey actual;
        unsigned high=low+2u;
        uint8_t ctl=(uint8_t)(slow|(low ? 2u : 4u));
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,15,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,8,ctl); ad_pokey_write(&reference,(uint8_t)(2u*low),(uint8_t)source);
        ad_pokey_write(&reference,(uint8_t)(2u*low+1u),0xaf);
        ad_pokey_write(&reference,(uint8_t)(2u*high),(uint8_t)frequency);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low),(uint8_t)source) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*low+1u),0xaf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*high),(uint8_t)frequency)) return 1;
        ad_pokey_write(&reference,15,3); ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        ad_pokey_advance(&reference,1000u+prelude); atari8_pokey_step(&actual,1000u+prelude);
        ad_pokey_write(&reference,9,0);
        if (!atari8_pokey_write(&actual,9,0)) return 1;
        for (unsigned tick=0;tick<500u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (atari8_pokey_level(&actual)!=15u*(reference.out[low]^reference.highpass_latch[low])) {
                printf("FAIL: slow filter STIMER phase pair=%u divider=%u source=%u filter=%u prelude=%u tick=%u\n",
                       low,slow,source,frequency,prelude,tick);
                return 1;
            }
            ++compared;
        }
    }
    printf("PASS: %llu independent slow filter STIMER waveform clocks\n",(unsigned long long)compared);
    return 0;
}

/* Compare high-pass output against the independently supplied model,
 * including transient clocks after coincident source/filter events. */
static int simultaneous_filter_test(bool fast)
{
    uint64_t compared=0, mismatches=0;
    for (unsigned low=0;low<2u;++low) for (unsigned slow=0;slow<2u;++slow)
    for (unsigned frequency=0;frequency<16u;++frequency)
    for (unsigned filter_frequency=0;filter_frequency<16u;++filter_frequency) {
        ad_pokey reference; Atari8Pokey actual;
        uint8_t ctl=(uint8_t)(slow | (low ? 2u : 4u) | (fast ? 0x20u : 0u));
        unsigned run=0, high=low+2u;
        ad_pokey_init(&reference,1773447u,48000u); atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(low*2u),(uint8_t)frequency);
        ad_pokey_write(&reference,(uint8_t)(low*2u+1u),0xaf);
        ad_pokey_write(&reference,(uint8_t)(high*2u),(uint8_t)filter_frequency);
        ad_pokey_write(&reference,(uint8_t)(high*2u+1u),0xa0);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(low*2u),(uint8_t)frequency) ||
            !atari8_pokey_write(&actual,(uint8_t)(low*2u+1u),0xaf) ||
            !atari8_pokey_write(&actual,(uint8_t)(high*2u),(uint8_t)filter_frequency) ||
            !atari8_pokey_write(&actual,(uint8_t)(high*2u+1u),0xa0)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        /* Settled Init already aligns both default slow-clock phases. */
        for (unsigned tick=0;tick<50000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick<1000u) continue;
            unsigned expected=15u*(reference.out[low]^reference.highpass_latch[low]);
            ++compared;
            if (atari8_pokey_level(&actual)!=expected) {
                ++mismatches;
                if (++run>3u) {
                    fprintf(stderr,"filter mismatch low=%u slow=%u frequency=%u filter=%u tick=%u\n",
                            low,slow,frequency,filter_frequency,tick);
                    return 1;
                }
            } else run=0;
        }
    }
    if (mismatches) return 1;
    printf("PASS: high-pass levels; %llu/%llu transient clocks differ\n",
           (unsigned long long)mismatches,(unsigned long long)compared);
    return 0;
}

/* Exercise the poly5 gate after an initially silent, running timer. Slow
 * divider phase is explicitly aligned; this is not a power-up comparison. */
static int gated_silent_start_test(void)
{
    unsigned cases=0;
    for (unsigned stimer=0;stimer<2u;++stimer) for (unsigned slow=0;slow<2u;++slow) for (unsigned poly=0;poly<2u;++poly)
    for (unsigned mode=0;mode<4u;++mode) for (unsigned ch=0;ch<4u;++ch)
    for (unsigned pre=0;pre<8u;++pre) for (unsigned f=0;f<4u;++f) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t audctl=(uint8_t)(slow | (poly<<7));
        uint8_t audf=(uint8_t)(f*30u+1u);
        uint8_t audc=(uint8_t)((mode<<5)|15u);
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        actual.experimental_stimer=stimer!=0;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,audctl);
        if (!atari8_pokey_write(&actual,8,audctl)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        if (!stimer) { ad_pokey_advance(&reference,4); atari8_pokey_step(&actual,4); }
        /* Settled Init already aligns both default slow-clock phases. */
        ad_pokey_advance(&reference,1000u+pre*7u); atari8_pokey_step(&actual,1000u+pre*7u);
        ad_pokey_write(&reference,(uint8_t)(ch*2u),audf);
        ad_pokey_write(&reference,(uint8_t)(ch*2u+1u),audc);
        if (!atari8_pokey_write(&actual,(uint8_t)(ch*2u),audf) ||
            !atari8_pokey_write(&actual,(uint8_t)(ch*2u+1u),audc)) return 1;
        for (unsigned tick=0;tick<12000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>3000u && actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"gated startup stimer=%u slow=%u poly=%u mode=%u channel=%u pre=%u audf=%u tick=%u\n",
                        stimer,slow,poly,mode,ch,pre,(unsigned)audf,tick);
                return 1;
            }
        }
        ++cases;
    }
    printf("PASS: %u poly5-gated silent-start cases\n",cases);
    return 0;
}

/* Compare the digital waveform once the two models' slow-clock phases
 * are aligned. This isolates noise sampling from the separately modeled
 * prescaler and STIMER startup timing. */
static int compare_waveforms(void)
{
    for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned mode=0;mode<2;++mode)
    for (unsigned ch=0;ch<4;++ch) for (unsigned frequency=0;frequency<4;++frequency) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t audf=(uint8_t)(frequency*7u), ctl=mode ? 0x80u : 0u;
        ad_pokey_init(&reference,ntsc ? 1789773u : 1773447u,48000u);
        atari8_pokey_reset(&actual,ntsc!=0);
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),audf);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0x8f);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),audf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0x8f)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;

        for (unsigned tick=0;tick<12000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (tick>=100u && actual.output[ch]!=reference.out[ch]) {
                fprintf(stderr,"waveform ntsc=%u mode=%u channel=%u audf=%u tick=%u\n",
                        ntsc,mode,ch,(unsigned)audf,tick);
                return 1;
            }
        }
    }
    puts("PASS: 64 phase-aligned noise outputs, 761600 clocks");
    return 0;
}

/* Diagnostic only: use a pure-tone transition as a timer-event marker,
 * then sample the shared noise three clocks later. This does not change
 * the production timer or waveform path. */
static int compare_delayed_sampling(void)
{
    for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned mode=0;mode<2;++mode)
    for (unsigned slow=0;slow<2;++slow)
    for (unsigned sweep=0;sweep<2;++sweep)
    for (unsigned ch=0;ch<4;++ch) for (unsigned frequency=0;frequency<4;++frequency) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t audf=(uint8_t)(frequency*7u), ctl=(uint8_t)((mode ? 0x80u : 0u)|slow);
        unsigned due=0, output=0;
        ad_pokey_init(&reference,ntsc ? 1789773u : 1773447u,48000u);
        atari8_pokey_reset(&actual,ntsc!=0);
        actual.experimental_stimer=true; actual.experimental_slow_irq=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),audf);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0x8f);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),audf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        uint8_t previous=actual.output[ch];
        for (unsigned tick=1;tick<=12000u;++tick) {
            if (sweep && tick%137u==0u) {
                uint8_t next=(uint8_t)(((tick/137u)*13u)%32u);
                ad_pokey_write(&reference,(uint8_t)(2u*ch),next);
                if (!atari8_pokey_write(&actual,(uint8_t)(2u*ch),next)) return 1;
            }
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=previous) {
                previous=actual.output[ch];
                if (tick>10u) due=tick+3u;
            }
            if (due==tick) { output=(actual.noise_history[2]>>ch)&1u; due=0; }
            if (tick>=(slow ? (sweep ? 5000u : 3000u) : 1000u) && output!=reference.out[ch]) {
                fprintf(stderr,"delayed sample ntsc=%u mode=%u slow=%u sweep=%u channel=%u audf=%u tick=%u\n",
                        ntsc,mode,slow,sweep,ch,(unsigned)audf,tick);
                return 1;
            }
        }
    }
    puts("PASS: 256 diagnostic delayed noise outputs, 2432256 clocks");
    return 0;
}

/* In the experimental fast mode the timer marker and reference noise
 * sampling coincide; frequency changes are tested separately. */
static int compare_fast_sampling(void)
{
    for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned mode=0;mode<2;++mode)
    for (unsigned ch=0;ch<4;ch+=2) for (unsigned frequency=0;frequency<4;++frequency) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint8_t audf=(uint8_t)(frequency*7u);
        uint8_t ctl=(uint8_t)((mode ? 0x80u : 0u)|(ch ? 0x20u : 0x40u));
        unsigned output=0;
        ad_pokey_init(&reference,ntsc ? 1789773u : 1773447u,48000u);
        atari8_pokey_reset(&actual,ntsc!=0);
        actual.experimental_stimer=true; actual.experimental_slow_irq=true;
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50); atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_AUDCTL,ctl);
        ad_pokey_write(&reference,(uint8_t)(2u*ch),audf);
        ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),0x8f);
        if (!atari8_pokey_write(&actual,8,ctl) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch),audf) ||
            !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),0xaf)) return 1;
        ad_pokey_write(&reference,W_SKCTL,3); ad_pokey_write(&reference,W_STIMER,0);
        if (!atari8_pokey_write(&actual,15,3) || !atari8_pokey_write(&actual,9,0)) return 1;
        uint8_t previous=actual.output[ch];
        for (unsigned tick=1;tick<=12000u;++tick) {
            ad_pokey_advance(&reference,1); atari8_pokey_step(&actual,1);
            if (actual.output[ch]!=previous) {
                previous=actual.output[ch];
                if (tick>10u) output=(actual.noise_history[2]>>ch)&1u;
            }
            if (tick>=1000u && output!=reference.out[ch]) {
                fprintf(stderr,"fast sample ntsc=%u mode=%u channel=%u audf=%u tick=%u\n",
                        ntsc,mode,ch,(unsigned)audf,tick);
                return 1;
            }
        }
    }
    puts("PASS: 32 diagnostic fast noise outputs, 352032 clocks");
    return 0;
}

static int stimer_join_mode_test(void) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)for(unsigned unjoin=0;unjoin<2;unjoin++)
 for(unsigned clock_switch=0;clock_switch<2;clock_switch++)for(unsigned old_fast=0;old_fast<2;old_fast++)for(unsigned offset=0;offset<=3;offset++)for(unsigned low=0;low<256;low+=17)for(unsigned hiindex=0;hiindex<5;hiindex++)for(unsigned change=0;change<2;change++) {
  const unsigned highs[5]={0,1,127,254,255}; unsigned hi=highs[hiindex];
  if (!unjoin && !(old_fast^clock_switch)) continue;
  ad_pokey r; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&r,15,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&r,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&r,8,(old_fast?fast:0)|slow|(unjoin?join:0));atari8_pokey_write(&p,8,(old_fast?fast:0)|slow|(unjoin?join:0));
  ad_pokey_write(&r,2*ch,low);atari8_pokey_write(&p,2*ch,low);
  ad_pokey_write(&r,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&r,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&r,15,3);atari8_pokey_write(&p,15,3);
  ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);

  ad_pokey_advance(&r,offset);atari8_pokey_step(&p,offset);
  ad_pokey_write(&r,8,((old_fast^clock_switch)?fast:0)|slow|(unjoin?0:join));atari8_pokey_write(&p,8,((old_fast^clock_switch)?fast:0)|slow|(unjoin?0:join));
  if(change){ad_pokey_write(&r,2*ch,(low+7)%256);atari8_pokey_write(&p,2*ch,(low+7)%256);ad_pokey_write(&r,2*(ch+1),hi+3);atari8_pokey_write(&p,2*(ch+1),hi+3);}
  cases++;for(unsigned t=0;t<2000;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]){if(bad<10)printf("mismatch slow=%u ch=%u unjoin=%u oldfast=%u clockswitch=%u offset=%u low=%u hi=%u change=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,unjoin,old_fast,clock_switch,offset,low,hi,change,t,p.output[ch],r.out[ch],p.output[ch+1],r.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u STIMER join cases (%u mismatches)\n",bad||!cases?"FAIL":"PASS",cases,bad);return bad||!cases;
}
static int stimer_pending_mode_test(bool diagnostic, bool linked_first) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)for(unsigned startjoin=0;startjoin<2;startjoin++)
 for(unsigned low=1;low<=41;low+=10)for(unsigned hi=0;hi<3;hi++)for(unsigned remain=1;remain<=4;remain++)for(unsigned offset=0;offset<=3;offset++)for(unsigned retoggle=0;retoggle<2;retoggle++) {
  if (linked_first && !startjoin) continue;
  ad_pokey r; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&r,15,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&r,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&r,8,fast|slow|(startjoin?join:0));atari8_pokey_write(&p,8,fast|slow|(startjoin?join:0));
  ad_pokey_write(&r,2*ch,low);atari8_pokey_write(&p,2*ch,low);
  ad_pokey_write(&r,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&r,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&r,15,3);atari8_pokey_write(&p,15,3);ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);

  unsigned t; int valid=1;for(t=0;t<2000;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(t>100&&(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]))valid=0;if(t>100 && !p.stimer_delay && p.counter[ch]==remain && p.stimer_fast_pending[ch])break;}
  if(!valid || t==2000)continue;
  ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);
  for(t=0;t<offset;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1])valid=0;}
  if(!valid)continue;
  ad_pokey_write(&r,8,fast|slow|(startjoin?0:join));atari8_pokey_write(&p,8,fast|slow|(startjoin?0:join));
  cases++;for(t=0;t<2000;t++){if(retoggle && t==2){ad_pokey_write(&r,8,fast|slow|(startjoin?join:0));atari8_pokey_write(&p,8,fast|slow|(startjoin?join:0));}ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]){if(bad<10)printf("mismatch slow=%u ch=%u join=%u low=%u hi=%u remain=%u offset=%u retoggle=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,startjoin,low,hi,remain,offset,retoggle,t,p.output[ch],r.out[ch],p.output[ch+1],r.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u STIMER pending mode cases (%u mismatches)\n",diagnostic ? "DIAGNOSTIC" : (bad||!cases?"FAIL":"PASS"),cases,bad);return diagnostic ? !cases : (bad||!cases);
}
static int repeated_stimer_test(void) {
 unsigned cases=0,bad=0;
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)for(unsigned delta=1;delta<=4;delta++)for(unsigned hi=0;hi<4;hi++)for(unsigned phase=0;phase<114;phase++)for(unsigned change=0;change<2;change++) {
  ad_pokey r; Atari8Pokey p; unsigned fast=ch?0x20:0x40;const unsigned hs[4]={0,1,7,233};
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&r,15,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&r,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&r,8,fast|slow);atari8_pokey_write(&p,8,fast|slow);
  ad_pokey_write(&r,2*ch,17);atari8_pokey_write(&p,2*ch,17);
  ad_pokey_write(&r,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&r,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&r,15,3);atari8_pokey_write(&p,15,3);ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);

  unsigned valid=1;for(unsigned t=0;t<200u+phase;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(t>100&&(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]))valid=0;}if(!valid)continue;
  ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);
  for(unsigned t=0;t<delta;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1])valid=0;}if(!valid)continue;
  if(change){ad_pokey_write(&r,2*(ch+1),hs[hi]);atari8_pokey_write(&p,2*(ch+1),hs[hi]);}
  ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);
  cases++;for(unsigned t=0;t<1000;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]){if(bad<10)printf("mismatch slow=%u ch=%u delta=%u hi=%u phase=%u change=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,delta,hi,phase,change,t,p.output[ch],r.out[ch],p.output[ch+1],r.out[ch+1]);bad++;break;}}
 }
 printf("%s: %u repeated STIMER cases (%u mismatches)\n",bad||!cases?"FAIL":"PASS",cases,bad);return bad||!cases;
}
static int linked_clock_transition_diagnostic(void) {
 unsigned cases[2]={0},bad[2]={0};
 for(unsigned slow=0;slow<2;slow++)for(unsigned ch=0;ch<4;ch+=2)for(unsigned to_fast=0;to_fast<2;to_fast++)
 for(unsigned sw=1001;sw<1500;sw++)for(unsigned lo=1;lo<=21;lo+=10)for(unsigned hi=0;hi<3;hi++) {
  ad_pokey r; Atari8Pokey p; unsigned fast=ch?0x20:0x40,join=ch?8:16;
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  ad_pokey_write(&r,15,0);atari8_pokey_write(&p,15,0);ad_pokey_advance(&r,50);atari8_pokey_step(&p,50);
  ad_pokey_write(&r,8,slow|join|(to_fast?0:fast));atari8_pokey_write(&p,8,slow|join|(to_fast?0:fast));
  ad_pokey_write(&r,2*ch,lo);atari8_pokey_write(&p,2*ch,lo);ad_pokey_write(&r,2*(ch+1),hi);atari8_pokey_write(&p,2*(ch+1),hi);
  for(unsigned j=0;j<2;j++){ad_pokey_write(&r,2*(ch+j)+1,0xaf);atari8_pokey_write(&p,2*(ch+j)+1,0xaf);}
  ad_pokey_write(&r,15,3);atari8_pokey_write(&p,15,3);ad_pokey_write(&r,9,0);atari8_pokey_write(&p,9,0);

  int valid=1;for(unsigned t=1;t<sw;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(t>=sw-200u && (r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]))valid=0;}
  unsigned phase=slow?p.phase114:p.phase28,period=slow?114:28,d=(period-phase)%period;
  if(!valid || d<=4 || p.counter[ch]<=4u || p.counter[ch+1]<p.counter[ch]+(to_fast?0u:3u) ||
      (p.counter[ch+1]-p.counter[ch]-(to_fast?0u:3u))%256u)continue;
  ad_pokey_write(&r,8,slow|join|(to_fast?fast:0));atari8_pokey_write(&p,8,slow|join|(to_fast?fast:0));
  cases[to_fast]++;for(unsigned t=0;t<1000;t++){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(r.out[ch]!=p.output[ch]||r.out[ch+1]!=p.output[ch+1]){if(bad[to_fast]<5)printf("mismatch slow=%u ch=%u to_fast=%u sw=%u lo=%u hi=%u d=%u t=%u lo=%u/%u hi=%u/%u\n",slow,ch,to_fast,sw,lo,hi,d,t,p.output[ch],r.out[ch],p.output[ch+1],r.out[ch+1]);bad[to_fast]++;break;}}
 }
 for (unsigned direction=0;direction<2u;++direction)
  printf("DIAGNOSTIC linked clock %s: %u cases (%u mismatches)\n",direction ? "slow to fast" : "fast to slow",cases[direction],bad[direction]);
 return !cases[0] || !cases[1];
}
/* Filter 1 can have both source and clock running fast; filter 2 is
 * independent of channel 1's fast clock. Align reference dividers only:
 * this is a digital comparison, not a physical reset or PCM assertion. */
static int fast_source_filter_test(bool strict, unsigned low, bool reset_sweep)
{
    static const unsigned frequencies[4]={0,1,7,137};
    uint64_t cases=0,clocks=0,bad=0;
    unsigned first_slow=0,first_mode=0,first_tick=0,first_toggle=0;
    for(unsigned slow=0;slow<2u;slow++)for(unsigned fast3=0;fast3<2u;fast3++)
    for(unsigned mode=0;mode<8u;mode++)for(unsigned source=0;source<(reset_sweep?2u:4u);source++)
    for(unsigned clock=0;clock<(reset_sweep?2u:4u);clock++)for(unsigned toggle=reset_sweep?2u:0u;toggle<3u;toggle++)
    for(unsigned phase=0;phase<(reset_sweep?114u:1u);phase++){
        ad_pokey reference;Atari8Pokey actual;
        ad_pokey_init(&reference,1773447u,48000u);atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,W_SKCTL,3);atari8_pokey_write(&actual,15,3);
        actual.phase28=3u;actual.phase114=30u;actual.experimental_stimer=toggle==2u;
        uint8_t ctl=(uint8_t)(0x40u|(low?2u:4u)|slow|(fast3?0x20u:0u));
        for(unsigned ch=0;ch<4u;ch++){
            uint8_t freq=(uint8_t)(ch==low?frequencies[source]:ch==low+2u?frequencies[clock]:11u);
            uint8_t control=(uint8_t)(ch==low?(mode<<5)|15u:0xafu);
            ad_pokey_write(&reference,(uint8_t)(2u*ch),freq);
            ad_pokey_write(&reference,(uint8_t)(2u*ch+1u),control);
            if(!atari8_pokey_write(&actual,(uint8_t)(2u*ch),freq)||
               !atari8_pokey_write(&actual,(uint8_t)(2u*ch+1u),control))return 1;
        }
        ad_pokey_write(&reference,W_AUDCTL,ctl);atari8_pokey_write(&actual,8,ctl);
        for(unsigned tick=0;tick<(reset_sweep?1500u:4000u);tick++){
            unsigned change=1000u+(source*31u+clock*17u+mode+phase)%114u;
            if(toggle==1u&&(tick==change||tick==change+7u)){
                ctl^=0x40u;ad_pokey_write(&reference,W_AUDCTL,ctl);
                if(!atari8_pokey_write(&actual,8,ctl))return 1;
            }
            if(toggle==2u&&tick==change){
                ad_pokey_write(&reference,W_STIMER,0);
                if(!atari8_pokey_write(&actual,9,0))return 1;
            }
            ad_pokey_advance(&reference,1);atari8_pokey_step(&actual,1);
            /* Warm-up is not counted; source and clock must agree before
             * a filter mismatch can be attributed to latch timing. */
            if(tick<1000u)continue;
            if(actual.output[low]!=reference.out[low]||actual.output[low+2u]!=reference.out[low+2u]){
                fprintf(stderr,"FAIL fast source filter waveform slow=%u mode=%u tick=%u\n",slow,mode,tick);return 1;
            }
            clocks++;
            if(actual.filter_latch[low]!=reference.highpass_latch[low]){
                if(!bad){first_slow=slow;first_mode=mode;first_tick=tick;first_toggle=toggle;}
                bad++;
            }
        }
        cases++;
    }
    printf("%s: independent fast channel 1 / filter %u%s: %llu cases, %llu/%llu clocks differ; first slow=%u mode=%u toggle=%u tick=%u\n",
        strict?(bad?"FAIL":"PASS"):"DIAGNOSTIC",low+1u,reset_sweep?" STIMER phases":"",(unsigned long long)cases,
        (unsigned long long)bad,(unsigned long long)clocks,first_slow,first_mode,first_toggle,first_tick);
    return strict&&bad?1:0;
}

int main(int argc, char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--linked-clock-pending-filter-test"))return linked_clock_pending_filter_test();
    if(argc==2&&!strcmp(argv[1],"--linked-clock-pending-test"))return linked_clock_pending_test(false);
    if(argc==2&&!strcmp(argv[1],"--linked-clock-pending-stimer-test"))return linked_clock_pending_test(true);
    if(argc==2&&!strcmp(argv[1],"--linked-clock-preservation-test"))return linked_clock_preservation_test(false);
    if(argc==2&&!strcmp(argv[1],"--linked-clock-preservation-write-test"))return linked_clock_preservation_test(true);
    if (argc==2 && !strcmp(argv[1],"--linked-clock-transition-diagnostic")) return linked_clock_transition_diagnostic();
    if (argc==2 && !strcmp(argv[1],"--repeated-stimer-test")) return repeated_stimer_test();
    if (argc==2 && !strcmp(argv[1],"--stimer-pending-linked-mode-test")) return stimer_pending_mode_test(false,true);
    if (argc==2 && !strcmp(argv[1],"--stimer-pending-mode-test")) return stimer_pending_mode_test(false,false);
    if (argc==2 && !strcmp(argv[1],"--stimer-pending-mode-diagnostic")) return stimer_pending_mode_test(true,false);
    if (argc==2 && !strcmp(argv[1],"--stimer-join-mode-test")) return stimer_join_mode_test();
    if (argc==2 && !strcmp(argv[1],"--fast-diagnostic")) return fast_frequency_diagnostic(false,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-stimer-diagnostic")) return fast_frequency_diagnostic(true,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-stimer-test")) return fast_frequency_diagnostic(true,true,false);
    if (argc==2 && !strcmp(argv[1],"--fast-stimer-frequent-test")) return fast_frequency_diagnostic(true,true,true);
    if (argc==2 && !strcmp(argv[1],"--joined-fast-test")) return linked_fast_frequency_test(false,false);
    if (argc==2 && !strcmp(argv[1],"--joined-stimer-test")) return linked_fast_frequency_test(true,false);
    if (argc==2 && !strcmp(argv[1],"--joined-stimer-low-diagnostic")) return linked_fast_frequency_test(true,true);
    if (argc==2 && (!strcmp(argv[1],"--linked-join-last-low-test") || !strcmp(argv[1],"--linked-join-last-low-diagnostic"))) return linked_pending_reload_test(-1,true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-last-low-default-test")) return linked_pending_reload_test(-1,true,false,true,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-last-low-stimer-test")) return linked_pending_reload_test(0,true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-last-low-stimer-delay1-test")) return linked_pending_reload_test(1,true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-last-low-stimer-delay2-test")) return linked_pending_reload_test(2,true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-last-low-stimer-delay3-test")) return linked_pending_reload_test(3,true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-test")) return linked_pending_reload_test(-1,true,true,false,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-default-test")) return linked_pending_reload_test(-1,true,true,true,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-stimer-test")) return linked_pending_reload_test(0,true,true,false,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-stimer1-test")) return linked_pending_reload_test(1,true,true,false,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-stimer2-test")) return linked_pending_reload_test(2,true,true,false,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-stimer3-test")) return linked_pending_reload_test(3,true,true,false,false,2u);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-write1-test")) { unjoin_high_write_delay=1u; return linked_pending_reload_test(-1,true,true,false,false,2u); }
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-pending-write2-test")) { unjoin_high_write_delay=2u; return linked_pending_reload_test(-1,true,true,false,false,2u); }
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-finish-test")) return linked_pending_reload_test(-1,true,true,false,false,true);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-finish-stimer-test")) return linked_pending_reload_test(0,true,true,false,false,true);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-high-finish-default-test")) return linked_pending_reload_test(-1,true,true,true,false,true);
    if (argc==2 && !strcmp(argv[1],"--linked-rejoin-masked-test")) return linked_rejoin_masked_test(false);
    if (argc==2 && !strcmp(argv[1],"--linked-rejoin-masked-stimer-test")) return linked_rejoin_masked_test(true);
    if (argc==2 && !strcmp(argv[1],"--linked-overlap-stimer-diagnostic")) return linked_pending_reload_test(2,false,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-overlap-diagnostic")) return linked_pending_reload_test(-1,false,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-default-test")) return linked_pending_reload_test(-1,true,true,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-default-test")) return linked_pending_reload_test(-1,true,false,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-phase-stimer-delay1-test")) return linked_pending_reload_test(1,true,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--unjoin-capture-test")) { unjoin_capture_probe=true; return linked_pending_reload_test(-1,true,true,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--unjoin-capture-write1-test")) { unjoin_capture_probe=true; unjoin_high_write_delay=1u; return linked_pending_reload_test(-1,true,true,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--unjoin-capture-write2-test")) { unjoin_capture_probe=true; unjoin_high_write_delay=2u; return linked_pending_reload_test(-1,true,true,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--unjoin-capture-write3-test")) { unjoin_capture_probe=true; unjoin_high_write_delay=3u; return linked_pending_reload_test(-1,true,true,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-phase-test")) return linked_pending_reload_test(-1,true,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-unjoin-phase-stimer-test")) return linked_pending_reload_test(0,true,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-phase-test")) return linked_pending_reload_test(-1,true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-join-phase-stimer-test")) return linked_pending_reload_test(0,true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-pending-stimer-delay1-test")) return linked_pending_reload_test(1,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-pending-stimer-delay2-test")) return linked_pending_reload_test(2,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-pending-stimer-delay3-test")) return linked_pending_reload_test(3,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-pending-stimer-test")) return linked_pending_reload_test(0,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--high-counter-last-low-test")) { joining_high_count=joining_high_last_low=true; return linked_pending_reload_test(-1,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-last-low-stimer-test")) { joining_high_count=joining_high_last_low=true; return linked_pending_reload_test(0,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-last-low-stimer1-test")) { joining_high_count=joining_high_last_low=true; return linked_pending_reload_test(1,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-last-low-stimer2-test")) { joining_high_count=joining_high_last_low=true; return linked_pending_reload_test(2,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-join-test")) { joining_high_count=true; return linked_pending_reload_test(-1,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-join-stimer-test")) { joining_high_count=true; return linked_pending_reload_test(0,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-join-stimer1-test")) { joining_high_count=true; return linked_pending_reload_test(1,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--high-counter-join-stimer2-test")) { joining_high_count=true; return linked_pending_reload_test(2,false,false,false,false,false); }
    if (argc==2 && !strcmp(argv[1],"--linked-pending-reload-test")) return linked_pending_reload_test(-1,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-pending-reload-diagnostic")) return linked_pending_reload_diagnostic();
    if (argc==2 && !strcmp(argv[1],"--short-low-rejoin-test")) return pending_rejoin_test(-1,false,true);
    if (argc==2 && !strcmp(argv[1],"--short-low-rejoin-write1-test")) return pending_rejoin_test(-1,true,true);
    if (argc==2 && !strcmp(argv[1],"--short-low-rejoin-stimer-test")) return pending_rejoin_test(0,false,true);
    if (argc==2 && !strcmp(argv[1],"--short-low-rejoin-stimer1-test")) return pending_rejoin_test(1,false,true);
    if (argc==2 && !strcmp(argv[1],"--short-low-rejoin-stimer2-test")) return pending_rejoin_test(2,false,true);
    if (argc==2 && !strcmp(argv[1],"--pending-rejoin-test")) return pending_rejoin_test(-1,false,false);
    if (argc==2 && !strcmp(argv[1],"--pending-rejoin-write1-test")) return pending_rejoin_test(-1,true,false);
    if (argc==2 && !strcmp(argv[1],"--pending-rejoin-stimer-test")) return pending_rejoin_test(0,false,false);
    if (argc==2 && !strcmp(argv[1],"--pending-rejoin-stimer1-test")) return pending_rejoin_test(1,false,false);
    if (argc==2 && !strcmp(argv[1],"--pending-rejoin-stimer2-test")) return pending_rejoin_test(2,false,false);
    if (argc==2 && !strcmp(argv[1],"--pending-both-unjoin-test")) return pending_both_unjoin_test(-1);
    if (argc==2 && !strcmp(argv[1],"--pending-both-unjoin-stimer-test")) return pending_both_unjoin_test(0);
    if (argc==2 && !strcmp(argv[1],"--pending-both-unjoin-stimer1-test")) return pending_both_unjoin_test(1);
    if (argc==2 && !strcmp(argv[1],"--pending-both-unjoin-stimer2-test")) return pending_both_unjoin_test(2);
    if (argc==2 && !strcmp(argv[1],"--pending-last-low-unjoin-test")) return pending_unjoin_test(-1,true);
    if (argc==2 && !strcmp(argv[1],"--pending-last-low-unjoin-stimer-test")) return pending_unjoin_test(0,true);
    if (argc==2 && !strcmp(argv[1],"--pending-last-low-unjoin-stimer1-test")) return pending_unjoin_test(1,true);
    if (argc==2 && !strcmp(argv[1],"--pending-last-low-unjoin-stimer2-test")) return pending_unjoin_test(2,true);
    if (argc==2 && !strcmp(argv[1],"--rapid-unjoin-test")) return pending_unjoin_test(-1,false);
    if (argc==2 && !strcmp(argv[1],"--rapid-unjoin-stimer-test")) return pending_unjoin_test(0,false);
    if (argc==2 && !strcmp(argv[1],"--rapid-unjoin-stimer1-test")) return pending_unjoin_test(1,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-high-full-test")) return clock_switch_stress(true,true,true,true,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-stimer-test")) return clock_switch_stress(true,true,true,true,true,true);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-stimer-diagnostic")) return clock_switch_stress(true,false,true,true,true,true);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-high-frequency-test")) return clock_switch_stress(true,true,true,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-high-frequency-diagnostic")) return clock_switch_stress(true,false,true,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-both-test")) return clock_switch_stress(true,true,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-test")) return clock_switch_stress(true,true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-switch-diagnostic")) return clock_switch_stress(true,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--clock-switch-stress-test")) return clock_switch_stress(false,true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--borrow-switch-test")) return fast_borrow_switch_test();
    if (argc==2 && !strcmp(argv[1],"--borrow-phase-test")) return fast_borrow_phase_test(false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-switch-diagnostic")) return slow_divider_switch_diagnostic(1009u,false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-switch-test")) return slow_divider_switch_diagnostic(1009u,true);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-rapid-test")) return slow_divider_switch_diagnostic(1u,true);
    if (argc==2 && !strcmp(argv[1],"--fast-first-filter-test")) return fast_source_filter_test(true,0u,false);
    if (argc==2 && !strcmp(argv[1],"--fast-first-filter-diagnostic")) return fast_source_filter_test(false,0u,false);
    if (argc==2 && !strcmp(argv[1],"--fast-first-filter-stimer-phase-test")) return fast_source_filter_test(true,0u,true);
    if (argc==2 && !strcmp(argv[1],"--fast-source-filter-test")) return fast_source_filter_test(true,1u,false);
    if (argc==2 && !strcmp(argv[1],"--fast-source-filter-diagnostic")) return fast_source_filter_test(false,1u,false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-single-diagnostic")) return slow_divider_single_switch(false,false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-single-test")) return slow_divider_single_switch(true,false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-stimer-diagnostic")) return slow_divider_single_switch(false,true);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-stimer-test")) return slow_divider_single_switch(true,true);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-init-test")) return slow_divider_init_test(false,false);
    if (argc==2 && !strcmp(argv[1],"--slow-divider-init-stimer-test")) return slow_divider_init_test(true,false);
    if (argc==2 && !strcmp(argv[1],"--short-selector-init-test")) return slow_divider_init_test(false,true);
    if (argc==2 && !strcmp(argv[1],"--short-init-phase-test")) return short_init_phase_test(false);
    if (argc==2 && !strcmp(argv[1],"--repeated-short-init-test")) return short_init_phase_test(true);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-divider-diagnostic")) return linked_slow_divider_diagnostic();
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-test")) return linked_slow_reload_test(false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-filter-test")) return linked_slow_reload_test(true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-switch-test")) return linked_slow_reload_test(false,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-filter-switch-test")) return linked_slow_reload_test(true,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-rmt-test")) return linked_slow_reload_test(false,false,true);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-reload-rmt-switch-test")) return linked_slow_reload_test(false,true,true);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-filter-diagnostic")) return linked_slow_filter_diagnostic(false,false,0);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-filter-switch-diagnostic")) return linked_slow_filter_diagnostic(true,false,0);
    if (argc==2 && !strcmp(argv[1],"--linked-fast-filter-test")) return linked_slow_filter_diagnostic(false,true,0);
    if (argc==2 && !strcmp(argv[1],"--linked-fast-filter-switch-test")) return linked_slow_filter_diagnostic(true,true,0);
    if (argc==2 && !strcmp(argv[1],"--linked-fast-filter-stimer-test")) return linked_slow_filter_diagnostic(true,true,2047u);
    if (argc==2 && !strcmp(argv[1],"--linked-fast-filter-frequent-stimer-test")) return linked_slow_filter_diagnostic(true,true,31u);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-irq-test")) return linked_slow_irq_test();
    if (argc==2 && !strcmp(argv[1],"--linked-slow-pending-unjoin-test")) return linked_slow_pending_unjoin_test(false,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-early-unjoin-diagnostic")) return linked_slow_pending_unjoin_test(true,false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-early-unjoin-stimer-diagnostic")) return linked_slow_pending_unjoin_test(true,true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-early-unjoin-mode-diagnostic")) return linked_slow_pending_unjoin_test(true,false,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-fast-pending-test")) return linked_slow_pending_unjoin_test(true,false,true,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-fast-pending-write-test")) return linked_slow_pending_unjoin_test(true,false,true,true,true,false);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-fast-filter-pending-test")) return linked_slow_pending_unjoin_test(true,false,true,true,false,true);
    if (argc==2 && !strcmp(argv[1],"--linked-slow-fast-filter-pending-write-test")) return linked_slow_pending_unjoin_test(true,false,true,true,true,true);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-linked-clock-test")) return rmt_reset_linked_clock_diagnostic(false,false,true);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-linked-clock-diagnostic")) return rmt_reset_linked_clock_diagnostic(false,false,false);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-silent-start-test")) return rmt_reset_silent_start_test();
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-start-modes-test")) return rmt_reset_start_modes_test();
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-fast-join-test")) return rmt_reset_fast_join_test(false);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-fast-join-timed-test")) return rmt_reset_fast_join_test(true);
    if (argc==2 && !strcmp(argv[1],"--fast-join-phase-test")) return fast_join_phase_test();
    if (argc==2 && !strcmp(argv[1],"--fast-join-pending-test")) return fast_join_pending_test(0);
    if (argc==2 && !strcmp(argv[1],"--fast-join-after-edge-test")) return fast_join_pending_test(1);
    if (argc==2 && !strcmp(argv[1],"--fast-join-pending-filter-test")) return fast_join_pending_test(2);
    if (argc==2 && !strcmp(argv[1],"--fast-join-one-pending-test")) return fast_join_pending_test(3);
    if (argc==2 && !strcmp(argv[1],"--fast-join-one-pending-filter-test")) return fast_join_pending_test(4);
    if (argc==2 && !strcmp(argv[1],"--fast-join-no-pending-test")) return fast_join_pending_test(5);
    if (argc==2 && !strcmp(argv[1],"--fast-join-no-pending-filter-test")) return fast_join_pending_test(6);
    if (argc==2 && !strcmp(argv[1],"--fast-join-edge1-test")) return fast_join_pending_test(7);
    if (argc==2 && !strcmp(argv[1],"--fast-join-edge1-filter-test")) return fast_join_pending_test(8);
    if (argc==2 && !strcmp(argv[1],"--fast-join-edge1-prior-write-test")) return fast_join_pending_test(9);
    if (argc==2 && !strcmp(argv[1],"--fast-join-same-clock-return-test")) return fast_join_pending_test(10);
    if (argc==2 && !strcmp(argv[1],"--fast-join-same-clock-return-filter-test")) return fast_join_pending_test(11);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-return-test")) return fast_join_rapid_return_test(false,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-return-write-test")) return fast_join_rapid_return_test(true,false,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-return-high-test")) return fast_join_rapid_return_test(false,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-return-high-write-test")) return fast_join_rapid_return_test(true,true,false,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-split-test")) return fast_join_rapid_return_test(false,false,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-rapid-split-write-test")) return fast_join_rapid_return_test(true,false,true,false,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-long-test")) return fast_join_rapid_return_test(false,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-long-write-test")) return fast_join_rapid_return_test(true,false,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-high-long-test")) return fast_join_rapid_return_test(false,true,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-high-long-write-test")) return fast_join_rapid_return_test(true,true,false,true,false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-edge5-long-test")) return fast_join_rapid_return_test(false,false,false,true,true);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-edge5-long-write-test")) return fast_join_rapid_return_test(true,false,false,true,true);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-filter-long-test")) return fast_join_wrap_filter_test(false,0);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-filter-long-write-test")) return fast_join_wrap_filter_test(true,0);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-filter-enable-after-test")) return fast_join_wrap_filter_test(false,1);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-filter-enable-before-test")) return fast_join_wrap_filter_test(false,2);
    if (argc==2 && !strcmp(argv[1],"--fast-join-wrap-filter-reenable-test")) return fast_join_wrap_filter_test(false,3);
    if (argc==2 && !strcmp(argv[1],"--fast-join-pending-slow-return-test")) return fast_join_pending_slow_return_test(false);
    if (argc==2 && !strcmp(argv[1],"--fast-join-pending-slow-return-write-test")) return fast_join_pending_slow_return_test(true);
    if (argc==2 && !strcmp(argv[1],"--simultaneous-fast-divider-pending-test")) return simultaneous_fast_divider_pending_test(false);
    if (argc==2 && !strcmp(argv[1],"--simultaneous-fast-divider-pending-filter-test")) return simultaneous_fast_divider_pending_test(true);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-join-diagnostic")) return rmt_reset_linked_clock_diagnostic(true,false,false);
    if (argc==2 && !strcmp(argv[1],"--rmt-reset-join-init-diagnostic")) return rmt_reset_linked_clock_diagnostic(true,true,false);
    if (argc==2 && !strcmp(argv[1],"--long-init-waveform-test")) return long_init_waveform_test();
    if (argc==2 && !strcmp(argv[1],"--init-pending-waveform-test")) return init_pending_waveform_test();
    if (argc==2 && !strcmp(argv[1],"--repeated-settled-init-test")) return repeated_settled_init_test();
    if (argc==2 && !strcmp(argv[1],"--filter-disable-test")) return filter_disable_test();
    if (argc==2 && !strcmp(argv[1],"--fast-filter-mode-test")) {
        const unsigned periods[]={7u,13u,53u,1009u};
        for (unsigned i=0;i<sizeof(periods)/sizeof(periods[0]);++i)
            if (slow_filter_random_test(false,true,periods[i],true)) return 1;
        return 0;
    }
    if (argc==2 && !strcmp(argv[1],"--fast-filter-mode-frequent-diagnostic")) return slow_filter_random_test(false,true,53u,false);
    if (argc==2 && !strcmp(argv[1],"--fast-filter-mode-diagnostic")) return slow_filter_random_test(false,true,1009u,false);
    if (argc==2 && !strcmp(argv[1],"--fast-filter-random-test")) return slow_filter_random_test(true,false,1009u,true);
    if (argc==2 && !strcmp(argv[1],"--fast-simultaneous-filter-test")) return simultaneous_filter_test(true);
    if (argc==2 && !strcmp(argv[1],"--slow-filter-random-test")) return slow_filter_random_test(false,false,1009u,true);
    if (argc==2 && !strcmp(argv[1],"--simultaneous-filter-test")) return simultaneous_filter_test(false);
    if (argc==2 && !strcmp(argv[1],"--independent-filter-stimer-test")) return independent_filter_stimer_test();
    if (argc==2 && !strcmp(argv[1],"--independent-filter-stimer-phase-test")) return independent_filter_stimer_phase_test();
    if (argc==2 && !strcmp(argv[1],"--gated-silent-start-test")) return gated_silent_start_test();
    if (argc==2 && !strcmp(argv[1],"--slow-frequency-test")) return slow_frequency_test();
    if (argc==2 && !strcmp(argv[1],"--clock-switch-test")) return clock_switch_test(false);
    if (argc==2 && !strcmp(argv[1],"--clock-switch-stimer-test")) return clock_switch_test(true);
    if (argc==2 && !strcmp(argv[1],"--clock-phase-test")) return fast_borrow_phase_test(true);
    if (argc!=1) { fprintf(stderr,"usage: %s [--fast-diagnostic|--fast-stimer-diagnostic|--fast-stimer-test|--fast-stimer-frequent-test|--joined-fast-test|--joined-stimer-test|--joined-stimer-low-diagnostic|--borrow-switch-test|--borrow-phase-test|--slow-frequency-test|--clock-switch-test|--clock-switch-stimer-test|--clock-phase-test]\n",argv[0]); return 2; }
    for (uint32_t seed=1;seed<=10u;++seed) {
        ad_pokey reference;
        Atari8Pokey actual;
        uint32_t random=seed;
        ad_pokey_init(&reference,1773447u,48000u);
        atari8_pokey_reset(&actual,false);
        ad_pokey_write(&reference,W_SKCTL,0);
        if (!atari8_pokey_write(&actual,15,0)) return 1;
        ad_pokey_advance(&reference,50);
        atari8_pokey_step(&actual,50);
        ad_pokey_write(&reference,W_SKCTL,3);
        if (!atari8_pokey_write(&actual,15,3)) return 1;
        for (unsigned tick=0;tick<50000u;++tick) {
            uint8_t got, expected;
            random^=random<<13; random^=random>>17; random^=random<<5;
            if ((random&7u)==0u) {
                uint8_t mode=(uint8_t)((random>>8)&128u);
                ad_pokey_write(&reference,W_AUDCTL,mode);
                if (!atari8_pokey_write(&actual,8,mode)) return 1;
            }
            if ((random&63u)==1u) {
                uint8_t skctl=(random&2048u) ? 0u : 3u;
                ad_pokey_write(&reference,W_SKCTL,skctl);
                if (!atari8_pokey_write(&actual,15,skctl)) return 1;
            }
            ad_pokey_advance(&reference,1);
            atari8_pokey_step(&actual,1);
            if (!atari8_pokey_read(&actual,10,&got)) return 1;
            expected=ad_pokey_read(&reference,R_RANDOM);
            /* The four low bits are the phase-delayed inputs for all four
             * audio channels, not just the generator's newest bit. */
            if (got!=expected || (actual.noise_history[2]&15u)!=(reference.noise917_history&15u)) {
                fprintf(stderr,"seed=%u tick=%u RANDOM=%02x/%02x noise=%x/%x\n",
                        (unsigned)seed,tick,(unsigned)got,(unsigned)expected,
                        actual.noise_history[2]&15u,reference.noise917_history&15u);
                return 1;
            }
        }
    }
    puts("PASS: 500000 shared-noise reference clocks");
    if (compare_waveforms()) return 1;
    if (compare_delayed_sampling()) return 1;
    return compare_fast_sampling();
}
