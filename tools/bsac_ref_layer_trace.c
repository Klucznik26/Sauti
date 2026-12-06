/* Observation hook inserted into a TEMPORARY copy of the external VM, after
 * it computes layer geometry and budgets. No native planning is called. */
#include <stdio.h>
#include <stdlib.h>
static FILE *trace;
int bsac_layer_trace_only(void) { return getenv("BSAC_REF_LAYER_ONLY")!=NULL; }
int bsac_layer_trace_open(void) {
    const char *path=getenv("BSAC_REF_LAYER_TRACE");
    if (!path) return 0;
    trace=fopen(path,"w"); return trace?0:1;
}
int bsac_layer_trace_close(void) { int r=trace?fclose(trace):0; trace=NULL; return r; }
void bsac_layer_trace(int base,int count,int selected,int payload,int source_bits,
    int logical_end,const int *group,const int *frequency,const int *cband,
    const int *qband,const int *flush,const int *reserve,const int *offset) {
    int l;
    if (!trace) return;
    if (count<1 || count>100) { fprintf(stderr,"invalid VM layer count\n"); exit(1); }
    fprintf(trace,"[%d,%d,%d,%d,%d,%d",base,count,selected,payload,source_bits,logical_end);
    for (l=0;l<count;l++) fprintf(trace,",%d,%d,%d,%d,%d,%d,%d,%d",group[l],frequency[l],cband[l],qband[l],flush[l],reserve[l],offset[l],offset[l+1]);
    fprintf(trace,"]\n");
}
