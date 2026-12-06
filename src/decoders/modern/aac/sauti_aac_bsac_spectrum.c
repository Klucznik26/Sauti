/* Native BSAC spectral reconstruction. Probability tables are numeric data
 * with separate provenance; no reference decoding code is linked here. */
#include "sauti_aac_bsac.h"
#include "sauti_aac_bsac_tables.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    SautiAacBsacSpectrum output;
    SautiAacBsacArith arith;
    uint8_t input[4096]; size_t bits,cursor;
    int available;
    unsigned offset[8],start[8],end[8],extent[8],cband[8],qband[8];
    uint8_t model[2][8][32],plane[2][1024],sign[2][1024];
    uint32_t history[2][1024];
    uint8_t previous_vector[2][256],current_vector[2][256],stereo_done[8][64];
    int32_t sample[2][1024];
    unsigned noise_first[2],noise_energy[2];
    unsigned sba;
    size_t layer_cursor[SAUTI_BSAC_MAX_LAYERS],segment_limit[SAUTI_BSAC_MAX_LAYERS];
    struct {
        SautiAacBsacArith arith;
        size_t cursor,bits;
        int available;
    } refinement[SAUTI_BSAC_MAX_LAYERS];
} Work;
/* Concatenate layers within a segment and isolate each segment's lookahead.
 * Offsets are bit offsets: layer boundaries need not be byte aligned.
 * ISO/IEC 14496-3:2001, 4.5.2.6.2.2.1 and 4.6.4.6.3. */
