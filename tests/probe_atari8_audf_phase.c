/* Direct native generator test matching the external AUDF boundary probe.
 * Reports relative digital phase, not filtered/resampled PCM amplitude. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>

static void wr(Atari8Pokey *p, uint8_t reg, uint8_t value)
{
    if (!atari8_pokey_write(p, reg, value)) exit(1);
}

static const char *phase(unsigned delay, unsigned flags)
{
    Atari8Pokey p;
    atari8_pokey_reset(&p, true);
    p.experimental_stimer=(flags&1u)!=0;
    p.experimental_slow_irq=(flags&2u)!=0;
    wr(&p,14,0);
    wr(&p,15,0);
    wr(&p,8,0);
    for (unsigned ch=0;ch<4;++ch) {
        wr(&p,(uint8_t)(2u*ch),12);
        wr(&p,(uint8_t)(2u*ch+1u),ch<2?0xa3:0xa0);
    }
    wr(&p,9,0);
    atari8_pokey_step(&p,400);
    wr(&p,15,3);
    atari8_pokey_step(&p,delay);
    wr(&p,2,25);
    atari8_pokey_step(&p,500-delay);
    wr(&p,2,12);
    atari8_pokey_step(&p,2000);
    unsigned equal=0;
    for (unsigned i=0;i<728;++i) {
        equal+=(p.output[0]==p.output[1]);
        atari8_pokey_step(&p,1);
    }
    return equal==728?"IN_PHASE":equal==0?"OPPOSITE":"PARTIAL";
}

int main(void)
{
    for (unsigned d=350;d<=365;++d)
        printf("AUDF delay=%u legacy=%s STIMER=%s slow=%s combined=%s\n",
               d,phase(d,0),phase(d,1),phase(d,2),phase(d,3));
    return 0;
}
