/* Independent test driver of external ISO getAccessUnit; no Sauti parser. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allHandles.h"
#include "obj_descr.h"
#include "bitstream.h"
#include "flex_mux.h"
int main(int argc,char **argv){
    FILE *f,*out;long length,i;int c,frames,es,count=0,width[31];char *tok;
    HANDLE_BSBITBUFFER input;HANDLE_BSBITSTREAM stream;
    if(argc!=5)return 2;
    tok=strtok(argv[2],",");while(tok&&count<31){width[count++]=atoi(tok);tok=strtok(NULL,",");}
    frames=atoi(argv[3]);if(!count||frames<1)return 2;
    f=fopen(argv[1],"rb");out=fopen(argv[4],"wb");if(!f||!out)return 2;
    fseek(f,0,SEEK_END);length=ftell(f);rewind(f);BsInit(0,0,0);
    input=BsAllocBuffer(length*8+64);stream=BsOpenBufferWrite(input);
    while((c=fgetc(f))!=EOF)BsPutBit(stream,c,8);
    fclose(f);BsClose(stream);stream=BsOpenBufferRead(input);BsManipulateSetNumByte(length,stream);
    for(i=0;i<frames;i++){
        unsigned char au[2047];unsigned used=0;
        for(es=0;es<count;es++){
            ES_DESCRIPTOR desc;HANDLE_BSBITBUFFER b;HANDLE_BSBITSTREAM r;
            unsigned index;unsigned long total=0,value;long bits,j;
            memset(&desc,0,sizeof desc);desc.ALConfigDescriptor.useAccessUnitStartFlag.value=1;
            desc.ALConfigDescriptor.useAccessUnitEndFlag.value=1;desc.ALConfigDescriptor.seqNumLength.value=width[es];
            b=BsAllocBuffer(2047*8+64);getAccessUnit(stream,b,&index,&total,&desc);
            bits=BsBufferNumBit(b);if(index!=(unsigned)es||bits%8||bits/8>2047-used)return 3;
            r=BsOpenBufferRead(b);
            for(j=0;j<bits/8;j++){BsGetBit(r,&value,8);au[used++]=(unsigned char)value;}
            BsClose(r);BsFreeBuffer(b);
        }
        fputc(used>>24,out);fputc(used>>16,out);fputc(used>>8,out);fputc(used,out);
        if(fwrite(au,1,used,out)!=used)return 4;
    }
    BsClose(stream);BsFreeBuffer(input);return fclose(out)!=0;
}
