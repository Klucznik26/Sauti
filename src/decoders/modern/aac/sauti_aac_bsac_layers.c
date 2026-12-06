/* BSAC layer geometry and budget planning. All offsets are checked before
 * committing the plan. Arithmetic state and probability model selection live
 * separately; this module neither reads payload bits nor synthesizes PCM. */
#include "sauti_aac_bsac.h"
#include "sauti_aac_bsac_tables.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include <string.h>

static unsigned grow(unsigned frequency,unsigned rate) {
    if (rate==48000 || rate==44100) {
        frequency+=8;
        return frequency+(frequency%32u?4u:0u);
    }
    return frequency+(rate==32000 || rate==24000 || rate==22050?16u:
                      rate==16000 || rate==12000 || rate==11025?32u:64u);
}
static unsigned short_base(unsigned bins,unsigned rate) {
    if (rate==48000 || rate==44100) {
        unsigned remainder=bins%32u;
        return bins/32u*32u+(remainder>=16u?20u:remainder>=4u?8u:remainder);
    }
    unsigned step=rate==32000 || rate==24000 || rate==22050?16u:
                  rate==16000 || rate==12000 || rate==11025?32u:rate==8000?64u:1u;
    return bins/step*step;
}
int sauti_aac_bsac_plan(const SautiAacBsacConfig *c,const SautiAacBsacHeader *h,
    unsigned target,SautiAacBsacPlan *out) {
    SautiAacBsacPlan p;
    unsigned base[8]={0},last[8]={0},frequency[8]={0},cycle[8]={0};
    unsigned previous_cband[8]={0},previous_qband[8]={0};
    unsigned count, idx, shortwin, groups, windows=0, n=0, cycle_length=0;
    const uint16_t *offsets;
    int32_t boundary[SAUTI_BSAC_MAX_LAYERS+1]={0}, reserve[SAUTI_BSAC_MAX_LAYERS]={0};
    int32_t frame_bits, logical_end, available;
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    if (!c || !h || !out || c->rate_index>=13 || c->sample_rate!=rates[c->rate_index] ||
        c->channels<1 || c->channels>2 || (c->frame_samples!=1024 && c->frame_samples!=960) ||
        (target && (target<16 || target>79)) || h->top_layer>63 || h->base_band>31 || h->sba_mode>1 ||
        h->ics.window_sequence>3 || h->frame_bytes<8 || h->frame_bytes>2047 ||
        h->payload_bit>(size_t)h->frame_bytes*8u) return 0;
    for (unsigned ch=0;ch<c->channels;ch++)
        if (h->cband_side_info_type[ch]>31 || h->max_sfb_side_info_length[ch]>15) return 0;
    shortwin=h->ics.window_sequence==2;
    groups=h->ics.group_count;
    if (!groups || groups>8 || h->ics.window_count!=(shortwin?8u:1u) || (!shortwin && groups!=1)) return 0;
    idx=SAUTI_AAC_IDX(c->rate_index,c->frame_samples==960?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
    if (!sauti_aac_band_offsets(idx,shortwin,&offsets,&count) || h->ics.max_sfb>count) return 0;
    for (unsigned g=0;g<groups;g++) {
        unsigned length=h->ics.group_length[g];
        if (!length || length>8 || length+windows>(shortwin?8u:1u)) return 0;
        windows+=length;
        last[g]=offsets[h->ics.max_sfb]*(shortwin?length:1u);
        base[g]=shortwin?short_base(h->base_band*length*4u,c->sample_rate):h->base_band*32u;
        if (base[g]>last[g]) base[g]=last[g];
        frequency[g]=base[g];
        for (unsigned i=0;i<length;i++) cycle[cycle_length++]=g;
    }
    if (windows!=(shortwin?8u:1u)) return 0;
    memset(&p,0,sizeof p);
    p.payload_bit=(unsigned)((h->payload_bit+7u)&~(size_t)7u);
    frame_bits=(int32_t)h->frame_bytes*8;
    p.source_bits=(unsigned)frame_bits;
    if (p.payload_bit>(unsigned)frame_bits) return 0;
    if (!h->ics.max_sfb) { *out=p; return 1; }
    for (unsigned g=0;g<groups;g++) {
        for (unsigned end=32;end<base[g]+32u;end+=32) {
            if (n>=SAUTI_BSAC_MAX_LAYERS) return 0;
            p.layer[n].group=g;
            p.layer[n].frequency=end<base[g]?end:base[g];
            p.layer[n].cband=(p.layer[n].frequency+31u)/32u;
            n++;
        }
    }
    p.base_layers=n;
    p.layer_count=n+h->top_layer;
    if (!p.layer_count || p.layer_count>SAUTI_BSAC_MAX_LAYERS) return 0;
    while (n<p.layer_count) {
        unsigned g=cycle[(n-p.base_layers)%cycle_length];
        frequency[g]=grow(frequency[g],c->sample_rate);
        if (frequency[g]>last[g]) frequency[g]=last[g];
        p.layer[n].group=g; p.layer[n].frequency=frequency[g];
        p.layer[n].cband=(frequency[g]+31u)/32u;
        n++;
    }
    for (unsigned l=0;l<n;l++)
        p.layer[l].flush=l+1u==n || p.layer[l].group!=p.layer[l+1u].group || p.layer[l].cband!=p.layer[l+1u].cband;
    for (unsigned l=0;l<n;) {
        unsigned end=l, band=0;
        while (!p.layer[end].flush) end++;
        while (band<h->ics.max_sfb && offsets[band+1u]*(shortwin?h->ics.group_length[p.layer[l].group]:1u)<p.layer[end].frequency) band++;
        if (band<h->ics.max_sfb) band++;
        for (;l<=end;l++) p.layer[l].qband=band;
    }
    for (unsigned l=0;l<n;l++) {
        SautiAacBsacLayer *layer=&p.layer[l];
        unsigned g=layer->group, cb=layer->cband-previous_cband[g], qb=layer->qband-previous_qband[g];
        if (layer->cband<previous_cband[g] || layer->qband<previous_qband[g]) return 0;
        for (unsigned ch=0;ch<c->channels;ch++) {
            unsigned remaining=cb;
            if (!previous_cband[g] && remaining) { layer->side_info_bits+=11; remaining--; }
            layer->side_info_bits+=remaining*sauti_bsac_cband_side_info_bits[h->cband_side_info_type[ch]];
            layer->side_info_bits+=qb*(h->max_sfb_side_info_length[ch]+5u);
        }
        reserve[l]=(int32_t)layer->side_info_bits;
        previous_cband[g]=layer->cband; previous_qband[g]=layer->qband;
    }
    logical_end=(int32_t)((uint64_t)(h->top_layer+16u)*1000u*c->frame_samples/c->sample_rate/8u*8u*c->channels);
    if (logical_end<frame_bits) logical_end=frame_bits;
    boundary[n]=logical_end;
    available=logical_end-reserve[n-1u];
    for (unsigned l=n-1u;l>0;l--) {
        int32_t start=available;
        if (l>=p.base_layers) {
            int32_t budget=(int32_t)((uint64_t)(l-p.base_layers+16u)*1000u*c->frame_samples/c->sample_rate/8u*8u*c->channels);
            if (start>budget) start=budget;
        }
        boundary[l]=start;
        available=start-reserve[l-1u];
    }
    boundary[0]=(int32_t)p.payload_bit;
    if (available<(int32_t)p.payload_bit) {
        int32_t deficit=(int32_t)p.payload_bit-available;
        for (unsigned l=n-1u;l>0 && l>=p.base_layers && deficit;l--) {
            int32_t free_bits=boundary[l+1u]-boundary[l]-reserve[l];
            if (free_bits<0) return 0;
            int32_t take=free_bits<deficit?free_bits:deficit;
            for (unsigned i=1;i<=l;i++) boundary[i]+=take;
            deficit-=take;
        }
        if (deficit) return 0;
    } else if (p.base_layers>1u) {
        int32_t extra=available-(int32_t)p.payload_bit;
        for (unsigned l=1;l<p.base_layers;l++)
            boundary[l]=boundary[l-1u]+reserve[l-1u]+extra/(int32_t)p.base_layers+(l<=(unsigned)(extra%(int32_t)p.base_layers));
    }
    /* Logical layer budgets may extend beyond this AU. End padding will be
     * managed explicitly by the payload decoder, not exposed as source bytes. */
    p.logical_end_bit=(unsigned)logical_end;
    for (unsigned l=0;l<n;l++) {
        if (boundary[l]>frame_bits) boundary[l]=frame_bits;
        if (boundary[l]<0 || (l && boundary[l]<boundary[l-1u])) return 0;
    }
    for (unsigned l=0;l<n;l++) {
        p.layer[l].start_bit=(unsigned)boundary[l]; p.layer[l].end_bit=(unsigned)boundary[l+1u];
        p.layer[l].source_end_bit=p.layer[l].end_bit<(unsigned)frame_bits?p.layer[l].end_bit:(unsigned)frame_bits;
    }
    p.selected_layers=p.base_layers+(target && target-16u<h->top_layer?target-16u:h->top_layer);
    *out=p;
    return 1;
}
