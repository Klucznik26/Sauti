/* Test-only driver of external ISO OLD_DESCRIPTORS parsing, not Sauti. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allHandles.h"
#include "obj_descr.h"
#include "bitstream.h"
#include "flex_mux.h"
int main(int argc,char **argv){
    FILE *f;long size;int value;unsigned i;OBJECT_DESCRIPTOR od;
    HANDLE_BSBITBUFFER buffer;HANDLE_BSBITSTREAM stream;
    if(argc!=2)return 2;
    f=fopen(argv[1],"rb");if(!f)return 2;
    if(fseek(f,0,SEEK_END)||((size=ftell(f))<2)||size>65536)return 2;
    rewind(f);BsInit(0,0,0);buffer=BsAllocBuffer(size*8+64);stream=BsOpenBufferWrite(buffer);
    while((value=fgetc(f))!=EOF)BsPutBit(stream,value,8);
    fclose(f);BsClose(stream);stream=BsOpenBufferRead(buffer);BsManipulateSetNumByte(size,stream);
    memset(&od,0,sizeof od);advanceODescr(stream,&od,0);
    if(od.streamCount.value<1||od.streamCount.value>31)return 1;
    for(i=0;i<od.streamCount.value;i++){
        ES_DESCRIPTOR *es=NULL;initESDescr(&es);advanceESDescr(stream,es,0);
        printf("%lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n",
            es->ESNumber.value,es->DecConfigDescr.specificInfoLength.value,
            es->DecConfigDescr.audioSpecificConfig.audioDecoderType.value,
            es->DecConfigDescr.audioSpecificConfig.samplingFreqencyIndex.value,
            es->DecConfigDescr.audioSpecificConfig.channelConfiguration.value,
            es->DecConfigDescr.audioSpecificConfig.specConf.TFSpecificConfig.frameLength.value,
            es->DecConfigDescr.audioSpecificConfig.epConfig.value,
            es->ALConfigDescriptor.useAccessUnitStartFlag.value,
            es->ALConfigDescriptor.useAccessUnitEndFlag.value,
            es->ALConfigDescriptor.seqNumLength.value,(unsigned long)BsCurrentBit(stream));
        free(es);
    }
    BsClose(stream);BsFreeBuffer(buffer);return 0;
}
