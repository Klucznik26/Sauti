/* Optional observations of the external VM. Linker wrappers leave reference
 * sources and arithmetic logic untouched. Traces are local test artifacts. */
#include <stdio.h>
#include <stdlib.h>

static FILE *trace;
static int in_symbol, read_count, read_width;
static unsigned read_value;
extern void __real_sam_initArDecode(int index);
extern void __real_sam_setArDecode(int index);
extern void __real_sam_storeArDecode(int index);
extern int __real_sam_decode_symbol(int *cdf,int *symbol);
extern int __real_sam_decode_symbol2(int frequency_zero,int *symbol);
extern unsigned __real_sam_getbitsfrombuf(int width);

int bsac_arith_trace_open(void) {
    const char *path=getenv("BSAC_REF_ARITH_TRACE");
    if (!path) return 0;
    trace=fopen(path,"w");
    return trace?0:1;
}
void bsac_arith_trace_frame(int frame) { if (trace) fprintf(trace,"F %d\n",frame); }
int bsac_arith_trace_close(void) { int r=trace?fclose(trace):0; trace=NULL; return r; }
void __wrap_sam_initArDecode(int index) {
    if (trace) fprintf(trace,"I %d\n",index);
    __real_sam_initArDecode(index);
}
void __wrap_sam_setArDecode(int index) {
    if (trace) fprintf(trace,"S %d\n",index);
    __real_sam_setArDecode(index);
}
void __wrap_sam_storeArDecode(int index) {
    if (trace) fprintf(trace,"T %d\n",index);
    __real_sam_storeArDecode(index);
}
unsigned __wrap_sam_getbitsfrombuf(int width) {
    unsigned value=__real_sam_getbitsfrombuf(width);
    if (trace && in_symbol) { read_count++; read_width=width; read_value=value; }
    return value;
}
static void begin(void) { in_symbol=1; read_count=0; read_width=0; read_value=0; }
static void finish(int symbol,int pending) {
    if (read_count>1) { fprintf(stderr,"unexpected multiple arithmetic reads\n"); exit(1); }
    fprintf(trace," %d %u %d %d\n",read_width,read_value,symbol,pending);
    in_symbol=0;
}
int __wrap_sam_decode_symbol(int *cdf,int *symbol) {
    int count=1, pending, i;
    if (!trace) return __real_sam_decode_symbol(cdf,symbol);
    while (count<=512 && cdf[count-1]) count++;
    if (count>512) { fprintf(stderr,"unterminated reference CDF\n"); exit(1); }
    fprintf(trace,"M %d",count);
    for (i=0;i<count;i++) fprintf(trace," %d",cdf[i]);
    begin(); pending=__real_sam_decode_symbol(cdf,symbol);
    finish(*symbol,pending);
    return pending;
}
int __wrap_sam_decode_symbol2(int frequency_zero,int *symbol) {
    int pending;
    if (!trace) return __real_sam_decode_symbol2(frequency_zero,symbol);
    fprintf(trace,"B %d",frequency_zero);
    begin(); pending=__real_sam_decode_symbol2(frequency_zero,symbol);
    finish(*symbol,pending);
    return pending;
}
