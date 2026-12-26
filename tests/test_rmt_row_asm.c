#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

Atari8RmtResult rmt_row_nasm(Atari8RmtTrackCursor *, Atari8RmtRow *);
static unsigned checks;

static void compare(const uint8_t *data,size_t size,size_t at,bool stale,unsigned pause,bool ended)
{
    Atari8RmtTrack track={data,size,0x4000};
    Atari8RmtTrackCursor a={track,at,pause,ended,stale},b=a;
    Atari8RmtRow x,y;
    memset(&x,0x55,sizeof x);
    memcpy(&y,&x,sizeof x);
    Atari8RmtResult r=atari8_rmt_track_next_row(&a,&x);
    assert(rmt_row_nasm(&b,&y)==r);
    assert(a.track.data==b.track.data && a.track.size==b.track.size && a.track.address==b.track.address);
    assert(a.offset==b.offset && a.pause_remaining==b.pause_remaining && a.ended==b.ended && a.stale==b.stale);
    if(r!=ATARI8_RMT_OK) assert(!memcmp(&x,&y,sizeof x));
    else {
        assert(x.has_event==y.has_event && x.has_speed==y.has_speed && x.ended==y.ended);
        assert(x.stale_event==y.stale_event && x.has_pending_note==y.has_pending_note);
        assert(x.pending_note==y.pending_note && x.speed==y.speed);
        assert(x.event.type==y.event.type && x.event.note==y.event.note);
        assert(x.event.instrument==y.event.instrument && x.event.volume==y.event.volume);
        assert(x.event.value==y.event.value && x.event.size==y.event.size);
    }
    ++checks;
}

void sauti_rmt_mono_s16(void *,int16_t (*)[2],size_t);

static void mono_test(uint8_t *src_end,size_t page)
{
    uint8_t *out=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(out!=MAP_FAILED && !mprotect(out+page,page,PROT_NONE));
    for (size_t n=0;n<=128;++n) {
        int16_t (*src)[2]=(void *)(src_end-4*n);
        uint8_t *dst=out+page-2*n;
        for (unsigned base=0;base<65536;base+=128) {
            for (size_t i=0;i<n;++i) {
                src[i][0]=(int16_t)((int)(base+i)-32768);
                src[i][1]=(int16_t)~src[i][0];
            }
            dst[-1]=0x55;
            sauti_rmt_mono_s16(dst,src,n);
            assert(dst[-1]==0x55);
            for (size_t i=0;i<n;++i)
                assert(!memcmp(dst+2*i,&src[i][0],2));
        }
    }
    assert(!munmap(out,2*page));
    puts("PASS RMT4 NASM mono S16: 0..128 frames, all 65536 values, guarded input/output");
}

int main(void)
{
    long page=sysconf(_SC_PAGESIZE);
    assert(page>=512);
    uint8_t *base=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(base!=MAP_FAILED && !mprotect(base+page,page,PROT_NONE));
    mono_test(base+page,(size_t)page);
    uint8_t *p=base+page-256;
    assert(rmt_row_nasm(NULL,NULL)==ATARI8_RMT_BAD_FORMAT);
    for(unsigned stale=0;stale<=1;++stale){
        compare(NULL,2,0,stale,0,false);
        compare(NULL,256,255,stale,0,false);
        compare(NULL,0,0,stale,11,false);
        compare(NULL,0,0,stale,0,true);
        compare(p,0,0,stale,0,false);
        compare(p,256,SIZE_MAX,stale,0,false);
        for(unsigned op=0;op<256;op++){
            p[255]=(uint8_t)op;
            compare(p+255,1,0,stale,0,false);
            for(unsigned arg=0;arg<256;arg++){
                p[254]=(uint8_t)op; p[255]=(uint8_t)arg;
                compare(p+254,2,0,stale,0,false);
                p[255]=(uint8_t)op; p[0]=(uint8_t)arg;
                compare(p,256,255,stale,0,false);
            }
        }
        const uint8_t chain[]={0x3f,1,0xbf,5,0xff,0x7f,211,0x81,7};
        compare(chain,sizeof chain,0,stale,0,false);
        const uint8_t cycle[]={0x3f,55,0xbf,0};
        compare(cycle,sizeof cycle,0,stale,0,false);
        const uint8_t broken[]={0x7f,31,0xbf,4};
        compare(broken,sizeof broken,0,stale,0,false);
    }
    assert(!munmap(base,2*page));
    printf("PASS RMT NASM/C: %u cursor and row comparisons\n",checks);
    return 0;
}
