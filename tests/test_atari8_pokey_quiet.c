/* The quiet-clock kernel against the complete model: every state byte after
 * every step, for random and for typical player register traffic. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "../src/decoders/retro/atari8/atari8_pokey_quiet_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint64_t seed;
static uint32_t rnd(void){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return (uint32_t)(seed>>16);}
static uint8_t value_for(unsigned reg,unsigned style)
{
    static const uint8_t ctl[]={0,1,0x10,0x18,0x50,0x78,0x28,0x04,0x06,0x02,0x64,0x80,0x81,0x40,0x60,0x7e};
    static const uint8_t skctl[]={3,3,3,3,0x8b,0x83,0,1,2,7,0x13,0x23};
    if (reg==8) return style ? ctl[rnd()%16u] : (uint8_t)rnd();
    if (reg==15) return style==2 ? 3u : skctl[rnd()%12u];
    if (reg<8 && !(reg&1u) && rnd()%3u==0) return (uint8_t)(rnd()%12u);
    return (uint8_t)rnd();
}
#define FIELD(name) {#name,offsetof(Atari8Pokey,name),sizeof(((Atari8Pokey *)0)->name)}
/* One pending marker alone, in an otherwise quiet chip, must stop the
 * shortcut. Players reach most of these only together with others. */
static bool every_marker_refuses(void)
{
    static const struct { const char *name; size_t at,size; } fields[]={
        FIELD(initial_poly_delay),FIELD(init_pending_pulse),FIELD(mux_active),FIELD(mux_block),
        FIELD(slow_high_delay),FIELD(slow_filter_capture),FIELD(slow_pair_event),FIELD(fast_borrow),
        FIELD(deferred_join_event),FIELD(unjoin_delayed_high),FIELD(stimer_delay),FIELD(stimer_irq_reset),
        FIELD(experimental_slow_irq),FIELD(filter_delay),FIELD(filter_unjoin_arm),FIELD(filter_fast_join_pending),
        FIELD(receive_wave_tail),FIELD(slow_join_origin_delay)};
    Atari8Pokey base; memset(&base,0,sizeof base); atari8_pokey_reset(&base,false);
    for (unsigned ch=0;ch<4u;++ch) atari8_pokey_write(&base,(uint8_t)(2u*ch),200u);
    atari8_pokey_step_full(&base,300u); Atari8Pokey p=base;
    if (!atari8_pokey_quiet(&p,1u)) { printf("FAIL idle chip is not quiet\n"); return false; }
    for (unsigned f=0;f<sizeof fields/sizeof fields[0];++f) for (size_t i=0;i<fields[f].size;++i) {
        p=base; ((uint8_t *)&p)[fields[f].at+i]=1u;
        if (atari8_pokey_quiet(&p,1u)) { printf("FAIL %s[%zu] does not stop the shortcut\n",fields[f].name,i); return false; }
    }
    return true;
}
int main(int argc,char **argv)
{
    if (!every_marker_refuses()) return 1;
    unsigned cases=argc>1 ? (unsigned)strtoul(argv[1],NULL,10) : 6000u;
    static const uint8_t regs[]={0,1,2,3,4,5,6,7,8,9,14,15};
    uint64_t clocks=0,quiet=0,typical=0,typical_quiet=0;
    for (unsigned c=0;c<cases;++c) {
        Atari8Pokey a,b; seed=UINT64_C(0x9e3779b97f4a7c15)*(c+1u);
        unsigned style=c%3u;
        memset(&a,0,sizeof a); atari8_pokey_reset(&a,c&1u);
        if (style!=2 && rnd()%2u) a.experimental_stimer=true;
        if (style==0 && rnd()%8u==0) a.experimental_slow_irq=true;
        b=a;
        for (unsigned burst=0;burst<24u;++burst) {
            unsigned writes=style==2 ? 9u : 1u+rnd()%4u;
            for (unsigned w=0;w<writes;++w) {
                unsigned reg=style==2 ? w : regs[rnd()%12u]; uint8_t v=value_for(reg,style);
                bool x=atari8_pokey_write(&a,(uint8_t)reg,v),y=atari8_pokey_write(&b,(uint8_t)reg,v);
                if (x!=y) { printf("FAIL write case %u\n",c); return 1; }
                if (style!=2 && rnd()%2u) {
                    uint32_t n=rnd()%7u; atari8_pokey_step(&a,n); atari8_pokey_step_full(&b,n);
                }
            }
            uint32_t left=style==2 ? 900u : 1u+rnd()%400u;
            while (left) {
                uint32_t n=rnd()%4u ? 1u : 1u+rnd()%60u; if (n>left) n=left;
                Atari8Pokey probe=a; uint32_t q=atari8_pokey_quiet(&probe,n);
                if (q>n || (q && atari8_pokey_level(&probe)!=atari8_pokey_level(&a))) {
                    printf("FAIL quiet clocks change the level, case %u\n",c); return 1; }
                if (!q && memcmp(&probe,&a,sizeof a)) { printf("FAIL refusal changes state, case %u\n",c); return 1; }
                quiet+=q; clocks+=n; if (style==2) { typical+=n; typical_quiet+=q; }
                atari8_pokey_step(&a,n); atari8_pokey_step_full(&b,n); left-=n;
                if (memcmp(&a,&b,sizeof a)) {
                    size_t i=0; while (((uint8_t *)&a)[i]==((uint8_t *)&b)[i]) ++i;
                    printf("FAIL case %u burst %u: state byte %zu, AUDCTL %02x SKCTL %02x\n",c,burst,i,a.audctl,a.skctl);
                    return 1;
                }
            }
        }
    }
    /* The shortcut must also be used, not merely be harmless. */
    if (typical_quiet*2u<typical) { printf("FAIL only %llu of %llu clocks quiet\n",(unsigned long long)typical_quiet,(unsigned long long)typical); return 1; }
    printf("PASS: quiet POKEY clocks, %llu compared, %llu%% quiet, %llu%% in player traffic\n",(unsigned long long)clocks,
        (unsigned long long)(quiet*100u/clocks),(unsigned long long)(typical_quiet*100u/typical));
    return 0;
}
