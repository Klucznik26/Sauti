#include "mpt_md2_order_boundary_oracle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    uint8_t data[0x1d8]={0};
    data[3]=0x40;data[0x1c6]=0xca;data[0x1ca]=0x41;
    data[0x1c7]=0xd2;data[0x1cb]=0x41;
    CHECK(!md2_reference_jump_cycle(NULL,sizeof data,0));
    CHECK(!md2_reference_jump_cycle(data,sizeof data,0)); /* pattern, hence time */
    data[0x1d0]=0xff;CHECK(md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d1]=1;data[0x1d2]=0xff;
    CHECK(md2_reference_jump_cycle(data,sizeof data,0)); /* two-jump cycle */
    data[0x1d2]=2;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d1]=4;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d1]=128;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d0]=0xfe;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d0]=0x40;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    data[0x1d0]=0xff;data[0x1d1]=0;
    CHECK(!md2_reference_jump_cycle(data,sizeof data,1));
    CHECK(!md2_reference_jump_cycle(data,sizeof data,256));
    for(size_t size=0;size<0x1d2u;++size)CHECK(!md2_reference_jump_cycle(data,size,0));
    CHECK(md2_reference_jump_cycle(data,0x1d2u,0)); /* only visited pairs required */
    data[3]=0x42;CHECK(!md2_reference_jump_cycle(data,sizeof data,0));
    puts("PASS: independent MD2 jump-only boundary oracle: cycles, timed resolution, STOP, invalid/short inputs");
    return 0;
}
