#ifndef SAUTI_LZSS_REFERENCE_H
#define SAUTI_LZSS_REFERENCE_H
#include "../src/decoders/retro/atari8/atari8_sapr.h"
#include "c012294.h"
#include "rmt_reference_pcm.h"
#include <stdlib.h>

static bool digital(const Atari8Pokey *p,const ad_pokey *ref)
{
    unsigned level=0;
    for (unsigned i=0;i<4;i++) {
        if (p->output[i]!=ref->out[i]) return false;
        if (i<2 && p->filter_latch[i]!=ref->highpass_latch[i]) return false;
        unsigned gate=ref->out[i]^(i<2?ref->highpass_latch[i]:0);
        if (gate || (ref->AUDC[i]&16u)) level+=ref->AUDC[i]&15u;
    }
    return atari8_pokey_level(p)==level;
}

#endif
