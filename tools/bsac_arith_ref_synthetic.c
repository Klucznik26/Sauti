/* Exercise the external VM's 64 arithmetic contexts independently of audio
 * fixture coverage. One phase uses zero bits and varied interval widths;
 * another uses nonzero bits and exact power-of-two intervals. Contexts switch
 * deterministically. This tests primitives, not complete BSAC frames. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "allHandles.h"
#include "block.h"
#include "sam_dec.h"
extern int bsac_arith_trace_open(void);
extern void bsac_arith_trace_frame(int frame);
extern int bsac_arith_trace_close(void);
int main(int argc,char **argv) {
    static const int counts[]={1,2,3,7,32,64,256,512};
    static const int probabilities[]={0,1,8192,16383,16384};
    static const int powers[]={1,2,4,8,16,32,64,256,512};
    uint32_t seed=1;
    uint64_t visited=0;
    int i, step, cdf[512], symbol;
    if (argc!=2 || setenv("BSAC_REF_ARITH_TRACE",argv[1],1) || bsac_arith_trace_open()) return 2;
    bsac_arith_trace_frame(0);
    sam_init_layer_buf();
    for (i=0;i<64;i++) sam_initArDecode(i);
    for (step=0;step<4096;step++) {
        int index,count;
        seed=seed*UINT32_C(1664525)+UINT32_C(1013904223);
        index=(seed>>16)&63;
        visited|=UINT64_C(1)<<index;
        count=counts[step%8];
        if (step%17==0) sam_initArDecode(index);
        sam_setArDecode(index);
        for (i=0;i<count;i++) cdf[i]=(count-1-i)*16384/count;
        sam_setRBitBufPos(0);
        sam_decode_symbol(cdf,&symbol);
        if (symbol!=count-1) return 1;
        sam_setRBitBufPos(0);
        sam_decode_symbol2(probabilities[step%5],&symbol);
        if (symbol!=(probabilities[step%5]==0)) return 1;
        sam_storeArDecode(index);
    }
    if (visited!=UINT64_MAX) return 1;
    bsac_arith_trace_frame(1);
    sam_init_layer_buf(); sam_setRBitBufPos(0);
    for (i=0;i<512;i++) {
        seed=seed*UINT32_C(1664525)+UINT32_C(1013904223);
        sam_putbits2buf(seed,32);
    }
    for (i=0;i<64;i++) sam_initArDecode(i);
    visited=0;
    for (step=0;step<4096;step++) {
        int index,count,probability;
        seed=seed*UINT32_C(1664525)+UINT32_C(1013904223);
        index=(seed>>16)&63; count=powers[step%9];
        visited|=UINT64_C(1)<<index;
        if (step%17==0) sam_initArDecode(index);
        sam_setArDecode(index);
        for (i=0;i<count;i++) cdf[i]=(count-1-i)*16384/count;
        sam_setRBitBufPos((seed>>8)%16352);
        sam_decode_symbol(cdf,&symbol);
        if (symbol<0 || symbol>=count) return 1;
        probability=step%5==0?0:step%5==1?16384:8192;
        sam_setRBitBufPos(seed%16352);
        sam_decode_symbol2(probability,&symbol);
        if (symbol<0 || symbol>1) return 1;
        sam_storeArDecode(index);
    }
    if (visited!=UINT64_MAX) return 1;
    if (bsac_arith_trace_close()) return 1;
    return 0;
}
