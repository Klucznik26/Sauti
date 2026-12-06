/* Test-only adapter of unmodified external ISO advanceEpSpecConf.
 * That VM omits rs_fec_capability; the adapter reads its normative 7-bit tail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allHandles.h"
#include "obj_descr.h"
#include "bitstream.h"
#include "flex_mux.h"
int main(int argc,char **argv){
    if(argc!=4)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    long size;int value;unsigned long rs,dummy;EP_SPECIFIC_CONFIG c;
    fseek(f,0,SEEK_END);size=ftell(f);rewind(f);if(size<1||size>200000)return 2;
    BsInit(0,0,0);HANDLE_BSBITBUFFER buffer=BsAllocBuffer(size*8+64);HANDLE_BSBITSTREAM bs=BsOpenBufferWrite(buffer);
    while((value=fgetc(f))!=EOF)BsPutBit(bs,value,8);
    fclose(f);BsClose(bs);bs=BsOpenBufferRead(buffer);BsManipulateSetNumByte(size,bs);
    size_t start=(size_t)strtoull(argv[3],NULL,10);for(size_t i=0;i<start;i++)BsGetBit(bs,&dummy,1);
    memset(&c,0,sizeof c);initEpSpecConf(&c);advanceEpSpecConf(bs,&c,0);BsGetBit(bs,&rs,7);
    unsigned total=0;for(unsigned i=0;i<c.numberOfPredifinedSet.value;i++)total+=(unsigned)c.predSetConfig[i].numberOfClass.value;
    printf("%ld %lu %lu %lu %lu %lu %lu %lu %lu %u\n",(long)BsCurrentBit(bs),c.numberOfPredifinedSet.value,c.interleaveType.value,c.bitStuffing.value,c.numberOfConcatenatedFrame.value,c.headerProtection.value,c.headerProtection.value?c.headerRate.value:0,c.headerProtection.value?c.headerCrclen.value:0,rs,total);
    for(unsigned i=0;i<c.numberOfPredifinedSet.value;i++){
        PRED_SET_CONFIG *s=&c.predSetConfig[i];printf("S %lu %lu\n",s->numberOfClass.value,s->classReorderedOutput.value);
        for(unsigned j=0;j<s->numberOfClass.value;j++){
            EP_CLASS_CONFIG *k=&s->epClassConfig[j];
            printf("C %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n",k->lengthEscape.value,k->rateEscape.value,k->crclenEscape.value,c.numberOfConcatenatedFrame.value!=1?k->concatenateFlag.value:0,k->fecType.value,k->fecType.value?0:k->terminationSwitch.value,c.interleaveType.value==2?k->interleaveSwitch.value:0,k->classOptional.value,k->lengthEscape.value?k->numberOfBitsForLength.value:0,k->lengthEscape.value?0:k->classLength.value,k->rateEscape.value?0:k->classRate.value,k->crclenEscape.value?0:k->classCrclen.value,s->classReorderedOutput.value?k->classOutputOrder.value:(unsigned long)j);
        }
        free(s->epClassConfig);
    }
    free(c.predSetConfig);BsClose(bs);BsFreeBuffer(buffer);return 0;
}
