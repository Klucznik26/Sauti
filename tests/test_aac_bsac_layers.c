#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
static void basic(SautiAacBsacConfig *c,SautiAacBsacHeader *h) {
    memset(c,0,sizeof *c); memset(h,0,sizeof *h);
    c->rate_index=3;c->sample_rate=48000;c->channels=1;c->frame_samples=1024;
    h->frame_bytes=64;h->payload_bit=63;h->base_band=1;
    h->ics.window_count=1;h->ics.group_count=1;h->ics.group_length[0]=1;h->ics.max_sfb=1;
}
static void valid_plan(const SautiAacBsacConfig *c,const SautiAacBsacHeader *h,const SautiAacBsacPlan *p) {
    unsigned total_groups[8]={0},last_frequency[8]={0},last_qband[8]={0};
    assert(p->layer_count<=SAUTI_BSAC_MAX_LAYERS && p->selected_layers<=p->layer_count);
    assert(p->base_layers<=p->layer_count && p->source_bits==h->frame_bytes*8u);
    assert(p->payload_bit==(h->payload_bit+7u)/8u*8u && p->payload_bit<=p->source_bits);
    for (unsigned l=0;l<p->layer_count;l++) {
        const SautiAacBsacLayer *a=&p->layer[l];
        assert(a->group<h->ics.group_count && a->cband<=32 && a->qband<=h->ics.max_sfb);
        assert(a->frequency>=last_frequency[a->group] && a->qband>=last_qband[a->group]);
        assert(a->frequency<=c->frame_samples && a->cband==(a->frequency+31u)/32u);
        assert(a->start_bit<=a->source_end_bit && a->source_end_bit<=p->source_bits && a->source_end_bit<=a->end_bit);
        if (l) assert(a->start_bit==p->layer[l-1u].end_bit);
        else assert(a->start_bit==p->payload_bit);
        last_frequency[a->group]=a->frequency; last_qband[a->group]=a->qband; total_groups[a->group]++;
    }
    if (p->layer_count) assert(p->layer[p->layer_count-1u].flush && p->layer[p->layer_count-1u].end_bit==p->logical_end_bit);
    (void)total_groups;
}
static void examples(void) {
    SautiAacBsacConfig c;SautiAacBsacHeader h;SautiAacBsacPlan p;
    basic(&c,&h);
    assert(sauti_aac_bsac_plan(&c,&h,0,&p)); valid_plan(&c,&h,&p);
    assert(p.base_layers==1 && p.layer_count==1 && p.selected_layers==1 && p.payload_bit==64);
    assert(p.layer[0].frequency==4 && p.layer[0].cband==1 && p.layer[0].qband==1);
    assert(p.layer[0].side_info_bits==16 && p.layer[0].start_bit==64 && p.layer[0].end_bit==512);
    c.channels=2;h.max_sfb_side_info_length[1]=15;h.cband_side_info_type[1]=31;
    assert(sauti_aac_bsac_plan(&c,&h,79,&p)); valid_plan(&c,&h,&p);
    assert(p.layer[0].side_info_bits==47 && p.layer[0].end_bit==672 && p.layer[0].source_end_bit==512);
    h.ics.max_sfb=0;
    assert(sauti_aac_bsac_plan(&c,&h,0,&p) && !p.layer_count && !p.selected_layers && p.payload_bit==64);
    basic(&c,&h);h.top_layer=7;h.base_band=0;
    assert(sauti_aac_bsac_plan(&c,&h,0,&p));valid_plan(&c,&h,&p);
    assert(p.base_layers==0 && p.layer_count==7);
    assert(sauti_aac_bsac_plan(&c,&h,16,&p) && p.selected_layers==0);
    basic(&c,&h);c.rate_index=12;c.sample_rate=7350;c.frame_samples=960;
    assert(sauti_aac_bsac_plan(&c,&h,0,&p));valid_plan(&c,&h,&p);
}
static void errors(void) {
    for (unsigned error=0;error<13;error++) {
        SautiAacBsacConfig c;SautiAacBsacHeader h;SautiAacBsacPlan p,before;
        basic(&c,&h);memset(&p,0xa5,sizeof p);before=p;
        if (error==0) c.rate_index=13;
        if (error==1) c.sample_rate=48001;
        if (error==2) c.channels=3;
        if (error==3) c.frame_samples=961;
        if (error==4) h.payload_bit=513;
        if (error==5) h.frame_bytes=2048;
        if (error==6) h.top_layer=64;
        if (error==7) h.base_band=32;
        if (error==8) h.ics.group_count=9;
        if (error==9) h.ics.group_length[0]=0;
        if (error==10) h.ics.max_sfb=63;
        if (error==11) h.cband_side_info_type[0]=32;
        if (error==12) h.sba_mode=2;
        assert(!sauti_aac_bsac_plan(&c,&h,0,&p) && !memcmp(&p,&before,sizeof p));
    }
    {
        SautiAacBsacConfig c;SautiAacBsacHeader h;SautiAacBsacPlan p,before;
        basic(&c,&h);memset(&p,0xa5,sizeof p);before=p;
        assert(!sauti_aac_bsac_plan(&c,&h,15,&p) && !memcmp(&p,&before,sizeof p));
        assert(!sauti_aac_bsac_plan(&c,&h,80,&p) && !memcmp(&p,&before,sizeof p));
        assert(!sauti_aac_bsac_plan(NULL,&h,0,&p) && !memcmp(&p,&before,sizeof p));
    }
}
static uint32_t next(uint32_t *s) { *s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s; }
static void fuzz(void) {
    uint32_t rng=5;
    for (unsigned trial=0;trial<20000;trial++) {
        SautiAacBsacConfig c;SautiAacBsacHeader h;SautiAacBsacPlan p,before;
        unsigned grouping=next(&rng)&127u,target;
        basic(&c,&h);
        c.rate_index=next(&rng)%13;c.sample_rate=rates[c.rate_index];
        c.frame_samples=next(&rng)&1u?960:1024;c.channels=next(&rng)%2+1;
        h.ics.window_sequence=next(&rng)%4;h.ics.window_count=h.ics.window_sequence==2?8:1;
        if (h.ics.window_count==8) for (unsigned w=0;w<7;w++) {
            if (!(grouping&(1u<<(6u-w)))) h.ics.group_count++;
            h.ics.group_length[h.ics.group_count-1u]++;
        }
        h.ics.max_sfb=next(&rng)%64;h.base_band=next(&rng)%32;h.top_layer=next(&rng)%64;
        h.sba_mode=next(&rng)%2;h.frame_bytes=8+next(&rng)%2040;h.payload_bit=next(&rng)%(h.frame_bytes*8u+8u);
        for (unsigned ch=0;ch<2;ch++) { h.cband_side_info_type[ch]=next(&rng)%34;h.max_sfb_side_info_length[ch]=next(&rng)%17; }
        target=next(&rng)&1u?0u:16+next(&rng)%64;
        memset(&p,0xa5,sizeof p);before=p;
        if (sauti_aac_bsac_plan(&c,&h,target,&p)) valid_plan(&c,&h,&p);
        else assert(!memcmp(&p,&before,sizeof p));
    }
}
int main(void) { examples();errors();fuzz();puts("native BSAC layers: all passed");return 0; }
