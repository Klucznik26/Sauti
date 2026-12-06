/* BSAC PNS: explicit modular random history, normalized independently per
 * window/band. No host-long overflow, global RNG or implicit channel state.
 * Correlation modes: ISO/IEC 14496-3:2001, 4.6.4.3.2 and 4.6.13.3.
 * A correlated pair shares a unit vector, not either channel's scaled output. */
#include "sauti_aac_bsac.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include <math.h>
#include <string.h>
int sauti_aac_bsac_pns_apply(const SautiAacBsacConfig *c,const SautiAacBsacHeader *h,
    const SautiAacBsacSpectrum *q,uint32_t *seed,float output[2][1024]) {
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    float next[2][1024];
    const uint16_t *offsets;
    unsigned idx,count,shortwin,total=0;
    uint32_t rng;
    uint32_t left_seed[8][64]={{0}};
    if(!c||!h||!q||!seed||!output||c->rate_index>=13||c->channels<1||c->channels>2||
       c->sample_rate!=rates[c->rate_index]||(c->frame_samples!=1024&&c->frame_samples!=960)||h->ics.window_sequence>3||
       !h->ics.group_count||h->ics.group_count>8||q->channels!=c->channels||q->frame_samples!=c->frame_samples)return 0;
    shortwin=h->ics.window_sequence==2;
    if(h->ics.window_count!=(shortwin?8u:1u))return 0;
    for(unsigned g=0;g<h->ics.group_count;g++){
        if(!h->ics.group_length[g]||total+h->ics.group_length[g]>h->ics.window_count)return 0;
        total+=h->ics.group_length[g];
    }
    if(total!=h->ics.window_count)return 0;
    idx=SAUTI_AAC_IDX(c->rate_index,c->frame_samples==960?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
    if(!sauti_aac_band_offsets(idx,shortwin,&offsets,&count)||h->ics.max_sfb>count)return 0;
    for(unsigned g=0;g<h->ics.group_count;g++)for(unsigned b=0;b<h->ics.max_sfb;b++){
        if(q->noise_mode[g][b]>3)return 0;
        for(unsigned ch=0;ch<c->channels;ch++)if(q->noise[ch][g][b]>1)return 0;
        if(q->noise_mode[g][b] && (q->noise[0][g][b]||(c->channels==2&&q->noise[1][g][b]))){
            if(q->noise_mode[g][b]==3)return -1; /* reserved */
            if(c->channels!=2||!q->noise[0][g][b]||!q->noise[1][g][b])return 0;
        }
    }
    for(unsigned ch=0;ch<c->channels;ch++)for(unsigned i=0;i<c->frame_samples;i++)
        if(!isfinite(output[ch][i]))return 0;
    memcpy(next,output,sizeof next);rng=*seed;
    for(unsigned ch=0;ch<c->channels;ch++){
        unsigned first_window=0;
        for(unsigned g=0;g<h->ics.group_count;g++){
            for(unsigned w=first_window;w<first_window+h->ics.group_length[g];w++){
                for(unsigned b=0;b<h->ics.max_sfb;b++){
                    if(!q->noise[ch][g][b])continue;
                    double gain=exp2(0.25*(double)q->scalefactor[ch][g][b]);
                    unsigned width=offsets[b+1u]-offsets[b];
                    double raw[1024],energy=0;
                    unsigned correlated=q->noise_mode[g][b]!=0;
                    uint32_t band_rng=ch&&correlated?left_seed[w][b]:rng;
                    if(!ch&&correlated)left_seed[w][b]=rng;
                    unsigned at=w*(shortwin?c->frame_samples/8u:c->frame_samples)+offsets[b];
                    for(unsigned i=0;i<width;i++){
                        band_rng=band_rng*UINT32_C(1664525)+UINT32_C(1013904223);
                        double v=band_rng<=INT32_MAX?(double)band_rng:(double)band_rng-4294967296.0;
                        raw[i]=v;energy+=v*v;
                    }
                    if(!width||!energy||!isfinite(gain))return 0;
                    double scale=gain/sqrt(energy);
                    if(ch&&q->noise_mode[g][b]==2)scale=-scale;
                    for(unsigned i=0;i<width;i++){
                        next[ch][at+i]=(float)(raw[i]*scale);
                        if(!isfinite(next[ch][at+i]))return 0;
                    }
                    if(!ch||!correlated)rng=band_rng;
                }
            }
            first_window+=h->ics.group_length[g];
        }
    }
    memcpy(output,next,sizeof next);*seed=rng;return 1;
}
