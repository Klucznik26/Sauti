/* Native BSAC syntax probe: ASC and BE32-length-prefixed AUs -> JSON vectors.
 * Vector order is defined by emit() and checked against independent VM reads. */
#include "sauti_aac_bsac.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int first;
static void value(unsigned v) { printf("%s%u",first?"":",",v); first=0; }
#ifndef BSAC_LAYER_PROBE
static void signed_value(int v) { printf("%s%d",first?"":",",v); first=0; }
#endif
#ifdef BSAC_LAYER_PROBE
static int emit(const SautiAacBsacConfig *c, const SautiAacBsacHeader *h) {
    SautiAacBsacPlan p;
    unsigned target=0;
    const char *option=getenv("BSAC_TARGET");
    if (option) {
        char *end;
        unsigned long parsed=strtoul(option,&end,10);
        if (!*option || *end || parsed>79) return 0;
        target=(unsigned)parsed;
    }
    if (!sauti_aac_bsac_plan(c,h,target,&p)) return 0;
    first=1; putchar('[');
    value(p.base_layers); value(p.layer_count); value(p.selected_layers);
    value(p.payload_bit); value(p.source_bits); value(p.logical_end_bit);
    for (unsigned l=0;l<p.layer_count;l++) {
        const SautiAacBsacLayer *layer=&p.layer[l];
        value(layer->group); value(layer->frequency); value(layer->cband); value(layer->qband);
        value(layer->flush); value(layer->side_info_bits); value(layer->start_bit); value(layer->end_bit);
    }
    puts("]"); return 1;
}
#else
static int emit(const SautiAacBsacConfig *c, const SautiAacBsacHeader *h) {
    first=1; putchar('[');
    value(h->frame_bytes); value(h->header_length); value(h->sba_mode);
    value(h->top_layer); value(h->base_snf);
    for (unsigned ch=0;ch<c->channels;ch++) value(h->max_scalefactor[ch]);
    value(h->base_band);
    for (unsigned ch=0;ch<c->channels;ch++) {
        value(h->cband_side_info_type[ch]); value(h->scf_model0[ch]);
        value(h->scf_model1[ch]); value(h->max_sfb_side_info_length[ch]);
    }
    value(h->ics.window_sequence); value(h->ics.window_shape); value(h->ics.max_sfb);
    value(h->ics.group_count);
    for (unsigned g=0;g<h->ics.group_count;g++) value(h->ics.group_length[g]);
    value(h->pns_present); value(h->pns_start_sfb); value(h->stereo_mode);
    for (unsigned ch=0;ch<c->channels;ch++) {
        value(h->tns_present[ch]);
        if (h->tns_present[ch]) {
            for (unsigned w=0;w<h->ics.window_count;w++) {
                value(h->tns[ch].filter_count[w]);
                for (unsigned f=0;f<h->tns[ch].filter_count[w];f++) {
                    const SautiAacTnsFilter *t=&h->tns[ch].filter[w][f];
                    value(t->length); value(t->order); value(t->resolution);
                    value(t->direction); value(t->compress);
                    for (unsigned i=0;i<t->order;i++) signed_value(t->coefficients[i]);
                }
            }
        }
        value(0); /* accepted LTP flag */
    }
    printf(",%zu]\n",h->payload_bit); return 1;
}
#endif
int main(int argc, char **argv) {
    FILE *f;
    uint8_t asc[256], au[2047], header[4];
    size_t size;
    unsigned frames=0;
    SautiAacBsacConfig c;
    if (argc!=3) { fprintf(stderr,"usage: %s IN.asc IN.aus\n",argv[0]); return 2; }
    f=fopen(argv[1],"rb"); if (!f) return 2;
    size=fread(asc,1,sizeof asc,f);
    if (ferror(f) || !feof(f)) { fclose(f); return 2; }
    fclose(f);
    if (sauti_aac_bsac_asc_parse(asc,size,&c)!=1) return 1;
    f=fopen(argv[2],"rb"); if (!f) return 2;
    for (;;) {
        SautiAacBsacHeader h;
        uint32_t length;
        size=fread(header,1,4,f);
        if (!size && !ferror(f)) break;
        if (size!=4) { fclose(f); return 1; }
        length=((uint32_t)header[0]<<24)|((uint32_t)header[1]<<16)|((uint32_t)header[2]<<8)|header[3];
        if (length>sizeof au || !length || fread(au,1,length,f)!=length ||
            sauti_aac_bsac_header_parse(&c,au,length,&h)!=1) {
            fprintf(stderr,"invalid BSAC header at frame %u\n",frames); fclose(f); return 1;
        }
        if (!emit(&c,&h)) { fprintf(stderr,"invalid layer plan at frame %u\n",frames); fclose(f); return 1; }
        frames++;
    }
    if (fclose(f) || !frames || ferror(stdout)) return 1;
    return 0;
}
