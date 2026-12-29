#ifndef RMT_V2_SONG_FIXTURE_H
#define RMT_V2_SONG_FIXTURE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Own three-note modules. Each entry has a private two-line sequence loop;
 * stereo gives the other chip a different note. No bundled player code. */
static inline void rmt_v2_word(uint8_t *p,unsigned n)
{p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static inline size_t rmt_v2_song_fixture(uint8_t *out,unsigned channels,
    int metadata,int ntsc)
{
    uint8_t *m=out+6;unsigned body=0x37u+6u*channels;
    memset(out,0,512);out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000);rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1;m[5]=4;m[6]=1;m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010);rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015);rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t);m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12;m[0x1a]=16;m[0x1b]=13;
    m[0x25]=m[0x28]=255;m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15));track[1]=3;track[2]=0x3e;track[3]=63;
        uint8_t *entry=m+0x37+2*t*channels;
        memset(entry,255,channels);entry[0]=(uint8_t)t;
        if(channels==8)entry[4]=(uint8_t)(2-t);
        uint8_t *jump=entry+channels;memset(jump,255,channels);
        jump[0]=254;jump[1]=(uint8_t)(2*t);rmt_v2_word(jump+2,0x4037+2*t*channels);
    }
    size_t size=6u+body;
    if(metadata){
        char text[256];int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 3\x9b" "DEFSONG 2\x9b"
            "TIME 0:00.037\x9b" "TIME 0:00.101\x9b" "TIME 0:00.223\x9b"
            "%s%s",ntsc?"NTSC\x9b":"",channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text)return 0;
        text[n++]=0;text[n++]=0x60;unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000);rmt_v2_word(out+size+2,display);size+=4;
        memcpy(out+size,text,(size_t)n);size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0);rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display);size+=6;
    }
    return size;
}
/* Insert additional RMX1 fields before SONGS and relocate the display
 * routine and RUNAD together. The fixture buffer holds 512 bytes. */
static inline size_t rmt_v2_tagged_fixture(uint8_t *out,unsigned channels,int ntsc,const char *tags)
{
    size_t n=rmt_v2_song_fixture(out,channels,1,ntsc),extra=strlen(tags);
    if(!n || extra>512-n)return 0;
    size_t header=6u+0x37u+6u*channels,at=header+9u;
    unsigned display=out[n-2]+256u*out[n-1]+(unsigned)extra;
    memmove(out+at+extra,out+at,n-at);
    memcpy(out+at,tags,extra);
    rmt_v2_word(out+header+2,display);
    rmt_v2_word(out+n+extra-2,display);
    return n+extra;
}
#define RMT_V2_TYPE_B_TAGS "TYPE B\x9b" "INIT 0F80\x9b" "PLAYER 247F\x9b"
/* The first track flows into the second loop. Structural discovery
 * finds fewer independent entries than the three declared by RMX1. */
static inline size_t rmt_v2_needs_map_fixture(uint8_t *out,unsigned channels,int ntsc)
{
    size_t n=rmt_v2_song_fixture(out,channels,1,ntsc);
    uint8_t *jump=out+6+0x37+channels;
    jump[1]=2;
    rmt_v2_word(jump+2,0x4037+2*channels);
    return n;
}
/* Intro on line 0, then a loop of line 1. The loop line is not an entry.
 * The second song is a private loop at lines 3 and 4. */
