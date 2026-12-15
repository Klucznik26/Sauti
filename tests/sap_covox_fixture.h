#ifndef SAP_COVOX_FIXTURE_H
#define SAP_COVOX_FIXTURE_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
/* Original synthetic 6502 code: no POKEY writes. One mirrored DAC toggles
 * between 0/255; the negative control repeatedly writes the midpoint 128. */
static size_t sap_covox_fixture(unsigned char *data,char type,unsigned dac,bool ntsc,bool audible)
{
    int n=snprintf((char *)data,256,"SAP\r\nTYPE %c\r\nCOVOX D600\r\n%s%s%s"
        "SONGS 2\r\nDEFSONG 1\r\nTIME 00:00.080\r\nTIME 00:00.080\r\n",
        type,type=='C'?"MUSIC 2040\r\nPLAYER 2000\r\n":"INIT 2000\r\n",
        type=='B'?"PLAYER 2006\r\n":"",ntsc?"NTSC\r\n":"");
    if(n<0||n>=256||dac>3)return 0;
    unsigned char image[65];memset(image,0xea,sizeof image);
    for(unsigned i=0;i<3;++i){image[3*i]=0x4c;image[3*i+1]=(unsigned char)(i==2?0x30:0x20);image[3*i+2]=0x20;}
    const unsigned char init[]={0xa9,0,0x85,0x81,0x60};
    unsigned char play[]={0xa5,0x81,0x49,0xff,0x85,0x81,0x8d,(unsigned char)(0x3c+dac),0xd6,0x60};
    if(!audible){play[0]=0xa9;play[1]=128;play[3]=0;}
    memcpy(image+0x20,init,sizeof init);memcpy(image+0x30,play,sizeof play);
    if(type=='D'||type=='S'){
        image[1]=0x10;
        const unsigned char loop[]={0x20,0x20,0x20,0x20,0x30,0x20,0x4c,0x13,0x20};
        memcpy(image+0x10,loop,sizeof loop);
    }
    const unsigned char segment[]={255,255,0,0x20,0x40,0x20};
    memcpy(data+n,segment,sizeof segment);n+=(int)sizeof segment;
    memcpy(data+n,image,sizeof image);return (size_t)n+sizeof image;
}
#endif
