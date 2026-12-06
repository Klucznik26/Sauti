/* BSAC inverse quantization, stereo, TNS and AAC filter-bank integration.
 * State/output commit only after the whole frame is synthesized successfully. */
#include "sauti_aac_bsac.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

int sauti_aac_bsac_state_init(SautiAacBsacState *state,const SautiAacBsacConfig *config) {
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    SautiAacBsacState next;
    if (!state || !config || config->rate_index>=13 || config->sample_rate!=rates[config->rate_index] ||
        config->channels<1 || config->channels>2 || (config->frame_samples!=1024 && config->frame_samples!=960)) return 0;
    memset(&next,0,sizeof next); next.config=*config;
    for (unsigned ch=0;ch<config->channels;ch++)
        if (!sauti_aac_lc_synthesis_init(&next.channel[ch],0)) return 0;
    *state=next;return 1;
}
int sauti_aac_bsac_decode(SautiAacBsacState *state,const uint8_t *au,size_t length,unsigned target,float *pcm) {
    typedef struct {
        SautiAacBsacSpectrum q;
        SautiAacBsacState next;
        float spectrum[2][1024],output[2][1024];
    } Scratch;
    SautiAacBsacHeader h;
    const SautiAacBsacConfig *c;
    const uint16_t *offsets;
    unsigned idx,count,window=0,short_length;
    Scratch *s;
    int result;
    if (!state || !pcm) return 0;
    c=&state->config;
    result=sauti_aac_bsac_header_parse(c,au,length,&h);
    if (result!=1) return result;
    for (unsigned ch=0;ch<c->channels;ch++) if (state->channel[ch].initialized!=1) return 0;
    s=(Scratch *)calloc(1,sizeof *s);if (!s) return 0;
    result=sauti_aac_bsac_spectrum_decode(c,au,length,target,&s->q);
    if (result!=1) goto done;
    s->next=*state;
    idx=SAUTI_AAC_IDX(c->rate_index,c->frame_samples==960?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
    short_length=h.ics.window_sequence==2?c->frame_samples/8u:c->frame_samples;
    result=0;
    if (!sauti_aac_band_offsets(idx,h.ics.window_sequence==2,&offsets,&count) || h.ics.max_sfb>count) goto done;
    for (unsigned g=0;g<h.ics.group_count;g++) {
        for (unsigned b=0;b<h.ics.max_sfb;b++) {
            for (unsigned ch=0;ch<c->channels;ch++) {
                int scale=s->q.scalefactor[ch][g][b];
                double gain=scale?exp2(((double)scale-100.0)*0.25):0.0;
                if (s->q.noise[ch][g][b]) continue;
                if (ch==1 && s->q.intensity[g][b] && !s->q.noise[0][g][b] && !s->q.noise[1][g][b]) continue;
                for (unsigned w=window;w<window+h.ics.group_length[g];w++)
                    for (unsigned i=offsets[b];i<offsets[b+1u];i++) {
                        unsigned at=w*short_length+i;
                        int32_t q=s->q.quantized[ch][at];
                        double mag=fabs((double)q);
                        double v=mag*cbrt(mag)*gain;
                        s->spectrum[ch][at]=(float)(q<0?-v:v);
                    }
            }
            for (unsigned w=window;w<window+h.ics.group_length[g];w++)
                for (unsigned i=offsets[b];i<offsets[b+1u];i++) {
                    unsigned at=w*short_length+i;
                    if (c->channels==2 && s->q.ms[g][b]) {
                        float left=s->spectrum[0][at],right=s->spectrum[1][at];
                        s->spectrum[0][at]=left+right;s->spectrum[1][at]=left-right;
                    }
                }
        }
        window+=h.ics.group_length[g];
    }
    result=sauti_aac_bsac_pns_apply(c,&h,&s->q,&s->next.noise_seed,s->spectrum);
    if(result!=1)goto done;
    result=0;
    window=0;
    for(unsigned g=0;g<h.ics.group_count;g++){
        if(c->channels==2)for(unsigned b=0;b<h.ics.max_sfb;b++)if(s->q.intensity[g][b] && !s->q.noise[0][g][b] && !s->q.noise[1][g][b]){
            double gain=exp2(-0.25*(double)s->q.scalefactor[1][g][b]);
            if(s->q.intensity[g][b]==2)gain=-gain;
            for(unsigned w=window;w<window+h.ics.group_length[g];w++)
                for(unsigned i=offsets[b];i<offsets[b+1u];i++){
                    unsigned at=w*short_length+i;
                    s->spectrum[1][at]=(float)(s->spectrum[0][at]*gain);
                }
        }
        window+=h.ics.group_length[g];
    }
    for (unsigned ch=0;ch<c->channels;ch++) {
        if (!sauti_aac_lc_synthesis_spectral(&s->next.channel[ch],&h.ics,
            h.tns_present[ch]?&h.tns[ch]:NULL,idx,s->spectrum[ch],s->output[ch])) goto done;
        for (unsigned i=0;i<c->frame_samples;i++) if (!isfinite(s->output[ch][i])) goto done;
    }
    for (unsigned i=0;i<c->frame_samples;i++) for (unsigned ch=0;ch<c->channels;ch++)
        pcm[(size_t)i*c->channels+ch]=s->output[ch][i]*(1.0f/65536.0f);
    *state=s->next;result=1;
done:
    free(s);return result;
}

int sauti_aac_bsac_esc_decode(SautiAacBsacState *state,const SautiAacBsacEsc *classes,
    size_t count,unsigned target,float *pcm) {
    uint8_t au[2047];size_t length=0;
    if(!state||!pcm||!sauti_aac_bsac_esc_join(classes,count,au,sizeof au,&length))return 0;
    return sauti_aac_bsac_decode(state,au,length,target,pcm);
}
