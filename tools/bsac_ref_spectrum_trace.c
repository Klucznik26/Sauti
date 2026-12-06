/* Test observation before the external VM's dequantization. Numeric outputs
 * only; this helper does not use native BSAC code or data. */
#include <stdio.h>
#include <stdlib.h>
static FILE *trace;
static unsigned block;
int bsac_spectrum_trace_open(unsigned samples) {
    const char *path=getenv("BSAC_REF_SPECTRUM_TRACE");block=samples;
    if (!path) return 0;
    trace=fopen(path,"w");return trace?0:1;
}
int bsac_spectrum_trace_close(void) { int r=trace?fclose(trace):0;trace=NULL;return r; }
void bsac_spectrum_trace(int channels,int bands,int groups,const int *quantized,
    const int *scf,const int *ms,const int *intensity,const int *noise,
    const int *noise_mode,int stride) {
    int ch,g,b;
    if (!trace) return;
    fprintf(trace,"[%d,%u",channels,block);
    for (ch=0;ch<channels;ch++) for (b=0;b<(int)block;b++) fprintf(trace,",%d",quantized[ch*1024+b]);
    for (ch=0;ch<channels;ch++) for (g=0;g<groups;g++) for (b=0;b<bands;b++) fprintf(trace,",%d",scf[ch*stride+g*bands+b]);
    for (g=0;g<groups;g++) for (b=0;b<bands;b++) fprintf(trace,",%d",ms[1+g*bands+b]);
    for (g=0;g<groups;g++) for (b=0;b<bands;b++) fprintf(trace,",%d",intensity[g*bands+b]);
    for (ch=0;ch<channels;ch++) for (g=0;g<groups;g++) for (b=0;b<bands;b++) fprintf(trace,",%d",noise[ch*stride+g*bands+b]);
    for (g=0;g<groups;g++) for (b=0;b<bands;b++) fprintf(trace,",%d",noise_mode[g*bands+b]);
    fprintf(trace,"]\n");
}
