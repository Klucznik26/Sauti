#ifndef SAP_GTIA_FIXTURE_H
#define SAP_GTIA_FIXTURE_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* No POKEY writes: a host-scheduled player toggles only CONSOL. C's
 * two INIT calls use the same idempotent entry. $D03F is a GTIA mirror.
 * Negative control changes only bit zero, keeping the speaker idle. */
static size_t sap_gtia_fixture(unsigned char *data, char type, bool stereo,
                               bool ntsc, bool audible)
{
    int n=snprintf((char *)data,256,
        "SAP\r\nTYPE %c\r\n%sPLAYER %s\r\n%s%s"
        "SONGS 2\r\nDEFSONG 1\r\nTIME 00:00.080\r\nTIME 00:00.080\r\n",
        type,type=='C' ? "MUSIC 2040\r\n" : "INIT 2000\r\n",
        type=='C' ? "2000" : "2006",stereo ? "STEREO\r\n" : "",
        ntsc ? "NTSC\r\n" : "");
    if (n<0 || n>=256) return 0;
    unsigned char image[65]; memset(image,0xea,sizeof(image));
    for (unsigned i=0;i<3;++i) {
        image[3*i]=0x4c; image[3*i+1]=(unsigned char)(i==2 ? 0x30 : 0x20);
        image[3*i+2]=0x20;
    }
    const unsigned char init[]={0xa9,8,0x85,0x81,0x8d,0x1f,0xd0,0x60};
    unsigned char play[]={0xa5,0x81,0x49,8,0x85,0x81,0x8d,0x3f,0xd0,0x60};
    if (!audible) play[3]=1;
    memcpy(image+0x20,init,sizeof(init)); memcpy(image+0x30,play,sizeof(play));
    const unsigned char segment[]={0xff,0xff,0,0x20,0x40,0x20};
    memcpy(data+n,segment,sizeof(segment)); n+=(int)sizeof(segment);
    memcpy(data+n,image,sizeof(image)); return (size_t)n+sizeof(image);
}
#endif
