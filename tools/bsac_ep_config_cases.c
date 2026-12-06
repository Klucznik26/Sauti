/* Native metadata probe. Check every truncated bit and failure atomicity. */
#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void dump(const SautiAacEpConfig *c,const SautiAacEpSet *sets,const SautiAacEpClass *classes){
    printf("%zu %u %u %u %u %u %u %u %u %u\n",c->bits,c->set_count,c->interleave,c->bit_stuffing,c->concatenated_frames,c->header_protection,c->header_rate,c->header_crc,c->rs_capability,c->class_count);
    for(unsigned i=0;i<c->set_count;i++){
        printf("S %u %u\n",sets[i].class_count,sets[i].reordered);
        for(unsigned j=0;j<sets[i].class_count;j++){
            const SautiAacEpClass *k=&classes[sets[i].first_class+j];
            printf("C %u %u %u %u %u %u %u %u %u %u %u %u %u\n",k->length_escape,k->rate_escape,k->crclen_escape,k->concatenate,k->fec_type,k->termination,k->interleave,k->optional,k->length_bits,k->length,k->rate,k->crc,k->output_order);
        }
    }
}
int main(int argc,char **argv){
    assert(argc==4||argc==5);FILE *f=fopen(argv[1],"rb");assert(f&&fseek(f,0,SEEK_END)==0);long n=ftell(f);assert(n>=0);rewind(f);
    uint8_t *data=malloc((size_t)n+1u);assert(data&&fread(data,1,(size_t)n,f)==(size_t)n);fclose(f);
    size_t bits=(size_t)strtoull(argv[2],NULL,10),start=(size_t)strtoull(argv[3],NULL,10),pos=start;assert(bits<=(size_t)n*8u);
    SautiAacEpConfig c,sentinel;memset(&sentinel,0xa5,sizeof sentinel);c=sentinel;
    int ok=sauti_aac_ep_config_parse(data,bits,&pos,&c,NULL,0,NULL,0);
    if(!ok){assert(pos==start&&!memcmp(&c,&sentinel,sizeof c));puts("REJECT");free(data);return 0;}
    SautiAacEpSet *sets=calloc(c.set_count+1u,sizeof *sets);SautiAacEpClass *classes=calloc(c.class_count+1u,sizeof *classes);assert(sets&&classes);
    pos=start;assert(sauti_aac_ep_config_parse(data,bits,&pos,&c,sets,c.set_count,classes,c.class_count));dump(&c,sets,classes);
    if(argc==5){
        for(size_t limit=start;limit<c.bits;limit++){
            SautiAacEpConfig bad=sentinel;size_t cursor=start;
            memset(sets,0xa5,(c.set_count+1u)*sizeof *sets);memset(classes,0xa5,(c.class_count+1u)*sizeof *classes);
            assert(!sauti_aac_ep_config_parse(data,limit,&cursor,&bad,sets,c.set_count,classes,c.class_count));
            assert(cursor==start&&!memcmp(&bad,&sentinel,sizeof bad));
            for(size_t i=0;i<(c.set_count+1u)*sizeof *sets;i++)assert(((unsigned char *)sets)[i]==0xa5);
            for(size_t i=0;i<(c.class_count+1u)*sizeof *classes;i++)assert(((unsigned char *)classes)[i]==0xa5);
        }
        if(c.set_count&&c.class_count){
            for(unsigned which=0;which<2;which++){
                SautiAacEpConfig bad=sentinel;size_t cursor=start;
                memset(sets,0xa5,(c.set_count+1u)*sizeof *sets);memset(classes,0xa5,(c.class_count+1u)*sizeof *classes);
                assert(!sauti_aac_ep_config_parse(data,bits,&cursor,&bad,sets,c.set_count-(which==0),classes,c.class_count-(which==1)));
                assert(cursor==start&&!memcmp(&bad,&sentinel,sizeof bad));
                for(size_t i=0;i<(c.set_count+1u)*sizeof *sets;i++)assert(((unsigned char *)sets)[i]==0xa5);
                for(size_t i=0;i<(c.class_count+1u)*sizeof *classes;i++)assert(((unsigned char *)classes)[i]==0xa5);
            }
        }
    }
    free(classes);free(sets);free(data);return 0;
}
