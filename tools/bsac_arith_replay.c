/* Replay the external VM's arithmetic decisions through the native decoder.
 * Trace inputs include the actual model and bits used by the VM; symbol,
 * renormalization demand and context save/restore must all agree. */
#include "sauti_aac_bsac.h"
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"arithmetic replay mismatch at event %lu (%c)\n",events,op); fclose(f); return 1; } } while (0)
int main(int argc,char **argv) {
    SautiAacBsacArith saved[64],live;
    unsigned initialized[64]={0},active=0;
    unsigned long events=0,frames=0,multi=0,binary=0,stores=0;
    FILE *f;
    char op;
    if (argc!=2 || !(f=fopen(argv[1],"r"))) return 2;
    while (fscanf(f," %c",&op)==1) {
        unsigned index;
        events++;
        if (op=='F') {
            REQUIRE(fscanf(f,"%u",&index)==1 && index==frames);
            frames++; continue;
        }
        if (op=='I' || op=='S' || op=='T') {
            REQUIRE(fscanf(f,"%u",&index)==1 && index<64);
            if (op=='I') { sauti_aac_bsac_arith_init(&saved[index]); initialized[index]=1; }
            else if (op=='S') { REQUIRE(initialized[index]); live=saved[index]; active=1; }
            else { REQUIRE(active); saved[index]=live; initialized[index]=1; stores++; }
            continue;
        }
        {
            unsigned count=0,freq=0,width,input,expected,pending,symbol=999;
            uint16_t cdf[512];
            uint8_t bytes[4];
            uint32_t packed;
            size_t cursor=0;
            int result;
            REQUIRE(active && (op=='M' || op=='B'));
            if (op=='M') {
                REQUIRE(fscanf(f,"%u",&count)==1 && count>0 && count<=512);
                for (unsigned i=0;i<count;i++) {
                    unsigned value;
                    REQUIRE(fscanf(f,"%u",&value)==1 && value<=16384);
                    cdf[i]=(uint16_t)value;
                }
            } else REQUIRE(fscanf(f,"%u",&freq)==1 && freq<=16384);
            REQUIRE(fscanf(f,"%u%u%u%u",&width,&input,&expected,&pending)==4 && width<=30 && pending<=30);
            REQUIRE(input<(UINT64_C(1)<<width) && live.pending==width);
            packed=width?input<<(32u-width):0u;
            for (unsigned i=0;i<4;i++) bytes[i]=(uint8_t)(packed>>(24u-i*8u));
            result=op=='M'?sauti_aac_bsac_arith_symbol(&live,bytes,width,&cursor,cdf,count,&symbol)
                          :sauti_aac_bsac_arith_binary(&live,bytes,width,&cursor,freq,&symbol);
            REQUIRE(result==1 && symbol==expected && live.pending==pending && cursor==width);
            if (op=='M') multi++; else binary++;
        }
    }
    REQUIRE(!ferror(f) && frames && multi+binary);
    fclose(f);
    printf("{\"frames\":%lu,\"multi\":%lu,\"binary\":%lu,\"stores\":%lu}\n",frames,multi,binary,stores);
    return 0;
}