static inline size_t rmt_v2_span_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=5u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==2u||line==4u){
            unsigned target=line==2u?1u:3u;
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else{
            entry[0]=(uint8_t)(line==0u?0u:line==1u?1u:2u);
            if(channels==8) entry[4]=(uint8_t)(line==0u?1u:line==1u?2u:0u);
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Line 0 loops through the goto on line 1. Line 2 is the last byte of the
 * module and has no goto. Playback of that line must stop at the segment. */
static inline size_t rmt_v2_finite_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=3u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==1u){
            entry[0]=254; entry[1]=0; rmt_v2_word(entry+2,0x4037);
        }else{
            entry[0]=line==0u?0u:1u;
            if(channels==8) entry[4]=line==0u?1u:0u;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 1\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.050\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Line 0 is a goto to line 3. The entry stays on that goto. Playback
 * follows it. Line 1 is a separate loop and is not renumbered. */
static inline size_t rmt_v2_goto_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=5u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        unsigned target=line==0u?3u:line==2u?1u:3u;
        memset(entry,255,channels);
        if(line==0u||line==2u||line==4u){
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else{
            entry[0]=line==1u?0u:1u;
            if(channels==8) entry[4]=line==1u?1u:0u;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Two intros share one loop. Line 1 is that loop and is not an entry.
 * Line 3 jumps into the same loop. */
static inline size_t rmt_v2_shared_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=5u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==2u||line==4u){
            entry[0]=254; entry[1]=1;
            rmt_v2_word(entry+2,0x4037u+channels);
        }else{
            entry[0]=(uint8_t)(line==0u?0u:line==1u?1u:2u);
            if(channels==8) entry[4]=(uint8_t)(line==0u?1u:line==1u?2u:0u);
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Two empty lines loop through line 2. The sounding songs are lines 3 and 5.
 * The empty loop is not an entry. */
static inline size_t rmt_v2_silent_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=7u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==2u||line==4u||line==6u){
            unsigned target=line==2u?0u:line==4u?3u:5u;
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else if(line==3u||line==5u){
            entry[0]=line==3u?0u:1u;
            if(channels==8) entry[4]=line==3u?1u:0u;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* A silent line joins an audible loop. That line stays an entry. */
static inline size_t rmt_v2_join_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=4u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    for(unsigned t=0;t<3;++t){
        uint8_t *track=m+0x2b+4*t;
        track[0]=(uint8_t)(0xc0u+(t==0?0:t==1?7:15)); track[1]=3; track[2]=0x3e; track[3]=63;
    }
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==1u||line==3u){
            entry[0]=254; entry[1]=0;
            rmt_v2_word(entry+2,0x4037);
        }else if(line==0u){
            entry[0]=0;
            if(channels==8) entry[4]=1;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Line 0 pairs a zero-volume note with another channel's volume. That loop
 * is not an entry. Lines 2 and 3 put those events on one channel and stay. */
static inline size_t rmt_v2_channel_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=7u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    m[0x2b]=0x00; m[0x2c]=0x00; m[0x2d]=0x3e; m[0x2e]=63;
    m[0x2f]=0xfd; m[0x30]=3; m[0x31]=0x3e; m[0x32]=63;
    m[0x33]=0xcf; m[0x34]=3; m[0x35]=0x3e; m[0x36]=63;
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line==1u||line==4u||line==6u){
            unsigned target=line==1u?0u:line==4u?2u:5u;
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else if(line==0u){
            entry[0]=0; entry[1]=1;
            if(channels==8){ entry[4]=0; entry[5]=1; }
        }else if(line==2u||line==3u){
            entry[0]=line==2u?0u:1u;
            if(channels==8) entry[4]=entry[0];
        }else{
            entry[0]=2;
            if(channels==8) entry[4]=2;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Two volume-only loops use volume 0. They are not entries. The sounding
 * songs are lines 4 and 6. */
static inline size_t rmt_v2_placeholder_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=8u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=1; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    m[0x2b]=0x3d; m[0x2c]=0; m[0x2d]=0x3e; m[0x2e]=63;
    m[0x2f]=0xc0; m[0x30]=3; m[0x31]=0x3e; m[0x32]=63;
    m[0x33]=0xc7; m[0x34]=3; m[0x35]=0x3e; m[0x36]=63;
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line&1u){
            unsigned target=line-1u;
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else if(line<4u){
            entry[0]=0;
            if(channels==8) entry[4]=0;
        }else if(line==4u){
            entry[0]=1;
            if(channels==8) entry[4]=2;
        }else{
            entry[0]=2;
            if(channels==8) entry[4]=1;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 2\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
/* Track length 0 means 256 rows. The volume-0 loop stays an entry.
 * Lines 2 and 4 are the other songs. */
static inline size_t rmt_v2_long_fixture(uint8_t *out,unsigned channels,int metadata)
{
    uint8_t *m=out+6; unsigned lines=6u, body=0x37u+lines*channels;
    memset(out,0,512); out[0]=out[1]=255;
    rmt_v2_word(out+2,0x4000); rmt_v2_word(out+4,0x4000u+body-1u);
    memcpy(m,channels==8?"RMT8":"RMT4",4);
    m[4]=0; m[5]=4; m[6]=1; m[7]=metadata?2:1;
    rmt_v2_word(m+8,0x4010); rmt_v2_word(m+10,0x4012);
    rmt_v2_word(m+12,0x4015); rmt_v2_word(m+14,0x4037);
    rmt_v2_word(m+0x10,0x4018);
    for(unsigned t=0;t<3;++t){m[0x12+t]=(uint8_t)(0x2b+4*t); m[0x15+t]=0x40;}
    m[0x18]=m[0x19]=12; m[0x1a]=16; m[0x1b]=13;
    m[0x25]=m[0x28]=255; m[0x26]=m[0x29]=0x0a;
    m[0x2b]=0x3d; m[0x2c]=0; m[0x2d]=0x3e; m[0x2e]=63;
    m[0x2f]=0xc0; m[0x30]=3; m[0x31]=0x3e; m[0x32]=63;
    m[0x33]=0xc7; m[0x34]=3; m[0x35]=0x3e; m[0x36]=63;
    for(unsigned line=0;line<lines;++line){
        uint8_t *entry=m+0x37+line*channels;
        memset(entry,255,channels);
        if(line&1u){
            unsigned target=line-1u;
            entry[0]=254; entry[1]=(uint8_t)target;
            rmt_v2_word(entry+2,0x4037u+target*channels);
        }else if(line==0u){
            entry[0]=0;
            if(channels==8) entry[4]=0;
        }else if(line==2u){
            entry[0]=1;
            if(channels==8) entry[4]=2;
        }else{
            entry[0]=2;
            if(channels==8) entry[4]=1;
        }
    }
    size_t size=6u+body;
    if(metadata){
        char text[256]; int n=snprintf(text,sizeof text,
            "RMX1\x9b" "SONGS 3\x9b" "DEFSONG 0\x9b"
            "TIME 0:00.200\x9b" "TIME 0:00.101\x9b" "TIME 0:00.050\x9b" "%s",
            channels==8?"STEREO\x9b":"");
        if(n<0||(size_t)n+2u>=sizeof text) return 0;
        text[n++]=0; text[n++]=0x60; unsigned display=0x2000u+(unsigned)n-1u;
        rmt_v2_word(out+size,0x2000); rmt_v2_word(out+size+2,display); size+=4;
        memcpy(out+size,text,(size_t)n); size+=(size_t)n;
        rmt_v2_word(out+size,0x02e0); rmt_v2_word(out+size+2,0x02e1);
        rmt_v2_word(out+size+4,display); size+=6;
    }
    return size;
}
#endif
