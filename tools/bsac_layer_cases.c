/* Native layer planner probe. Input: 16 unsigned fields per case, in order
 * rate_index block channels sequence grouping base_band top_layer max_sfb
 * cband_type0 cband_type1 sfb_len0 sfb_len1 frame_bytes payload_bit target sba.
 * These are synthetic planning cases, not decodable BSAC audio fixtures. */
#include "sauti_aac_bsac.h"
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    unsigned v[16],line=0;
    FILE *f;
    if (argc!=2 || !(f=fopen(argv[1],"r"))) return 2;
    for (;;) {
        SautiAacBsacConfig c;
        SautiAacBsacHeader h;
        SautiAacBsacPlan p;
        int read=fscanf(f,"%u%u%u%u%u%u%u%u%u%u%u%u%u%u%u%u",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7,v+8,v+9,v+10,v+11,v+12,v+13,v+14,v+15);
        if (read==EOF && !ferror(f)) break;
        if (read!=16 || v[0]>=13) { fclose(f); return 1; }
        memset(&c,0,sizeof c); memset(&h,0,sizeof h);
        c.rate_index=v[0]; c.sample_rate=rates[v[0]]; c.frame_samples=v[1]; c.channels=v[2];
        h.ics.window_sequence=v[3]; h.ics.window_count=v[3]==2?8:1; h.ics.group_count=1; h.ics.group_length[0]=1;
        if (v[3]==2) for (unsigned w=0;w<7;w++) {
            if (!(v[4]&(1u<<(6u-w)))) h.ics.group_count++;
            h.ics.group_length[h.ics.group_count-1u]++;
        }
        h.base_band=v[5]; h.top_layer=v[6]; h.ics.max_sfb=v[7];
        h.cband_side_info_type[0]=v[8]; h.cband_side_info_type[1]=v[9];
        h.max_sfb_side_info_length[0]=v[10]; h.max_sfb_side_info_length[1]=v[11];
        h.frame_bytes=v[12]; h.payload_bit=v[13]; h.sba_mode=v[15];
        if (!sauti_aac_bsac_plan(&c,&h,v[14],&p)) { fprintf(stderr,"invalid native plan at case %u\n",line); fclose(f); return 1; }
        printf("[%u,%u,%u,%u,%u,%u",p.base_layers,p.layer_count,p.selected_layers,p.payload_bit,p.source_bits,p.logical_end_bit);
        for (unsigned l=0;l<p.layer_count;l++) {
            const SautiAacBsacLayer *a=&p.layer[l];
            printf(",%u,%u,%u,%u,%u,%u,%u,%u",a->group,a->frequency,a->cband,a->qband,a->flush,a->side_info_bits,a->start_bit,a->end_bit);
        }
        puts("]"); line++;
    }
    if (fclose(f) || !line || ferror(stdout)) return 1;
    return 0;
}
