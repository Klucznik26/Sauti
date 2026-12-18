#ifndef SAP_SKCTL_FIXTURE_H
#define SAP_SKCTL_FIXTURE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Own guest programs: normal POKEY tone, no SEROUT or external SIO. Only
 * the operand $03/$23 changes between controls; instruction timing is equal.
 * location: bit 0=INIT, bit 1=PLAYER. Both chips use mirrored SKCTL writes. */
static size_t sap_skctl_fixture(uint8_t *data,char type,bool stereo,bool ntsc,
    unsigned location,bool serial)
{
    int n=snprintf((char *)data,256,"SAP\r\nTYPE %c\r\n%sPLAYER %s\r\n%s%s"
        "SONGS 2\r\nDEFSONG 1\r\nTIME 00:00.060\r\nTIME 00:00.120\r\n",
        type,type=='C'?"MUSIC 20F0\r\n":"INIT 2000\r\n",type=='C'?"2000":"2006",
        stereo?"STEREO\r\n":"",ntsc?"NTSC\r\n":"");
    if(n<0||n>=256)return 0;
    uint8_t image[241];memset(image,0xea,sizeof image);
    for(unsigned i=0;i<3;++i){image[3*i]=0x4c;image[3*i+1]=(uint8_t)(i==2?0x80:0x20);image[3*i+2]=0x20;}
    uint8_t init[]={0xa9,3,0x8d,0x2f,0xd2,0x8d,0x3f,0xd2,
        0xa9,71,0x8d,0x00,0xd2,0xa9,0xaf,0x8d,0x01,0xd2,
        0xa9,95,0x8d,0x10,0xd2,0xa9,0xa7,0x8d,0x11,0xd2,
        0xa9,0,0x85,0x80,0x60};
    if(serial&&(location&1u))init[1]=0x23;
    memcpy(image+0x20,init,sizeof init);
    uint8_t play[]={0xe6,0x80,0xa5,0x80,0x18,0x69,64,0x8d,0x00,0xd2,
        0xa9,3,0x8d,0x2f,0xd2,0x8d,0x3f,0xd2,0x60};
    if(serial&&(location&2u))play[11]=0x23;
    if(!(location&2u))play[10]=0x60;
    memcpy(image+0x80,play,sizeof play);
    const uint8_t segment[]={0xff,0xff,0,0x20,0xf0,0x20};
    memcpy(data+n,segment,sizeof segment);n+=(int)sizeof segment;
    memcpy(data+n,image,sizeof image);return (size_t)n+sizeof image;
}
#endif