static int split_segments(Work *w,const SautiAacBsacPlan *p,const uint8_t *au,size_t length) {
    size_t at=0;unsigned first=0;
    for(unsigned l=0;l<p->selected_layers;l++){
        const SautiAacBsacLayer *a=&p->layer[l];
        size_t count=a->end_bit-a->start_bit;
        w->layer_cursor[l]=at;
        if(at>sizeof w->input*8u || count>sizeof w->input*8u-at)return 0;
        for(size_t i=0;i<count;i++,at++){
            size_t source=(size_t)a->start_bit+i;
            if(source<length*8u && ((au[source/8u]>>(7u-source%8u))&1u))
                w->input[at/8u]|=(uint8_t)(1u<<(7u-at%8u));
        }
        if(a->flush || l+1u==p->selected_layers){
            if(sizeof w->input*8u-at<32u)return 0;
            at+=32u;
            for(unsigned k=first;k<=l;k++)w->segment_limit[k]=at;
            first=l+1u;
        }
    }
    return 1;
}
static int symbol(Work *w,const uint16_t *cdf,unsigned count,unsigned *value) {
    if (!sauti_aac_bsac_arith_symbol(&w->arith,w->input,w->bits,&w->cursor,cdf,count,value)) return 0;
    w->available-=(int)w->arith.pending;
    return 1;
}
static int binary(Work *w,unsigned frequency,unsigned *value) {
    if (!sauti_aac_bsac_arith_binary(&w->arith,w->input,w->bits,&w->cursor,frequency,value)) return 0;
    w->available-=(int)w->arith.pending;
    return 1;
}
static int frequency(unsigned model,unsigned plane,uint32_t history,unsigned previous,
    unsigned position,unsigned current,unsigned *out) {
    int delta,index,row;
    if (!model || model>30 || !plane || plane>15 || previous>15 || position>3 || current>7) return 0;
    delta=(int)(model>=15?model-7u:(model+1u)/2u)-(int)plane;
    if (delta<0) return 0;
    row=sauti_bsac_offset_row[model];
    if (row<0 || row>=10) return 0;
    if (history) {
        index=sauti_bsac_large_offset[row*8+(delta>=4?7:delta+3)];
        if (index<0) return 0;
        index+=(int)(history>15?15:history-1u);
    } else {
        int step=sauti_bsac_small_offset[previous*32u+position*8u+current];
        index=sauti_bsac_large_offset[row*8+(delta>=3?3:delta)];
        if (index<0 || step<0) return 0;
        index+=step;
    }
    if (index>=1016) index=1015;
    *out=sauti_bsac_spectrum_prob[index];
    return 1;
}
static int spectra(Work *w,unsigned channels,unsigned first_group,unsigned groups,
    const unsigned *start,const unsigned *end,unsigned minimum) {
    unsigned highest=0;
    for (unsigned ch=0;ch<channels;ch++) for (unsigned g=first_group;g<groups;g++)
        for (unsigned i=start[g];i<end[g];i++)
            if (w->plane[ch][w->offset[g]+i]>highest) highest=w->plane[ch][w->offset[g]+i];
    for (unsigned plane=highest;plane>=minimum && plane;plane--) {
        if (w->available<=0) return 1;
        for (unsigned g=first_group;g<groups;g++) for (unsigned i=start[g];i<end[g];i++)
        for (unsigned ch=0;ch<channels;ch++) {
            unsigned at=w->offset[g]+i,vector=at/4u,bit;
            if (w->plane[ch][at]<plane) continue;
            if (!w->history[ch][at] || w->sign[ch][at]) {
                unsigned probability;
                if (i%4u==0) {
                    w->previous_vector[ch][vector]|=w->current_vector[ch][vector];
                    w->current_vector[ch][vector]=0;
                }
                if (!frequency(w->model[ch][g][i/32u],plane,w->history[ch][at],
                    w->previous_vector[ch][vector],i%4u,w->current_vector[ch][vector],&probability))return 0;
                if(w->sba && w->available<14){
                    unsigned minimum_probability=1u<<(14u-(unsigned)w->available);
                    if(probability<minimum_probability)probability=minimum_probability;
                    if(probability>16384u-minimum_probability)probability=16384u-minimum_probability;
                }
                if(!binary(w,probability,&bit))return 0;
                if (bit) {
                    int32_t magnitude=(int32_t)(1u<<(plane-1u));
                    w->sample[ch][at]+=w->sample[ch][at]<0?-magnitude:magnitude;
                }
                w->current_vector[ch][vector]=(uint8_t)((w->current_vector[ch][vector]<<1)|bit);
                w->history[ch][at]=(w->history[ch][at]<<1)|bit;
            }
            if (w->history[ch][at] && !w->sign[ch][at]) {
                if (w->available<=0) return 1;
                if (!binary(w,8192,&bit)) return 0;
                if (bit) w->sample[ch][at]=-w->sample[ch][at];
                w->sign[ch][at]=1;
            }
            w->plane[ch][at]--;
            if (w->available<=0) return 1;
        }
    }
    return 1;
}
static int band_models(Work *w,const SautiAacBsacConfig *c,const SautiAacBsacHeader *h,
    unsigned group,unsigned first,unsigned end) {
    for (unsigned ch=0;ch<c->channels;ch++) {
        unsigned type=h->cband_side_info_type[ch];
        unsigned book=first?sauti_bsac_cband_book[type]:7u;
        unsigned maximum=first?sauti_bsac_cband_max_later[type]:sauti_bsac_cband_max_initial[type];
        for (unsigned b=first;b<end;b++) {
            unsigned value;
            if (!symbol(w,sauti_bsac_cband_cdf+book*32u,32,&value)) return 0;
            w->model[ch][group][b]=(uint8_t)(value>maximum?maximum:value);
        }
    }
    return 1;
}
static int scalefactors(Work *w,const SautiAacBsacConfig *c,const SautiAacBsacHeader *h,
    unsigned group,unsigned first,unsigned end,unsigned base) {
    for (unsigned ch=0;ch<c->channels;ch++) {
        unsigned book=base?h->scf_model0[ch]:h->scf_model1[ch];
        for (unsigned b=first;b<end;b++) {
            unsigned value=0;
            if (c->channels==1) {
                if (h->pns_present && b>=h->pns_start_sfb) {
                    if (!symbol(w,sauti_bsac_noise_flag_cdf,2,&value)) return 0;
                    w->output.noise[0][group][b]=(uint8_t)value;
                }
            } else if (!w->stereo_done[group][b]) {
                if (h->stereo_mode!=2) {
                    if (h->stereo_mode==1 && !symbol(w,sauti_bsac_ms_cdf,2,&value)) return 0;
                    if (h->stereo_mode==3 && !symbol(w,sauti_bsac_stereo_cdf,4,&value)) return 0;
                    if (value==1) w->output.ms[group][b]=1;
                    else if (value>=2) w->output.intensity[group][b]=(uint8_t)(value-1u);
                    /* ISO 14496-3:2001 Table 4.39 explicitly disables PNS
                     * after optional M/S. Do not consume noise symbols: that
                     * would shift all following scale/spectrum decoding. */
                    if (h->pns_present && h->stereo_mode!=1 && b>=h->pns_start_sfb) {
                        for (unsigned q=0;q<2;q++) {
                            if (!symbol(w,sauti_bsac_noise_flag_cdf,2,&value)) return 0;
                            w->output.noise[q][group][b]=(uint8_t)value;
                        }
                        if (h->stereo_mode==3 && w->output.intensity[group][b]==2 &&
                            w->output.noise[0][group][b] && w->output.noise[1][group][b]) {
                            if (!symbol(w,sauti_bsac_noise_mode_cdf,4,&value)) return 0;
                            w->output.noise_mode[group][b]=(uint8_t)value;
                        }
                    }
                }
                w->stereo_done[group][b]=1;
            }
            if (w->output.noise[ch][group][b]) {
                if (w->noise_first[ch]) {
                    if (!symbol(w,sauti_bsac_noise_energy_cdf,512,&value)) return 0;
                    w->noise_energy[ch]=value; w->noise_first[ch]=0;
                }
                value=0;
                if (book && !symbol(w,sauti_bsac_scf_cdf+book*64u,64,&value)) return 0;
                w->output.scalefactor[ch][group][b]=(int16_t)((int)w->noise_energy[ch]-(int)value);
            } else if (ch==1 && w->output.intensity[group][b]) {
                value=0;
                if (book && !symbol(w,sauti_bsac_scf_cdf+book*64u,64,&value)) return 0;
                w->output.scalefactor[ch][group][b]=(int16_t)(value%2u?-(int)((value+1u)/2u):(int)(value/2u));
            } else {
                value=0;
                if (book && !symbol(w,sauti_bsac_scf_cdf+book*64u,64,&value)) return 0;
                w->output.scalefactor[ch][group][b]=(int16_t)((int)h->max_scalefactor[ch]-(int)value);
            }
        }
    }
    return 1;
}
int sauti_aac_bsac_spectrum_decode(const SautiAacBsacConfig *c,const uint8_t *au,
    size_t length,unsigned target,SautiAacBsacSpectrum *out) {
    SautiAacBsacHeader h;
    SautiAacBsacPlan plan;
    Work *w;
    unsigned window=0,all_start[8]={0};
    int result=0;
    if (!out) return 0;
    result=sauti_aac_bsac_header_parse(c,au,length,&h);
    if (result!=1) return result;
    if (!sauti_aac_bsac_plan(c,&h,target,&plan)) return 0;
    w=(Work *)calloc(1,sizeof *w);
    if (!w) return 0;
    result=0;
    w->output.channels=c->channels; w->output.frame_samples=c->frame_samples;
    w->sba=h.sba_mode;
    w->noise_first[0]=w->noise_first[1]=1;
    for (unsigned g=0;g<h.ics.group_count;g++) {
        w->offset[g]=h.ics.window_sequence==2?window*c->frame_samples/8u:0;
        window+=h.ics.group_length[g];
        if (h.stereo_mode==2) for (unsigned b=0;b<h.ics.max_sfb;b++) w->output.ms[g][b]=1;
    }
    if (!h.ics.max_sfb) goto success;
    if(w->sba){
        if(!split_segments(w,&plan,au,length))goto done;
    }else{
        w->bits=(plan.logical_end_bit>length*8u?plan.logical_end_bit:length*8u)+32u;
        if (w->bits>sizeof w->input*8u) goto done;
        memcpy(w->input,au,length); w->cursor=plan.payload_bit;
    }
    sauti_aac_bsac_arith_init(&w->arith);
    for (unsigned l=0;l<plan.base_layers;l++) w->extent[plan.layer[l].group]=plan.layer[l].frequency;
    for (unsigned l=0;l<plan.selected_layers;l++) {
        const SautiAacBsacLayer *a=&plan.layer[l];
        unsigned g=a->group,first=w->end[g];
        w->start[g]=first; w->end[g]=a->frequency;
        if (h.ics.window_sequence!=2 && l<plan.base_layers)
            w->extent[g]=plan.layer[plan.base_layers-1u].frequency;
        else if (l>=plan.base_layers) w->extent[g]=a->frequency;
        if(w->sba && (!l||plan.layer[l-1u].flush)){
            sauti_aac_bsac_arith_init(&w->arith);
            w->cursor=w->layer_cursor[l];w->bits=w->segment_limit[l];w->available=-1;
        }
        w->available+=(int)(a->end_bit-a->start_bit);
        if(w->sba && w->available<=0){
            for(unsigned ch=0;ch<c->channels;ch++)for(unsigned i=first;i<a->frequency;i++){
                unsigned m=w->model[ch][g][i/32u];
                w->plane[ch][w->offset[g]+i]=(uint8_t)(m>=15?m-7u:(m+1u)/2u);
            }
            w->cband[g]=a->cband;w->qband[g]=a->qband;
            continue;
        }
        if (!band_models(w,c,&h,g,w->cband[g],a->cband)) goto done;
        for (unsigned ch=0;ch<c->channels;ch++) for (unsigned i=first;i<a->frequency;i++) {
            unsigned m=w->model[ch][g][i/32u];
            w->plane[ch][w->offset[g]+i]=(uint8_t)(m>=15?m-7u:(m+1u)/2u);
        }
        w->cband[g]=a->cband;
        if (!scalefactors(w,c,&h,g,w->qband[g],a->qband,l<plan.base_layers)) goto done;
        w->qband[g]=a->qband;
        if (!spectra(w,c->channels,g,g+1u,w->start,w->end,l<plan.base_layers?h.base_snf:1u)) goto done;
        if(w->sba){
            if(a->flush && w->available>0){
                w->refinement[l].arith=w->arith;w->refinement[l].cursor=w->cursor;
                w->refinement[l].bits=w->bits;w->refinement[l].available=w->available;
            }
        }else if (w->available>0 && !spectra(w,c->channels,0,h.ics.group_count,all_start,w->extent,1)) goto done;
    }
    if(w->sba){
        unsigned begin[8]={0};
        memset(w->extent,0,sizeof w->extent);
        for(unsigned l=0;l<plan.base_layers;l++)w->extent[plan.layer[l].group]=plan.layer[l].frequency;
        for(unsigned l=0;l<plan.selected_layers;l++){
            const SautiAacBsacLayer *a=&plan.layer[l];
            if(h.ics.window_sequence!=2 && l<plan.base_layers)
                w->extent[0]=plan.layer[plan.base_layers-1u].frequency;
            else if(l>=plan.base_layers)w->extent[a->group]=a->frequency;
            if(w->refinement[l].available<=0)continue;
            w->arith=w->refinement[l].arith;w->cursor=w->refinement[l].cursor;
            w->bits=w->refinement[l].bits;w->available=w->refinement[l].available;
            if(!spectra(w,c->channels,0,h.ics.group_count,all_start,w->extent,1))goto done;
            for(unsigned k=l+1u;k<plan.selected_layers && w->available>0;k++){
                const SautiAacBsacLayer *next=&plan.layer[k];
                memcpy(begin,w->extent,sizeof begin);
                w->extent[next->group]=next->frequency;
                if(!spectra(w,c->channels,0,h.ics.group_count,begin,w->extent,1))goto done;
            }
        }
    }
    for (unsigned ch=0;ch<c->channels;ch++) {
        if (h.ics.window_sequence!=2) memcpy(w->output.quantized[ch],w->sample[ch],c->frame_samples*sizeof(int32_t));
        else {
            unsigned first_window=0,short_length=c->frame_samples/8u;
            for (unsigned g=0;g<h.ics.group_count;g++) {
                unsigned count=h.ics.group_length[g];
                for (unsigned i=0;i<short_length;i+=4) for (unsigned win=0;win<count;win++) for (unsigned k=0;k<4;k++)
                    w->output.quantized[ch][(first_window+win)*short_length+i+k]=w->sample[ch][w->offset[g]+i*count+4u*win+k];
                first_window+=count;
            }
        }
    }
success:
    *out=w->output;
    result=1;
done:
    free(w);
    return result;
}
