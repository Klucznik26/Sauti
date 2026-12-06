/* Test driver: native ESC join or external ISO bit-buffer concatenation.
 * Fixture: count byte, then BE16 bit count and ceil(bits/8) bytes per class.
 * Output: BE16 byte count and joined AU. Reference is never linked to Sauti. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef BSAC_ESC_NATIVE
#include "sauti_aac_bsac.h"
#else
#include "allHandles.h"
#include "bitstream.h"
#endif
int main(int argc,char **argv){
    FILE *f,*out;int count;
    if(argc!=3||!strcmp(argv[1],argv[2]))return 2;
    f=fopen(argv[1],"rb");if(!f)return 2;
    out=fopen(argv[2],"wb");if(!out){fclose(f);return 2;}
#ifndef BSAC_ESC_NATIVE
    BsInit(0,0,0);
#endif
    while((count=fgetc(f))!=EOF){
        uint8_t input[6][2047],joined[2047];size_t total=0,length;
#ifdef BSAC_ESC_NATIVE
        SautiAacBsacEsc cls[6];
#else
        HANDLE_BSBITBUFFER combined=BsAllocBuffer(2047*8+64);
#endif
        if(count<1||count>6)return 1;
        for(int c=0;c<count;c++){
            unsigned bits;size_t bytes;int hi=fgetc(f),lo=fgetc(f);
            if(hi<0||lo<0)return 1;
            bits=((unsigned)hi<<8)|(unsigned)lo;bytes=(bits+7u)/8u;
            if(bytes>2047||total+bits>2047u*8u||fread(input[c],1,bytes,f)!=bytes)return 1;
            total+=bits;
#ifdef BSAC_ESC_NATIVE
            cls[c].data=input[c];cls[c].bytes=bytes;cls[c].bits=bits;
#else
            {
                HANDLE_BSBITBUFFER b=BsAllocBuffer(bytes*8+64);HANDLE_BSBITSTREAM s=BsOpenBufferWrite(b);
                for(size_t i=0;i<bytes;i++)BsPutBit(s,input[c][i],8);
                BsClose(s);s=BsOpenBufferRead(b);BsManipulateSetNumByte(bytes,s);
                /* ISO reports -1 also after successfully copying the exact
                 * final bit. Check the appended length, not only its status. */
                {long before=BsBufferNumBit(combined);int r=BsGetBufferAppend(s,combined,1,bits);
                 if((r!=0&&r!=-1)||BsBufferNumBit(combined)!=before+(long)bits)return 1;}
                BsClose(s);BsFreeBuffer(b);
            }
#endif
        }
        if(total%8u)return 1;
        length=total/8u;
#ifdef BSAC_ESC_NATIVE
        if(!sauti_aac_bsac_esc_join(cls,(size_t)count,joined,sizeof joined,&length))return 1;
#else
        {
            HANDLE_BSBITSTREAM s=BsOpenBufferRead(combined);unsigned long value;
            for(size_t i=0;i<length;i++){BsGetBit(s,&value,8);joined[i]=(uint8_t)value;}
            BsClose(s);BsFreeBuffer(combined);
        }
#endif
        fputc((int)(length>>8),out);fputc((int)(length&255),out);
        if(fwrite(joined,1,length,out)!=length)return 1;
    }
    {int bad=ferror(f);bad|=fclose(f);bad|=fclose(out);return bad?1:0;}
}
