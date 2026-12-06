/* Feed planning cases directly to the external VM, stopping at its observation
 * point before arithmetic decoding. No native header, table or planner is used. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allHandles.h"
#include "block.h"
#include "all.h"
extern SR_Info samp_rate_info[];
#include "sam_dec.h"
extern int bsac_layer_trace_open(void);
extern int bsac_layer_trace_close(void);
extern long __real_sam_GetBits(int n);
extern int __real_sam_getUsedBits(void);
long __wrap_sam_GetBits(int n) { return __real_sam_GetBits(n); }
int __wrap_sam_getUsedBits(void) { return __real_sam_getUsedBits(); }
int main(int argc,char **argv) {
    unsigned v[16];
    FILE *f;
    if (argc!=3 || !(f=fopen(argv[1],"r"))) return 2;
    if (setenv("BSAC_REF_LAYER_TRACE",argv[2],1) || setenv("BSAC_REF_LAYER_ONLY","1",1) || bsac_layer_trace_open()) return 2;
    for (;;) {
        int groups=1,lengths[8]={1,0,0,0,0,0,0,0},offsets[8][52]={{0}};
        int maxscf[2]={100,100},types[2],models[2]={0,0},sflen[2],mask[MAX_SCFAC_BANDS+1]={0},is[MAX_SCFAC_BANDS]={0};
        int pns[2][MAX_SCFAC_BANDS]={{0}},pns_mode[MAX_SCFAC_BANDS]={0},samples[2][1024]={{0}},scf[2][MAX_SCFAC_BANDS]={{0}};
        int count,top,target,g,b;
        short *ends;
        SR_Info *sr;
        int read=fscanf(f,"%u%u%u%u%u%u%u%u%u%u%u%u%u%u%u%u",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7,v+8,v+9,v+10,v+11,v+12,v+13,v+14,v+15);
        if (read==EOF && !ferror(f)) break;
        if (read!=16 || v[0]>=12 || v[13]%8 || v[2]<1 || v[2]>2) return 1;
        sr=&samp_rate_info[v[0]];
        if (v[3]==2) {
            for (b=0;b<7;b++) { if (!(v[4]&(1u<<(6-b)))) groups++; lengths[groups-1]++; }
            count=v[1]==960?sr->nsfb120:sr->nsfb128;
            ends=v[1]==960?sr->SFbands120:sr->SFbands128;
        } else {
            count=v[1]==960?sr->nsfb960:sr->nsfb1024;
            ends=v[1]==960?sr->SFbands960:sr->SFbands1024;
        }
        if (!count || v[7]>(unsigned)count || v[3]>3 || (v[1]!=960 && v[1]!=1024)) return 1;
        for (g=0;g<groups;g++) for (b=0;b<count;b++) offsets[g][b+1]=ends[b]*(v[3]==2?lengths[g]:1);
        types[0]=v[8];types[1]=v[9];sflen[0]=v[10];sflen[1]=v[11];
        top=v[6];target=v[14]?(int)v[14]-16:top;if(target>top)target=top;
        sam_scale_bits_init(sr->samp_rate,v[1]);
        sam_decode_bsac_stream(target,v[12]*8,v[15],top,1,v[5],v[7],(WINDOW_SEQUENCE)v[3],groups,lengths,
            maxscf,types,models,models,sflen,0,mask,is,0,63,pns,pns_mode,offsets,count,v[13],samples,scf,v[2]);
    }
    if (fclose(f) || bsac_layer_trace_close()) return 1;
    return 0;
}
